// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Unattend.h"

#include <QXmlStreamReader>
#include <QtTest>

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
