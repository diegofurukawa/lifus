// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/Backend.h"

#include "core/Devices.h"
#include "core/Paths.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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
	mSteps.clear();
	mResult = {};
	mStarted = mDone = mCancelled = false;
	mHistory.clear();
	mStep = -1;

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

int Helper::estimate(int step, qreal value)
{
	// The other steps are short and run on the disk of the PC, so they tell nothing about the drive.
	static const QStringList telling = {QStringLiteral("copy"), QStringLiteral("write"), QStringLiteral("verify"),
		QStringLiteral("badblocks"), QStringLiteral("save")};
	const qint64 Window = 20000;
	const qint64 Least = 3000;
	if (step != mStep) {
		mStep = step;
		mHistory.clear();
	}
	if (!telling.contains(mSteps.value(step)))
		return -1;
	const auto now = mClock.elapsed();
	mHistory.append({now, value});
	while (mHistory.size() > 2 && now - mHistory[1].first >= Window)
		mHistory.removeFirst();
	const auto time = now - mHistory.first().first;
	const auto moved = value - mHistory.first().second;
	return time < Least || moved <= 0 ? -1 : int((1 - value) * qreal(time) / moved / 1000);
}

void Helper::readReports()
{
	mBuffer += mProcess.readAllStandardOutput();
	for (auto end = mBuffer.indexOf('\n'); end >= 0; end = mBuffer.indexOf('\n')) {
		const auto report = QJsonDocument::fromJson(mBuffer.left(end)).object();
		mBuffer.remove(0, end + 1);
		const auto event = report["event"].toString();
		if (event == QLatin1String("steps")) {
			mStarted = true;
			mClock.start();
			for (const auto &step : report["steps"].toArray())
				mSteps.append(step.toString());
		} else if (event == QLatin1String("progress")) {
			const auto value = report["value"].toDouble();
			emit progress({mSteps, report["step"].toInt(), value, report["detail"].toString(), quint64(report["speed"].toDouble()),
				estimate(report["step"].toInt(), value), quint64(report["done"].toDouble()), quint64(report["total"].toDouble())});
		} else if (event == QLatin1String("log")) {
			emit log(report["text"].toString());
		} else if (event == QLatin1String("error")) {
			mResult = {report["code"].toString(), report["detail"].toString(), report["values"].toObject()};
		} else if (event == QLatin1String("done")) {
			mDone = true;
		}
	}
}

void Helper::ended()
{
	readReports();
	if (!mErrors.trimmed().isEmpty())
		emit log(QString::fromLocal8Bit(mErrors).trimmed());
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
