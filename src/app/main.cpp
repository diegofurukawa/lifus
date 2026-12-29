// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/App.h"
#include "gui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QFileInfo>

#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

// The AppImage is one file, so the part that runs as root is started through it.
int runHelper(char **argv)
{
	const auto here = QFileInfo(QStringLiteral("/proc/self/exe")).symLinkTarget().section(QLatin1Char('/'), 0, -2);
	for (const auto &path : {here + QStringLiteral("/../lib/lifus/lifus-helper"), here + QStringLiteral("/lifus-helper")}) {
		const auto name = QFile::encodeName(path);
		if (access(name.constData(), X_OK) == 0)
			execv(name.constData(), argv + 1);
	}
	std::perror("lifus-helper");
	return 127;
}

// Without the portal of the desktop, Qt has to show its own file dialogs or none would appear.
bool hasPortal()
{
	QDBusInterface properties(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
		QStringLiteral("org.freedesktop.DBus.Properties"));
	properties.setTimeout(2000);
	const QDBusReply<QDBusVariant> version = properties.call(QStringLiteral("Get"), QStringLiteral("org.freedesktop.portal.FileChooser"),
		QStringLiteral("version"));
	return version.isValid() && version.value().variant().toUInt() > 0;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc > 1 && std::strcmp(argv[1], "--helper") == 0)
		return runHelper(argv);
	// Works without a desktop.
	if (argc > 1 && std::strcmp(argv[1], "--version") == 0) {
		std::puts("LiFus " LIFUS_VERSION);
		return 0;
	}

	// File dialogs then come from the desktop, whatever it is.
	if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME"))
		qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
	QApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("lifus"));
	QCoreApplication::setApplicationVersion(QStringLiteral(LIFUS_VERSION));
	QGuiApplication::setApplicationDisplayName(QStringLiteral("LiFus"));
	QGuiApplication::setDesktopFileName(QStringLiteral("lifus"));

	QCommandLineParser parser;
	parser.setApplicationDescription(QStringLiteral("Creates bootable USB drives"));
	parser.addHelpOption();
	parser.addVersionOption();
	parser.addPositionalArgument(QStringLiteral("image"), QStringLiteral("Image to open"), QStringLiteral("[image]"));
	parser.process(app);

	lifus::Theme::instance().install(app);
	if (!hasPortal())
		QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	lifus::App controller;
	const auto files = parser.positionalArguments();
	if (!files.isEmpty())
		controller.open(files.first());
	return app.exec();
}
