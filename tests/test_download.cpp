// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/WindowsDownload.h"

#include <QtTest>

using namespace lifus;

class TestDownload : public QObject
{
	Q_OBJECT
private slots:
	void readsLanguages();
	void readsLink();
	void refusesOtherServers();
	void readsErrors();
};

void TestDownload::readsLanguages()
{
	QString error;
	const auto languages = WindowsDownload::parseLanguages(
		"{\"Skus\":[{\"Id\":\"19416\",\"Language\":\"Brazilian Portuguese\",\"LocalizedLanguage\":\"Portugu\\u00eas (Brasil)\"},{\"Id\":\"\",\"Language\":\"X\"}]}",
		QStringLiteral("abc"), error);
	QCOMPARE(error, QString());
	QCOMPARE(languages.size(), 1);
	QCOMPARE(languages[0].id, QStringLiteral("Brazilian Portuguese"));
	QCOMPARE(languages[0].name, QString::fromUtf8("Portugu\xc3\xaas (Brasil)"));
	QCOMPARE(languages[0].offers.first(), qMakePair(QStringLiteral("19416"), QStringLiteral("abc")));
}

void TestDownload::readsLink()
{
	QString error;
	const auto url = WindowsDownload::parseLink("{\"ProductDownloadOptions\":[{\"DownloadType\":0,\"Uri\":\"https://software.download.prss.microsoft.com/x32.iso\"},"
		"{\"DownloadType\":1,\"Uri\":\"https://software.download.prss.microsoft.com/dbazure/Win11.iso?t=1\"}]}", error);
	QCOMPARE(url.fileName(), QStringLiteral("Win11.iso"));
}

void TestDownload::refusesOtherServers()
{
	QString error;
	for (const auto address : {"http://software.download.prss.microsoft.com/a.iso", "https://example.com/a.iso", "https://evilmicrosoft.com/a.iso"})
		QVERIFY(!WindowsDownload::parseLink(QByteArray("{\"ProductDownloadOptions\":[{\"DownloadType\":1,\"Uri\":\"") + address + "\"}]}", error).isValid());
}

void TestDownload::readsErrors()
{
	QString error;
	QVERIFY(!WindowsDownload::parseLink("{\"Errors\":[{\"Key\":\"ErrorSettings.SentinelReject\",\"Value\":\"Sentinel marked this request as rejected.\",\"Type\":9}]}", error).isValid());
	QVERIFY(error.contains(QStringLiteral("Sentinel")));
	QVERIFY(!WindowsDownload::parseLink("not json", error).isValid());
}

QTEST_GUILESS_MAIN(TestDownload)
#include "test_download.moc"
