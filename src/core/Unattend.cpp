// SPDX-License-Identifier: GPL-3.0-or-later
// A port of CreateUnattendXml() in wue.c of Rufus, Copyright (C) 2022-2026 Pete Batard.
#include "core/Unattend.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTimeZone>
#include <QXmlStreamWriter>

namespace lifus {

namespace {

const QString Namespace = QStringLiteral("http://schemas.microsoft.com/WMIConfig/2002/State");

class Writer
{
public:
	Writer(QString *output, const QString &architecture) :
		mXml(output),
		mArchitecture(architecture)
	{
		mXml.setAutoFormatting(true);
		mXml.setAutoFormattingIndent(2);
		mXml.writeStartDocument();
		mXml.writeStartElement(QStringLiteral("unattend"));
		mXml.writeDefaultNamespace(QStringLiteral("urn:schemas-microsoft-com:unattend"));
	}
	void startPass(const QString &name)
	{
		start("settings");
		mXml.writeAttribute(QStringLiteral("pass"), name);
	}
	void startComponent(const QString &name)
	{
		start("component");
		mXml.writeAttribute(QStringLiteral("name"), name);
		mXml.writeAttribute(QStringLiteral("processorArchitecture"), mArchitecture);
		mXml.writeAttribute(QStringLiteral("language"), QStringLiteral("neutral"));
		mXml.writeAttribute(QStringLiteral("xmlns:wcm"), Namespace);
		mXml.writeAttribute(QStringLiteral("publicKeyToken"), QStringLiteral("31bf3856ad364e35"));
		mXml.writeAttribute(QStringLiteral("versionScope"), QStringLiteral("nonSxS"));
	}
	void start(const char *name) { mXml.writeStartElement(QString::fromLatin1(name)); }
	void startAdded(const char *name)
	{
		start(name);
		mXml.writeAttribute(QStringLiteral("wcm:action"), QStringLiteral("add"));
	}
	void text(const char *name, const QString &value) { mXml.writeTextElement(QString::fromLatin1(name), value); }
	void end() { mXml.writeEndElement(); }
	void commands(const char *list, const char *item, const char *field, const QStringList &commands)
	{
		if (commands.isEmpty())
			return;
		start(list);
		for (auto i = 0; i < commands.size(); ++i) {
			startAdded(item);
			text("Order", QString::number(i + 1));
			text(field, commands[i]);
			end();
		}
		end();
	}
	void finish() { mXml.writeEndDocument(); }

private:
	QXmlStreamWriter mXml;
	QString mArchitecture;
};

QString registryValue(const char *key, const char *name, int value)
{
	return QStringLiteral("reg add \"%1\" /v %2 /t REG_DWORD /d %3 /f").arg(QLatin1String(key), QLatin1String(name)).arg(value);
}

QStringList removePackage(const QString &name)
{
	const auto shell = QStringLiteral("PowerShell -NonInteractive -WindowStyle Hidden -Command \"%1\"");
	return {shell.arg(QStringLiteral("Get-AppxProvisionedPackage -Online | Where-Object {$_.PackageName -like '*%1*'} |"
			" Remove-AppxProvisionedPackage -Online").arg(name)),
		shell.arg(QStringLiteral("Get-AppxPackage -AllUsers *%1* | Remove-AppxPackage -AllUsers").arg(name))};
}

QStringList setupCommands(const WindowsOptions &options)
{
	QStringList result;
	if (options.noOnlineAccount)
		result += registryValue("HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\OOBE", "BypassNRO", 1);
	if (options.removeExtras) {
		result += registryValue("HKLM\\Software\\Policies\\Microsoft\\Windows\\OneDrive", "DisableFileSyncNGSC", 1);
		result += QStringLiteral("PowerShell -NonInteractive -WindowStyle Hidden -Command \""
			"Remove-Item -Path $env:SystemRoot\\System32\\OneDriveSetup.exe -Force -Confirm:$false; "
			"Remove-Item -Path $env:SystemRoot\\SysWOW64\\OneDriveSetup.exe -Force -Confirm:$false;\"");
		result += removePackage(QStringLiteral("Teams"));
		result += removePackage(QStringLiteral("Copilot"));
	}
	return result;
}

QStringList firstLogonCommands(const WindowsOptions &options)
{
	QStringList result;
	if (!options.accountName.isEmpty()) {
		// The account starts without a password, so Windows asks for one the next time.
		result += QStringLiteral("net user \"%1\" /logonpasswordchg:yes").arg(options.accountName);
		// The command above may bring back passwords that expire after 90 days.
		result += QStringLiteral("net accounts /maxpwage:unlimited");
	}
	if (options.removeExtras) {
		result += registryValue("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", "ShowCopilotButton", 0);
		result += registryValue("HKLM\\Software\\Policies\\Microsoft\\Windows\\WindowsCopilot", "TurnOffWindowsCopilot", 1);
		result += registryValue("HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Communications", "ConfigureChatAutoInstall", 0);
	}
	return result;
}

} // namespace

Region Region::ofThisPc()
{
	const auto locale = QLocale::system();
	Region region;
	region.locale = locale.language() == QLocale::C ? QStringLiteral("en-US") : locale.name().replace(QLatin1Char('_'), QLatin1Char('-'));
	region.timeZone = QString::fromUtf8(QTimeZone::ianaIdToWindowsId(QTimeZone::systemTimeZoneId()));
	return region;
}

QString accountNameProblem(const QString &name)
{
	const auto trimmed = name.trimmed();
	// Windows creates these accounts by itself, under a name that depends on the language.
	const QStringList reserved = {
		QStringLiteral("Administrator"), QStringLiteral("Järjestelmänvalvoja"), QStringLiteral("Administrateur"),
		QStringLiteral("Rendszergazda"), QStringLiteral("Administrador"), QStringLiteral("Администратор"),
		QStringLiteral("Administratör"), QStringLiteral("Guest"), QStringLiteral("Convidado"), QStringLiteral("DefaultAccount"),
		QStringLiteral("WDAGUtilityAccount"), QStringLiteral("HelpAssistant"), QStringLiteral("KRBTGT"), QStringLiteral("Local"),
		QStringLiteral("NONE"), QStringLiteral("SYSTEM")};
	if (trimmed.isEmpty())
		return QCoreApplication::translate("Unattend", "Enter a name for the account.");
	if (reserved.contains(trimmed, Qt::CaseInsensitive))
		return QCoreApplication::translate("Unattend", "Windows reserves this account name.");
	for (const auto character : trimmed) {
		if (QStringLiteral("/\\[]:;|=,+*?<>\"%@").contains(character) || !character.isPrint())
			return QCoreApplication::translate("Unattend", "The account name cannot contain %1").arg(character);
	}
	return trimmed.endsWith(QLatin1Char('.')) ? QCoreApplication::translate("Unattend", "The account name cannot end with a dot.") : QString();
}

QString createUnattend(const WindowsOptions &selected, const ImageInfo &image, const Region &region)
{
	auto options = selected;
	options.accountName = options.accountName.trimmed();
	if (!options.accountName.isEmpty() && !accountNameProblem(options.accountName).isEmpty())
		options.accountName.clear();
	const auto setup = setupCommands(options);
	const auto logon = firstLogonCommands(options);
	const auto shell = options.noDataCollection || options.useRegion || !logon.isEmpty();
	if (setup.isEmpty() && !shell && !options.noBitLocker)
		return {};

	QString result;
	Writer xml(&result, image.windowsArchitecture.isEmpty() ? QStringLiteral("amd64") : image.windowsArchitecture);
	if (!setup.isEmpty()) {
		xml.startPass(QStringLiteral("specialize"));
		xml.startComponent(QStringLiteral("Microsoft-Windows-Deployment"));
		xml.commands("RunSynchronous", "RunSynchronousCommand", "Path", setup);
		xml.end();
		xml.end();
	}
	if (shell || options.noBitLocker) {
		xml.startPass(QStringLiteral("oobeSystem"));
		if (shell) {
			xml.startComponent(QStringLiteral("Microsoft-Windows-Shell-Setup"));
			if (options.noDataCollection) {
				xml.start("OOBE");
				xml.text("HideEULAPage", QStringLiteral("true"));
				// Despite its name, 3 turns off sending data to Microsoft.
				xml.text("ProtectYourPC", QStringLiteral("3"));
				xml.end();
			}
			if (options.useRegion && !region.timeZone.isEmpty())
				xml.text("TimeZone", region.timeZone);
			if (!options.accountName.isEmpty()) {
				xml.start("UserAccounts");
				xml.start("LocalAccounts");
				xml.startAdded("LocalAccount");
				xml.text("Name", options.accountName);
				xml.text("DisplayName", options.accountName);
				xml.text("Group", QStringLiteral("Administrators;Power Users"));
				// An empty password is the encoded word "Password".
				xml.start("Password");
				xml.text("Value", QStringLiteral("UABhAHMAcwB3AG8AcgBkAA=="));
				xml.text("PlainText", QStringLiteral("false"));
				xml.end();
				xml.end();
				xml.end();
				xml.end();
			}
			xml.commands("FirstLogonCommands", "SynchronousCommand", "CommandLine", logon);
			xml.end();
		}
		if (options.useRegion) {
			xml.startComponent(QStringLiteral("Microsoft-Windows-International-Core"));
			xml.text("InputLocale", region.locale);
			xml.text("SystemLocale", region.locale);
			// Windows can only show a language that the image contains.
			if (!image.windowsLanguage.isEmpty())
				xml.text("UILanguage", image.windowsLanguage);
			xml.text("UserLocale", region.locale);
			xml.end();
		}
		if (options.noBitLocker) {
			xml.startComponent(QStringLiteral("Microsoft-Windows-SecureStartup-FilterDriver"));
			xml.text("PreventDeviceEncryption", QStringLiteral("true"));
			xml.end();
			xml.startComponent(QStringLiteral("Microsoft-Windows-EnhancedStorage-Adm"));
			xml.text("TCGSecurityActivationDisabled", QStringLiteral("1"));
			xml.end();
		}
		xml.end();
	}
	xml.finish();
	return result;
}

} // namespace lifus
