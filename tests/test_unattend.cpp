// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Unattend.h"

#include <QXmlStreamReader>
#include <QtTest>

#include <functional>

using namespace lifus;

class TestUnattend : public QObject
{
	Q_OBJECT
private:
	static QString create(const WindowsOptions &options)
	{
		ImageInfo image;
		image.windowsArchitecture = QStringLiteral("amd64");
		image.windowsLanguage = QStringLiteral("pt-BR");
		return createUnattend(options, image, {QStringLiteral("pt-BR"), QStringLiteral("E. South America Standard Time")});
	}
	static void checkXml(const QString &text)
	{
		QXmlStreamReader xml(text);
		while (!xml.atEnd())
			xml.readNext();
		QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
	}

private slots:
	void isEmptyWithoutChoices()
	{
		QVERIFY(create({}).isEmpty());
		// This one changes the setup itself and needs no answer file.
		WindowsOptions options;
		options.bypassRequirements = true;
		QVERIFY(create(options).isEmpty());
	}
	void holdsEveryChoice()
	{
		WindowsOptions options;
		options.noOnlineAccount = options.noDataCollection = options.useRegion = options.noBitLocker = options.removeExtras = true;
		options.accountName = QStringLiteral(" João & Ana ");
		const auto text = create(options);
		checkXml(text);
		for (const auto part : {"pass=\"specialize\"", "pass=\"oobeSystem\"", "BypassNRO", "<ProtectYourPC>3</ProtectYourPC>",
				"<TimeZone>E. South America Standard Time</TimeZone>", "<Name>João &amp; Ana</Name>", "<UserLocale>pt-BR</UserLocale>",
				"<PreventDeviceEncryption>true</PreventDeviceEncryption>", "TurnOffWindowsCopilot", "OneDriveSetup.exe",
				"processorArchitecture=\"amd64\"", "/logonpasswordchg:yes", "xmlns=\"urn:schemas-microsoft-com:unattend\""})
			QVERIFY2(text.contains(QString::fromUtf8(part)), part);
	}
	void ordersComponentsLikeWindowsExpects()
	{
		WindowsOptions options;
		options.noOnlineAccount = true;
		const auto text = create(options);
		checkXml(text);
		QCOMPARE(text.count(QStringLiteral("<component ")), 1);
		QVERIFY(!text.contains(QStringLiteral("oobeSystem")));
	}
	void installsSilentlyOnlyWithAllAnswers()
	{
		ImageInfo image;
		image.windowsBuild = 26200;
		image.windowsLanguage = QStringLiteral("pt-BR");
		image.windowsEditions = {{1, QStringLiteral("Home"), 1}, {6, QStringLiteral("Pro"), 1}};
		const Region region {QStringLiteral("pt-BR"), QStringLiteral("E. South America Standard Time")};
		WindowsOptions options;
		options.silentInstall = options.noDataCollection = options.useRegion = true;
		options.accountName = QStringLiteral("Ana");
		options.editionIndex = 6;
		const auto text = createUnattend(options, image, region);
		QVERIFY(text.contains(QStringLiteral("cmd /c X:\\lifus-disks.cmd")));
		QVERIFY(createDiskCheck().contains(QStringLiteral("if not \"%count%\"==\"0x2\" goto stop\r\n")));
		checkXml(text);
		for (const auto part : {"pass=\"windowsPE\"", "<WillWipeDisk>true</WillWipeDisk>", "<Value>6</Value>", "HideWirelessSetupInOOBE",
				"<UILanguage>pt-BR</UILanguage>"})
			QVERIFY2(text.contains(QLatin1String(part)), part);
		// The drive is looked for before the disk is erased.
		QVERIFY(text.indexOf(QStringLiteral("RUFUS_BOOT")) < text.indexOf(QStringLiteral("WillWipeDisk")));
		QVERIFY(text.indexOf(QStringLiteral("<DiskID>1</DiskID>")) < text.indexOf(QStringLiteral("RUFUS_BOOT")));

		const auto refuses = [&](const std::function<void(WindowsOptions &, ImageInfo &)> &change) {
			auto otherOptions = options;
			auto otherImage = image;
			change(otherOptions, otherImage);
			return !createUnattend(otherOptions, otherImage, region).contains(QStringLiteral("WillWipeDisk"));
		};
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.silentInstall = false; }));
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.noDataCollection = false; }));
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.useRegion = false; }));
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.accountName.clear(); }));
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.accountName = QStringLiteral("a/b"); }));
		QVERIFY(refuses([](WindowsOptions &o, ImageInfo &) { o.editionIndex = 2; }));
		QVERIFY(refuses([](WindowsOptions &, ImageInfo &i) { i.windowsBuild = 19045; }));
		QVERIFY(refuses([](WindowsOptions &, ImageInfo &i) { i.windowsLanguage.clear(); }));
	}
	void refusesBadAccountNames()
	{
		QVERIFY(accountNameProblem(QStringLiteral("Diego")).isEmpty());
		QVERIFY(accountNameProblem(QStringLiteral("Maria da Silva")).isEmpty());
		for (const auto name : {"", "  ", "Administrador", "guest", "a/b", "x\"y", "nome.", "a%b"})
			QVERIFY2(!accountNameProblem(QString::fromUtf8(name)).isEmpty(), name);
		WindowsOptions options;
		options.accountName = QStringLiteral("a\" & format c:");
		QVERIFY(create(options).isEmpty());
	}
	void knowsWindowsTimeZones()
	{
		qputenv("TZ", "America/Sao_Paulo");
		QCOMPARE(Region::ofThisPc().timeZone, QStringLiteral("E. South America Standard Time"));
	}
};

QTEST_GUILESS_MAIN(TestUnattend)
#include "test_unattend.moc"
