// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/App.h"

#include "app/Dialogs.h"
#include "app/Messages.h"
#include "core/Devices.h"
#include "core/Format.h"
#include "core/ImageAnalyzer.h"
#include "core/Paths.h"
#include "core/Unattend.h"
#include "gui/MainWindow.h"
#include "gui/OptionsCard.h"
#include "gui/Theme.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QLibraryInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThread>

namespace lifus {

namespace {

const int MaxLogLines = 20000;

QString dosKeyboard()
{
	const auto name = QLocale::system().name();
	const QVector<QPair<QString, QString>> layouts = {
		{QStringLiteral("pt_BR"), QStringLiteral("br")}, {QStringLiteral("pt"), QStringLiteral("po")},
		{QStringLiteral("es_ES"), QStringLiteral("sp")}, {QStringLiteral("es"), QStringLiteral("la")},
		{QStringLiteral("fr"), QStringLiteral("fr")}, {QStringLiteral("de"), QStringLiteral("gr")},
		{QStringLiteral("it"), QStringLiteral("it")}, {QStringLiteral("en_GB"), QStringLiteral("uk")}};
	for (const auto &layout : layouts) {
		if (name.startsWith(layout.first))
			return layout.second;
	}
	return {};
}

// Returns the output of the errors, or nothing if the command worked.
QString runQuietly(const QString &program, const QStringList &arguments, bool &worked)
{
	QProcess process;
	process.start(program, arguments);
	worked = process.waitForFinished(60000) && process.exitCode() == 0;
	return QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
}

} // namespace

App::App() :
	mSettings(QStringLiteral("lifus"), QStringLiteral("lifus"))
{
	qRegisterMetaType<ImageInfo>();
	log(QStringLiteral("LiFus %1, Qt %2, %3, %4").arg(QStringLiteral(LIFUS_VERSION), QString::fromLatin1(qVersion()),
		QSysInfo::prettyProductName(), QSysInfo::kernelVersion()));
	const auto theme = mSettings.value(QStringLiteral("theme")).toString();
	if (theme == QLatin1String("light") || theme == QLatin1String("dark"))
		Theme::instance().setMode(theme == QLatin1String("dark") ? Theme::Mode::Dark : Theme::Mode::Light);
	loadTranslation();

	connect(&mWatcher, &DeviceWatcher::log, this, &App::log);
	connect(&mWatcher, &DeviceWatcher::changed, this, [this](const QVector<DeviceInfo> &devices) {
		mDevices = devices;
		mWindow->setDevices(devices);
	});
	connect(&mHelper, &Helper::log, this, &App::log);
	connect(&mHelper, &Helper::progress, this, &App::showProgress);
	connect(&mHelper, &Helper::driveFinished, this, &App::driveFinished);
	connect(&mHelper, &Helper::finished, this, &App::finished);

	createWindow();
	mWindow->options()->readSettings(mSettings);
	mWindow->restoreGeometry(mSettings.value(QStringLiteral("geometry")).toByteArray());
	mWindow->show();
	mWatcher.start();
}

App::~App()
{
	saveSettings();
	if (mAnalysis) {
		mAnalysis->wait();
		delete mAnalysis;
	}
}

void App::saveSettings()
{
	const auto mode = Theme::instance().mode();
	mSettings.setValue(QStringLiteral("theme"), mode == Theme::Mode::System ? QStringLiteral("system") :
		mode == Theme::Mode::Dark ? QStringLiteral("dark") : QStringLiteral("light"));
	mSettings.setValue(QStringLiteral("geometry"), mWindow->saveGeometry());
	mWindow->options()->writeSettings(mSettings);
}

void App::loadTranslation()
{
	const auto code = mSettings.value(QStringLiteral("language")).toString();
	const auto locale = code.isEmpty() ? QLocale::system() : QLocale(code);
	QCoreApplication::removeTranslator(&mTranslator);
	if (mTranslator.load(locale, QStringLiteral("lifus"), QStringLiteral("_"), QStringLiteral(":/translations")))
		QCoreApplication::installTranslator(&mTranslator);
	// For the file dialogs of Qt, which appear on desktops without their own.
	QCoreApplication::removeTranslator(&mQtTranslator);
	if (mQtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
		QCoreApplication::installTranslator(&mQtTranslator);
	QLocale::setDefault(locale);
}

void App::createWindow()
{
	mWindow = std::make_unique<MainWindow>();
	const auto window = mWindow.get();
	window->installEventFilter(this);
	connect(window, &MainWindow::openImageRequested, this, [this](const QString &path) {
		if (!path.isEmpty()) {
			open(path);
			return;
		}
		const auto chosen = QFileDialog::getOpenFileName(mWindow.get(), tr("Choose an image"), lastFolder(),
			tr("Disk images (*.iso *.img *.raw *.gz *.xz *.zst *.bz2 *.zip *.ISO *.IMG);;All files (*)"));
		if (!chosen.isEmpty())
			open(chosen);
	});
	connect(window, &MainWindow::imageChanged, this, [this] { mWatcher.setImage(mWindow->image().path); });
	connect(window, &MainWindow::hardDrivesToggled, &mWatcher, &DeviceWatcher::setHardDrivesVisible);
	connect(window, &MainWindow::downloadRequested, this, &App::download);
	connect(window, &MainWindow::startRequested, this, &App::write);
	connect(window, &MainWindow::cancelRequested, this, [this] {
		if (confirmCancel())
			cancel();
	});
	connect(window, &MainWindow::ejectRequested, this, &App::eject);
	connect(window, &MainWindow::saveDriveRequested, this, &App::saveDrive);
	connect(window, &MainWindow::checksumsRequested, this, &App::showChecksums);
	connect(window, &MainWindow::logRequested, this, &App::showLog);
	connect(window, &MainWindow::aboutRequested, this, [this] { AboutDialog(mWindow.get()).exec(); });
	// The menu that asks for it belongs to the window that is replaced.
	connect(window, &MainWindow::languageRequested, this, &App::changeLanguage, Qt::QueuedConnection);
}

void App::changeLanguage(const QString &code)
{
	if (mHelper.isRunning())
		return;
	mSettings.setValue(QStringLiteral("language"), code);
	saveSettings();
	loadTranslation();
	const auto image = mWindow->image();
	const auto geometry = mWindow->saveGeometry();
	const auto old = std::move(mWindow);
	createWindow();
	mWindow->options()->readSettings(mSettings);
	mWindow->restoreGeometry(geometry);
	mWindow->setImage(image);
	mWindow->show();
	mWatcher.setHardDrivesVisible(false);
	mWindow->setDevices(mDevices);
}

QString App::lastFolder() const
{
	const auto folder = mSettings.value(QStringLiteral("folder")).toString();
	const auto downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
	for (const auto &candidate : {folder, downloads}) {
		if (!candidate.isEmpty() && QDir(candidate).exists())
			return candidate;
	}
	return QDir::homePath();
}

void App::setLastFolder(const QString &file)
{
	mSettings.setValue(QStringLiteral("folder"), QFileInfo(file).absolutePath());
}

void App::open(const QString &path)
{
	if (mAnalysis || mHelper.isRunning())
		return;
	const auto absolute = QFileInfo(path).absoluteFilePath();
	setLastFolder(absolute);
	mWindow->showSetup();
	mWindow->showAnalyzing(true);
	log(QStringLiteral("Image: ") + absolute);
	// A disk that sleeps needs a few seconds to answer.
	mAnalysis = QThread::create([this, absolute] {
		QString error;
		const auto image = ImageAnalyzer::analyze(absolute, error);
		QMetaObject::invokeMethod(this, [this, image, error] { analyzed(image, error); }, Qt::QueuedConnection);
	});
	mAnalysis->start();
}

void App::analyzed(const ImageInfo &image, const QString &error)
{
	mAnalysis->wait();
	delete mAnalysis;
	mAnalysis = nullptr;
	mWindow->showAnalyzing(false);
	if (image.kind == SourceKind::None) {
		log(QStringLiteral("Not usable: ") + error);
		tellUser(mWindow.get(), tr("This file cannot be used"), error);
		return;
	}
	log(QStringLiteral("%1, %2 bytes, build %3, BIOS %4, UEFI %5, DD %6").arg(image.system).arg(image.size).arg(image.windowsBuild)
		.arg(image.bootsBios).arg(image.bootsUefi).arg(image.canBootAsRaw));
	mWindow->setImage(image);
}

void App::download()
{
	DownloadDialog dialog(lastFolder(), mWindow.get());
	connect(&dialog.service(), &WindowsDownload::log, this, &App::log);
	if (dialog.exec() == QDialog::Accepted)
		open(dialog.path());
}

void App::showChecksums()
{
	auto path = mWindow->image().path;
	if (path.isEmpty())
		path = QFileDialog::getOpenFileName(mWindow.get(), tr("Choose an image"), lastFolder());
	if (!path.isEmpty())
		ChecksumDialog(path, mWindow.get()).exec();
}

void App::showLog()
{
	if (!mLogDialog) {
		mLogDialog = new LogDialog(mLog, mWindow.get());
		mLogDialog->setAttribute(Qt::WA_DeleteOnClose);
	}
	mLogDialog->show();
	mLogDialog->raise();
	mLogDialog->activateWindow();
}

void App::log(const QString &text)
{
	const auto line = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss  ")) + text;
	mLog.append(line);
	if (mLog.size() > MaxLogLines)
		mLog.removeFirst();
	if (mLogDialog)
		mLogDialog->append(line);
}

void App::write()
{
	Job job;
	const auto &devices = mWindow->confirmedDevices();
	job.device = devices.value(0);
	if (devices.size() > 1)
		job.devices = devices;
	job.allowHardDrive = !job.device.removable;
	job.image = mWindow->image();
	job.options = mWindow->options()->options();
	if (job.image.kind == SourceKind::Windows)
		job.unattend = createUnattend(job.options.windows, job.image, Region::ofThisPc());
	if (job.options.windows.silentInstall)
		job.diskCheck = createDiskCheck();
	if (job.image.kind == SourceKind::FreeDos)
		job.dosKeyboard = dosKeyboard();
	saveSettings();
	mWindow->showProgress();
	run(job);
}

void App::saveDrive()
{
	const auto devices = mWindow->selectedDevices();
	const auto device = devices.value(0);
	if (mHelper.isRunning())
		return;
	if (devices.size() > 1) {
		tellUser(mWindow.get(), tr("More than one drive is chosen"), tr("Only one drive can be saved at a time. Choose it in the window."));
		return;
	}
	if (device.size == 0) {
		tellUser(mWindow.get(), tr("No drive is chosen"), tr("Plug in the drive you want to save and choose it in the window."));
		return;
	}
	const auto compressed = tr("Compressed image (*.img.zst)");
	const auto plain = tr("Image, as large as the drive (*.img)");
	auto filter = compressed;
	auto path = QFileDialog::getSaveFileName(mWindow.get(), tr("Save %1, %2").arg(device.name, humanSize(device.size, 0)),
		lastFolder() + QStringLiteral("/usb-%1.img.zst").arg(QDate::currentDate().toString(Qt::ISODate)),
		compressed + QStringLiteral(";;") + plain, &filter);
	if (path.isEmpty())
		return;
	if (!path.endsWith(QLatin1String(".img")) && !path.endsWith(QLatin1String(".zst")))
		path += filter == plain ? QStringLiteral(".img") : QStringLiteral(".img.zst");
	setLastFolder(path);
	Job job;
	job.action = Job::Action::Save;
	job.device = device;
	job.allowHardDrive = !device.removable;
	job.saveTo = path;
	mWindow->showSaving(device);
	run(job);
}

void App::run(const Job &job)
{
	mJob = job;
	mPercent = 0;
	mPercents.clear();
	mOutcomes.clear();
	mWatcher.setPaused(true);
	mWindow->setProgress({{tr("Waiting for the password")}, 0, 0, {}, 0, -1});
	mHelper.run(job);
}

void App::showProgress(const HelperProgress &progress)
{
	QStringList names;
	for (const auto &step : progress.steps)
		names.append(stepName(step, mJob));
	const ProgressInfo info {names, progress.step, progress.value, progress.detail, progress.speed, progress.secondsLeft, progress.done, progress.total};
	if (progress.drive.isEmpty()) {
		mPercent = int(progress.value * 100);
		mWindow->setProgress(info);
	} else {
		mPercents[progress.drive] = int(progress.value * 100);
		mWindow->setDriveProgress(progress.drive, info);
	}
}

void App::driveFinished(const QString &drive, const HelperError &error)
{
	mOutcomes.insert(drive, error);
	mWindow->setDriveResult(drive, error.code.isEmpty(), driveResult(mJob, drive, error, mPercents.value(drive)));
}

void App::finished(const HelperError &error)
{
	mWatcher.setPaused(false);
	// The question whether to stop has no point any more.
	if (mQuestion)
		mQuestion->reject();
	if (error.code == QLatin1String("not-authorized"))
		mWindow->showSetup(tr("The password was not given. Nothing was changed."));
	else
		mWindow->showResult(!error.code.isEmpty() ? errorMessage(mJob, error, mPercent) :
			mOutcomes.isEmpty() ? successMessage(mJob) : severalMessage(mJob, mOutcomes, mPercents));
	QApplication::alert(mWindow.get());
}

void App::cancel()
{
	mWindow->showStopping();
	mHelper.cancel();
}

bool App::confirmCancel()
{
	if (mQuestion)
		return false;
	MessageDialog question(tr("Stop now?"), mJob.action == Job::Action::Save ? tr("The unfinished file will be removed.") :
		mJob.devices.size() > 1 ? tr("The drives that are not finished will be incomplete. You can write or format them again later.") :
		tr("The drive will be incomplete. You can write or format it again later."), tr("Stop"), mWindow.get());
	mQuestion = &question;
	return question.exec() == QDialog::Accepted;
}

void App::eject()
{
	QVector<DeviceInfo> written;
	if (mOutcomes.isEmpty())
		written.append(mJob.device);
	for (const auto &device : qAsConst(mJob.devices)) {
		if (mOutcomes.contains(device.path) && mOutcomes.value(device.path).code.isEmpty())
			written.append(device);
	}
	const auto udisks = QStandardPaths::findExecutable(QStringLiteral("udisksctl"));
	const auto disks = Devices::read();
	QStringList left;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	for (const auto &device : qAsConst(written)) {
		for (const auto &disk : disks) {
			// Only the drive that was written, not one that took its place.
			if (disk.info.path != device.path || disk.info.sequence != device.sequence)
				continue;
			auto worked = false;
			QString error = QStringLiteral("udisksctl is missing");
			if (!udisks.isEmpty()) {
				for (const auto &partition : disk.nodes) {
					// Fails for everything that is not mounted, which does not matter.
					if (partition != device.path)
						runQuietly(udisks, {QStringLiteral("unmount"), QStringLiteral("-b"), partition}, worked);
				}
				error = runQuietly(udisks, {QStringLiteral("power-off"), QStringLiteral("-b"), device.path}, worked);
			}
			if (!worked) {
				left.append(device.path);
				log(QStringLiteral("Eject %1: %2").arg(device.path, error));
			}
		}
	}
	QApplication::restoreOverrideCursor();
	if (left.isEmpty()) {
		mWindow->showSetup(written.size() > 1 ? tr("You can unplug the drives now.") : tr("You can unplug the drive now."));
		return;
	}
	const auto text = tr("Close the folders and programs that use it, or eject it in the file manager.");
	tellUser(mWindow.get(), tr("The drive was not ejected"), written.size() > 1 ? left.join(QStringLiteral(", ")) + QStringLiteral(". ") + text : text);
}

bool App::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == mWindow.get() && event->type() == QEvent::Close && mHelper.isRunning()) {
		if (!confirmCancel()) {
			event->ignore();
			return true;
		}
		cancel();
	}
	return QObject::eventFilter(watched, event);
}

} // namespace lifus
