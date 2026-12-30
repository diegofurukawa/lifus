// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/Backend.h"

#include "core/Devices.h"
#include "core/Paths.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

namespace lifus {

namespace {

const int CheckInterval = 1000;
// Names and serial numbers follow a moment after the drive itself.
const int SettleTime = 1500;

QByteArray readAll(const char *path)
{
	QFile file(QString::fromLatin1(path));
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

DeviceWatcher::DeviceWatcher(QObject *parent) :
	QObject(parent)
{
	mTimer.setInterval(CheckInterval);
	connect(&mTimer, &QTimer::timeout, this, &DeviceWatcher::check);
	mAgain.setSingleShot(true);
	mAgain.setInterval(SettleTime);
	connect(&mAgain, &QTimer::timeout, this, &DeviceWatcher::list);
	connect(&mLsblk, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &DeviceWatcher::finished);
}

void DeviceWatcher::start()
{
	mTimer.start();
	check();
}

void DeviceWatcher::check()
{
	// Both files only exist in the memory of the kernel, so looking at them costs nothing.
	const auto state = readAll("/proc/partitions") + readAll("/proc/self/mountinfo");
	if (state == mState)
		return;
	mState = state;
	list();
	mAgain.start();
}

void DeviceWatcher::list()
{
	if (mLsblk.state() == QProcess::NotRunning)
		mLsblk.start(findTool(QStringLiteral("lsblk")), Devices::lsblkArguments());
	else
		mAgain.start();
}

void DeviceWatcher::finished(int code)
{
	const auto output = mLsblk.readAllStandardOutput();
	if (code != 0 || !mTimer.isActive())
		return;
	QStringList files = {QCoreApplication::applicationFilePath()};
	if (!mImage.isEmpty())
		files.append(mImage);
	if (qEnvironmentVariableIsSet("APPIMAGE"))
		files.append(qEnvironmentVariable("APPIMAGE"));
	const auto disks = Devices::read(output, files);
	QStringList lines;
	for (const auto &disk : disks)
		lines.append(QStringLiteral("%1 %2: %3").arg(disk.info.path, disk.info.name, Devices::describe(disk.protection)));
	const auto text = QStringLiteral("Drives:\n  ") + lines.join(QStringLiteral("\n  "));
	if (text != mLastLog)
		emit log(text);
	mLastLog = text;
	emit changed(Devices::offered(disks, mHardDrives));
}

void DeviceWatcher::setHardDrivesVisible(bool visible)
{
	mHardDrives = visible;
	list();
}

void DeviceWatcher::setImage(const QString &path)
{
	mImage = path;
	list();
}

void DeviceWatcher::setPaused(bool paused)
{
	if (paused) {
		mTimer.stop();
		mAgain.stop();
	} else {
		mState.clear();
		start();
	}
}

Helper::Helper(QObject *parent) :
	QObject(parent)
{
	connect(&mProcess, &QProcess::readyReadStandardOutput, this, &Helper::readReports);
	connect(&mProcess, &QProcess::readyReadStandardError, this, [this] { mErrors += mProcess.readAllStandardError(); });
	connect(&mProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &Helper::ended);
	connect(&mProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart)
			ended();
	});
}

Helper::~Helper()
{
	// Closing the input tells the helper to stop. It leaves the drive in order before it ends.
	disconnect(&mProcess, nullptr, this, nullptr);
	mProcess.closeWriteChannel();
	mProcess.waitForFinished(15000);
}

void Helper::run(const Job &job)
{
	mBuffer.clear();
	mErrors.clear();
	mResult = {};
	mStarted = mDone = mCancelled = false;
	mClock.invalidate();
	mDrives.clear();
	mExpected.clear();
	for (const auto &device : job.devices) {
		mExpected.append(device.path);
		mDrives.insert(device.path, {device, {}, TimeEstimate(job, device, knownSpeed(device))});
	}
	if (job.devices.isEmpty())
		mDrives.insert({}, {job.device, {}, TimeEstimate(job, job.device, knownSpeed(job.device))});

	// Root cannot look into a running AppImage, so the AppImage itself is started again.
	QStringList arguments;
	if (qEnvironmentVariableIsSet("APPIMAGE")) {
		arguments = QStringList {qEnvironmentVariable("APPIMAGE"), QStringLiteral("--helper")};
	} else {
		const auto here = QCoreApplication::applicationDirPath();
		const auto installed = here + QStringLiteral("/../lib/lifus/lifus-helper");
		arguments = QStringList {QFileInfo(QFile::exists(installed) ? installed : here + QStringLiteral("/lifus-helper")).canonicalFilePath()};
	}
	emit log(QStringLiteral("Start: pkexec ") + arguments.join(QLatin1Char(' ')));
	mProcess.start(QStandardPaths::findExecutable(QStringLiteral("pkexec")), arguments);
	mProcess.write(job.toJson() + '\n');
}

void Helper::cancel()
{
	mCancelled = true;
	mProcess.closeWriteChannel();
}

QString Helper::speedKey(const DeviceInfo &device)
{
	auto name = device.name;
	// A slash would start a group.
	return QStringLiteral("speed/%1 %2").arg(name.replace(QLatin1Char('/'), QLatin1Char(' '))).arg(device.size);
}

DriveSpeed Helper::knownSpeed(const DeviceInfo &device)
{
	const auto values = QSettings(QStringLiteral("lifus"), QStringLiteral("lifus")).value(speedKey(device)).toList();
	return {values.value(0).toDouble(), values.value(1).toDouble()};
}

void Helper::rememberSpeeds() const
{
	QSettings settings(QStringLiteral("lifus"), QStringLiteral("lifus"));
	for (const auto &drive : mDrives) {
		const auto measured = drive.estimate.measured();
		auto speed = knownSpeed(drive.device);
		if (measured.write > 0)
			speed.write = measured.write;
		if (measured.read > 0)
			speed.read = measured.read;
		if (measured.write > 0 || measured.read > 0)
			settings.setValue(speedKey(drive.device), QVariantList {speed.write, speed.read});
	}
}

void Helper::readReports()
{
	mBuffer += mProcess.readAllStandardOutput();
	for (auto end = mBuffer.indexOf('\n'); end >= 0; end = mBuffer.indexOf('\n')) {
		const auto report = QJsonDocument::fromJson(mBuffer.left(end)).object();
		mBuffer.remove(0, end + 1);
		const auto event = report["event"].toString();
		const auto name = report["drive"].toString();
		if (!name.isEmpty() && !mExpected.contains(name))
			continue;
		auto &drive = mDrives[name];
		if (event == QLatin1String("steps")) {
			mStarted = true;
			if (!mClock.isValid())
				mClock.start();
			// The steps are told again if they change.
			drive.steps.clear();
			for (const auto &step : report["steps"].toArray())
				drive.steps.append(step.toString());
			drive.estimate.setSteps(drive.steps);
		} else if (event == QLatin1String("progress")) {
			const auto step = report["step"].toInt();
			const auto done = quint64(report["done"].toDouble());
			const auto total = quint64(report["total"].toDouble());
			const auto left = drive.estimate.update(mClock.elapsed(), step, report["fraction"].toDouble(), quint64(report["moved"].toDouble()), total);
			emit progress({name, drive.steps, step, report["value"].toDouble(), report["detail"].toString(), quint64(report["speed"].toDouble()),
				left, done, total});
		} else if (event == QLatin1String("log")) {
			emit log((name.isEmpty() ? QString() : name + QStringLiteral(": ")) + report["text"].toString());
		} else if (event == QLatin1String("error") || event == QLatin1String("done")) {
			const auto error = event == QLatin1String("done") ? HelperError() :
				HelperError {report["code"].toString(), report["detail"].toString(), report["values"].toObject()};
			if (name.isEmpty()) {
				mDone = error.code.isEmpty();
				mResult = error;
				continue;
			}
			drive.ended = true;
			if (!error.code.isEmpty())
				emit log(QStringLiteral("%1: Error %2: %3").arg(name, error.code, error.detail));
			emit driveFinished(name, error);
		}
	}
}

void Helper::ended()
{
	readReports();
	rememberSpeeds();
	if (!mErrors.trimmed().isEmpty())
		emit log(QString::fromLocal8Bit(mErrors).trimmed());
	auto told = 0;
	for (const auto &drive : qAsConst(mDrives))
		told += drive.ended;
	if (told > 0 && mResult.code.isEmpty()) {
		mDone = true;
		// The helper itself ended early, for example because it was killed.
		for (const auto &name : qAsConst(mExpected)) {
			if (!mDrives.value(name).ended)
				emit driveFinished(name, {QStringLiteral("internal"), QStringLiteral("The helper ended early"), {}});
		}
	}
	if (!mDone && mResult.code.isEmpty()) {
		const auto code = mProcess.exitCode();
		if (mProcess.error() == QProcess::FailedToStart)
			mResult = {QStringLiteral("no-pkexec"), mProcess.errorString(), {}};
		// These are the answers of pkexec when the password was not given or not accepted.
		else if (!mStarted && (code == 126 || code == 127))
			mResult = {code == 126 || mCancelled ? QStringLiteral("not-authorized") : QStringLiteral("no-agent"), {}, {}};
		else
			mResult = {QStringLiteral("internal"), QStringLiteral("The helper ended with code %1").arg(code), {}};
	}
	if (!mResult.code.isEmpty())
		emit log(QStringLiteral("Error %1: %2").arg(mResult.code, mResult.detail));
	emit finished(mResult);
}

} // namespace lifus
