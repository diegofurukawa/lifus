// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QVector>

#include <functional>

class QNetworkReply;

namespace lifus {

// Asks Microsoft for the address of a Windows image and downloads it, like the page on microsoft.com does.
class WindowsDownload : public QObject
{
	Q_OBJECT
public:
	struct Release
	{
		QString name;
		// One for each processor architecture.
		QVector<int> editions;
		QUrl page;
	};
	struct Language
	{
		QString name;
		QString id;
		// The number of the product and the session it was offered in.
		QVector<QPair<QString, QString>> offers;
	};

	explicit WindowsDownload(QObject *parent = nullptr);
	static QVector<Release> releases();

	void fetchLanguages(const Release &release);
	void download(const Language &language, const QString &folder);
	void cancel();

	// Reads the answers of the service. Public for the tests.
	static QVector<Language> parseLanguages(const QByteArray &json, const QString &session, QString &error);
	static QUrl parseLink(const QByteArray &json, QString &error);

signals:
	void languagesReady(const QVector<lifus::WindowsDownload::Language> &languages);
	void progress(qint64 done, qint64 total);
	void finished(const QString &path);
	// Blocked tells that Microsoft refuses the request, so that the browser is the way to go.
	void failed(const QString &message, bool blocked);
	void log(const QString &text);

private:
	using Handler = std::function<void(const QByteArray &)>;
	void get(const QUrl &url, const Handler &handler);
	void startSession(const std::function<void(const QString &)> &ready);
	void fetchEdition(int index);
	void fetchLink(int index);
	void transfer(const QUrl &url);
	void received();
	void transferred();
	void fail(const QString &message, bool blocked = false);

	QNetworkAccessManager mNetwork;
	QNetworkReply *mReply = nullptr;
	Release mRelease;
	QVector<Language> mLanguages;
	Language mLanguage;
	QString mFolder;
	QString mLastError;
	QFile mFile;
	QString mPath;
	qint64 mOffset = 0;
};

} // namespace lifus
