// SPDX-License-Identifier: GPL-3.0-or-later
// Shows the interface with made up data. It never reads or writes a real drive.
// Usage: lifus-preview [state] [--dark|--light] [--lang en] [--size WxH] [--shot file.png]
#include "core/Format.h"
#include "gui/ConfirmDialog.h"
#include "gui/DeviceCard.h"
#include "gui/MainWindow.h"
#include "gui/OptionsCard.h"
#include "gui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QTranslator>

using namespace lifus;

namespace {

DeviceInfo stick()
{
	return {"/dev/sdx", "Kingston DataTraveler 3.0", 32 * GB, true, {{"FOTOS", "exFAT", 32 * GB}}, {}, 0};
}

DeviceInfo secondStick()
{
	return {"/dev/sdz", "SanDisk Ultra USB 3.0", 16 * GB, true, {}, {}, 0};
}

DeviceInfo hardDrive()
{
	return {"/dev/sdy", "TOSHIBA MQ01ABD100", 1000 * GB, false, {{"BACKUP", "NTFS", 1000 * GB}}, {}, 0};
}

ImageInfo windowsImage()
{
	ImageInfo image;
	image.kind = SourceKind::Windows;
	image.fileName = "Win11_25H2_BrazilianPortuguese_x64_v2.iso";
	image.system = "Windows 11 25H2";
	image.size = 8172068864;
	image.canRunFromDrive = true;
	image.windowsBuild = 26200;
	image.windowsLanguage = "pt-BR";
	image.windowsInstallFile = "sources/install.wim";
	image.windowsEditions = {{1, "Windows 11 Home", 14 * GB}, {6, "Windows 11 Pro", 15 * GB}};
	return image;
}

ImageInfo linuxImage()
{
	ImageInfo image;
	image.kind = SourceKind::Linux;
	image.fileName = "linuxmint-22.3-cinnamon-64bit.iso";
	image.system = "Linux Mint 22.3 Cinnamon";
	image.size = 3091660800;
	image.canBootAsRaw = true;
	image.canPersist = true;
	return image;
}

ImageInfo popImage()
{
	auto image = linuxImage();
	image.fileName = "pop-os_26.04_amd64_nvidia_9.iso";
	image.system = "Pop OS 26.04";
	image.size = 3767500800;
	image.canPersist = false;
	image.prefersRaw = true;
	image.canUseNtfs = false;
	image.rawBootsBios = true;
	image.rawBootsUefi = true;
	return image;
}

ProgressInfo writing()
{
	ProgressInfo info;
	info.steps = QStringList {MainWindow::tr("Prepare the drive"), MainWindow::tr("Collect the files on this PC"),
		MainWindow::tr("Customize Windows"), MainWindow::tr("Write the files to the drive"), MainWindow::tr("Check the drive")};
	info.currentStep = 3;
	info.progress = 0.43;
	info.done = 2600 * MB;
	info.total = 7600 * MB;
	info.bytesPerSecond = 48 * MB;
	info.secondsLeft = 132;
	return info;
}

ResultInfo success()
{
	return {true, MainWindow::tr("The drive is ready"),
		MainWindow::tr("%1 was written and checked.").arg("Windows 11 25H2"),
		MainWindow::tr("To install it"),
		{MainWindow::tr("Eject the drive and plug it into the other PC."),
			MainWindow::tr("Turn the PC on and press the boot menu key, usually F12, F11, F8 or Esc."),
			MainWindow::tr("Choose the USB drive in the list. If it appears twice, use the UEFI entry.")}, true};
}

ResultInfo failure()
{
	return {false, MainWindow::tr("Writing stopped at %1%").arg(43),
		MainWindow::tr("The drive stopped responding. It is incomplete and cannot start a PC."),
		MainWindow::tr("What to try"),
		{MainWindow::tr("Plug the drive directly into the PC, without a hub or extension."),
			MainWindow::tr("Use another USB port."),
			MainWindow::tr("If it fails again, search the drive for bad blocks under Advanced.")}, false};
}

} // namespace

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	QCommandLineParser parser;
	parser.addOptions({{"dark", ""}, {"light", ""}, {"lang", "", "code", "pt_BR"}, {"size", "", "WxH"}, {"shot", "", "file"}});
	parser.process(app);
	const auto state = parser.positionalArguments().value(0, "windows");

	const auto language = parser.value("lang");
	QLocale::setDefault(QLocale(language));
	QTranslator translator;
	if (translator.load(QStringLiteral(":/translations/lifus_%1.qm").arg(language)))
		app.installTranslator(&translator);

	auto &theme = Theme::instance();
	theme.install(app);
	if (parser.isSet("dark") || parser.isSet("light"))
		theme.setMode(parser.isSet("dark") ? Theme::Mode::Dark : Theme::Mode::Light);

	MainWindow window;
	const auto size = parser.value("size").split('x');
	if (size.size() == 2)
		window.resize(size[0].toInt(), size[1].toInt());
	else if (parser.isSet("shot"))
		window.resize(560, 790);
	window.setImage({});
	window.setDevices(state == "unplugged" ? QVector<DeviceInfo>() : QVector<DeviceInfo>({stick()}));

	QObject::connect(&window, &MainWindow::openImageRequested, [&] { window.setImage(linuxImage()); });
	QObject::connect(&window, &MainWindow::downloadRequested, [&] { window.setImage(windowsImage()); });
	QObject::connect(&window, &MainWindow::startRequested, [&] { window.showProgress(); window.setProgress(writing()); });
	QObject::connect(&window, &MainWindow::cancelRequested, [&] { window.showResult(failure()); });
	QObject::connect(&window, &MainWindow::hardDrivesToggled, [&](bool visible) {
		window.setDevices(visible ? QVector<DeviceInfo>({stick(), hardDrive()}) : QVector<DeviceInfo>({stick()}));
	});

	QWidget *target = &window;
	if (QStringList({"windows", "togo", "advanced", "writing", "done", "error", "confirm", "confirm-hdd", "confirm-silent", "confirm-several", "silent", "several", "writing-several"}).contains(state))
		window.setImage(windowsImage());
	if (state == "linux") {
		window.setImage(linuxImage());
		window.options()->setPersistence(12 * GB);
	}
	if (state.startsWith("pop")) {
		window.setImage(popImage());
		if (state.startsWith("pop-files"))
			window.options()->findChildren<SegmentedControl *>().last()->setCurrent(int(WriteMode::Extract));
		window.options()->setAdvancedVisible(state.endsWith("advanced"));
	}
	if (state == "format" || state == "freedos") {
		ImageInfo image;
		image.kind = state == "format" ? SourceKind::Format : SourceKind::FreeDos;
		window.setImage(image);
	}
	if (state == "too-small") {
		window.setImage(windowsImage());
		window.setDevices({{"/dev/sdx", "SanDisk Cruzer Blade", 4 * GB, true, {}, {}, 0}});
	}
	if (state == "togo")
		window.options()->setWindowsToGo();
	if (state == "advanced")
		window.options()->setAdvancedVisible(true);
	if (state == "writing") {
		window.showProgress();
		window.setProgress(writing());
	}
	if (state == "done")
		window.showResult(success());
	if (state == "error")
		window.showResult(failure());
	if (state == "silent") {
		// The switches are found by their places, like a user would.
		for (auto toggle : window.options()->findChildren<ToggleRow *>()) {
			if (toggle->text() == OptionsCard::tr("Create a local account") || toggle->text() == OptionsCard::tr("Use the language and time zone of this PC"))
				toggle->setChecked(true);
		}
		window.options()->findChild<QLineEdit *>()->setText("Maria");
		for (auto toggle : window.options()->findChildren<ToggleRow *>()) {
			if (toggle->text() == OptionsCard::tr("Erase the PC and install without any question"))
				toggle->setChecked(true);
		}
	}
	if (state == "several" || state == "writing-several") {
		window.setDevices({stick(), secondStick()});
		for (auto button : window.findChildren<QPushButton *>()) {
			if (button->text() == DeviceCard::tr("Write to several"))
				button->setChecked(true);
		}
		for (auto toggle : window.findChildren<ToggleRow *>()) {
			if (toggle->text().contains("/dev/sd"))
				toggle->setChecked(true);
		}
	}
	if (state == "writing-several") {
		window.showProgress();
		window.setDriveProgress(stick().path, writing());
		window.setDriveResult(secondStick().path, false, MainWindow::tr("The drive stopped responding. It is incomplete and cannot start a PC."));
	}
	window.show();

	const auto confirmed = state == "confirm-hdd" ? QVector<DeviceInfo> {hardDrive()} :
		state == "confirm-several" ? QVector<DeviceInfo> {stick(), secondStick()} : QVector<DeviceInfo> {stick()};
	ConfirmDialog dialog(confirmed, MainWindow::tr("Erase and write"), state == "confirm-silent", &window);
	if (state.startsWith("confirm")) {
		dialog.show();
		target = &dialog;
	}
	if (state == "menu") {
		window.menu()->popup(window.pos());
		target = window.menu();
	}

	if (parser.isSet("shot")) {
		QTimer::singleShot(150, &app, [&] {
			app.exit(target->grab().save(parser.value("shot")) ? 0 : 1);
		});
	}
	return app.exec();
}
