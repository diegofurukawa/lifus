// SPDX-License-Identifier: GPL-3.0-or-later
// The requests follow Fido, Copyright (C) 2019-2026 Pete Batard, https://github.com/pbatard/Fido
#include "app/WindowsDownload.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QUuid>

namespace lifus {

namespace {

const QString Organization = QStringLiteral("y6jn8c31");
const QString Profile = QStringLiteral("606624d44113");
const QString Instance = QStringLiteral("560dc9f3-1aa5-4a2f-b63c-9e18f8d0e175");
const QString Connector = QStringLiteral("https://www.microsoft.com/software-download-connector/api/");
const int Timeout = 30000;

QString localeName()
{
	// The service has no answer for a system without a language.
	const QLocale locale;
	return locale.language() == QLocale::C ? QStringLiteral("en-US") : locale.name().replace(QLatin1Char('_'), QLatin1Char('-'));
}
const int X64 = 1;

QUrl makeUrl(const QString &address, const QVector<QPair<QString, QString>> &values)
{
	QUrlQuery query;
	for (const auto &value : values)
		query.addQueryItem(value.first, value.second);
	QUrl url(address);
	url.setQuery(query);
	return url;
}

QString serviceError(const QJsonObject &answer)
{
	const auto errors = answer.value(QLatin1String("Errors")).toArray();
	if (errors.isEmpty())
		return {};
	const auto error = errors.first().toObject();
	return QStringLiteral("%1 (type %2)").arg(error.value(QLatin1String("Value")).toString()).arg(error.value(QLatin1String("Type")).toInt());
}

bool isMicrosoft(const QUrl &url)
{
	return url.scheme() == QLatin1String("https") && url.host().endsWith(QLatin1String(".microsoft.com"));
}

} // namespace

WindowsDownload::WindowsDownload(QObject *parent) :
	QObject(parent)
{
	mNetwork.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

QVector<WindowsDownload::Release> WindowsDownload::releases()
{
	return {
		{QStringLiteral("Windows 11"), {3813, 3816}, QUrl(QStringLiteral("https://www.microsoft.com/software-download/windows11"))},
		{QStringLiteral("Windows 10"), {2618}, QUrl(QStringLiteral("https://www.microsoft.com/software-download/windows10ISO"))}};
}

void WindowsDownload::get(const QUrl &url, const Handler &handler)
{
	QNetworkRequest request(url);
	request.setTransferTimeout(Timeout);
	request.setRawHeader("User-Agent", "Mozilla/5.0 (X11; Linux x86_64) Gecko/20100101 Firefox/140.0");
	request.setRawHeader("Referer", mRelease.page.toEncoded());
	mReply = mNetwork.get(request);
	connect(mReply, &QNetworkReply::finished, this, [this, reply = mReply, handler] {
		reply->deleteLater();
		if (reply != mReply)
			return;
		mReply = nullptr;
		if (reply->error() != QNetworkReply::NoError) {
			emit log(QStringLiteral("Microsoft: ") + reply->errorString());
			const auto refused = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 403;
			fail(refused ? tr("The access was denied.") : tr("Microsoft could not be reached. Check the internet connection."), refused);
			return;
		}
		handler(reply->readAll());
	});
}

void WindowsDownload::startSession(const std::function<void(const QString &)> &ready)
{
	// The service only answers sessions that went through these pages.
	const auto session = QUuid::createUuid().toString(QUuid::WithoutBraces);
	get(makeUrl(QStringLiteral("https://vlscppe.microsoft.com/tags"), {{"org_id", Organization}, {"session_id", session}}),
		[this, session, ready](const QByteArray &) {
			get(makeUrl(QStringLiteral("https://ov-df.microsoft.com/mdt.js"),
				{{"instanceId", Instance}, {"PageId", "si"}, {"session_id", session}}), [this, session, ready](const QByteArray &script) {
				const auto text = QString::fromUtf8(script);
				static const QRegularExpression wExpression(QStringLiteral("[?&]w=([A-F0-9]+)"));
				static const QRegularExpression ticksExpression(QStringLiteral("rticks\\=\"\\+?(\\d+)"));
				const auto w = wExpression.match(text).captured(1);
				const auto ticks = ticksExpression.match(text).captured(1);
				if (w.isEmpty() || ticks.isEmpty()) {
					fail(tr("Microsoft changed its download page."), true);
					return;
				}
				get(makeUrl(QStringLiteral("https://ov-df.microsoft.com/"), {{"session_id", session}, {"CustomerId", Instance}, {"PageId", "si"},
					{"w", w}, {"mdt", QString::number(QDateTime::currentMSecsSinceEpoch())}, {"rticks", ticks}}),
					[session, ready](const QByteArray &) { ready(session); });
			});
		});
}

void WindowsDownload::fetchLanguages(const Release &release)
{
	cancel();
	mRelease = release;
	mLanguages.clear();
	mLastError.clear();
	fetchEdition(0);
}

void WindowsDownload::fetchEdition(int index)
{
	if (index >= mRelease.editions.size()) {
		if (mLanguages.isEmpty())
			fail(mLastError.isEmpty() ? tr("Microsoft offers no languages at the moment.") : mLastError, true);
		else
			emit languagesReady(mLanguages);
		return;
	}
	startSession([this, index](const QString &session) {
		get(makeUrl(Connector + QStringLiteral("getskuinformationbyproductedition"), {{"profile", Profile},
			{"productEditionId", QString::number(mRelease.editions[index])}, {"SKU", "undefined"}, {"friendlyFileName", "undefined"},
			{"Locale", localeName()}, {"sessionID", session}}),
			[this, index, session](const QByteArray &answer) {
				QString error;
				const auto languages = parseLanguages(answer, session, error);
				if (!error.isEmpty()) {
					emit log(QStringLiteral("Microsoft: ") + error);
					mLastError = error;
				}
				for (const auto &language : languages) {
					auto known = false;
					for (auto &existing : mLanguages) {
						if (existing.id == language.id) {
							existing.offers += language.offers;
							known = true;
						}
					}
					if (!known)
						mLanguages.append(language);
				}
				fetchEdition(index + 1);
			});
	});
}

QVector<WindowsDownload::Language> WindowsDownload::parseLanguages(const QByteArray &json, const QString &session, QString &error)
{
	const auto answer = QJsonDocument::fromJson(json).object();
	error = serviceError(answer);
	QVector<Language> result;
	const auto items = answer.value(QLatin1String("Skus")).toArray();
	for (const auto &item : items) {
		const auto sku = item.toObject();
		const auto name = sku.value(QLatin1String("LocalizedLanguage")).toString();
		const auto id = sku.value(QLatin1String("Language")).toString();
		const auto number = sku.value(QLatin1String("Id")).toVariant().toString();
		if (!id.isEmpty() && !number.isEmpty())
			result.append({name.isEmpty() ? id : name, id, {{number, session}}});
	}
	return result;
}

QUrl WindowsDownload::parseLink(const QByteArray &json, QString &error)
{
	const auto answer = QJsonDocument::fromJson(json).object();
	error = serviceError(answer);
	const auto options = answer.value(QLatin1String("ProductDownloadOptions")).toArray();
	for (const auto &item : options) {
		const auto option = item.toObject();
		const QUrl url(option.value(QLatin1String("Uri")).toString());
		if (option.value(QLatin1String("DownloadType")).toInt() == X64 && isMicrosoft(url))
			return url;
	}
	return {};
}

void WindowsDownload::download(const Language &language, const QString &folder)
{
	cancel();
	mLanguage = language;
	mFolder = folder;
	mLastError.clear();
	fetchLink(0);
}

void WindowsDownload::fetchLink(int index)
{
	if (index >= mLanguage.offers.size()) {
		fail(mLastError.isEmpty() ? tr("Microsoft offers no 64 bit image for this language.") : mLastError, true);
		return;
	}
	const auto offer = mLanguage.offers[index];
	get(makeUrl(Connector + QStringLiteral("GetProductDownloadLinksBySku"), {{"profile", Profile}, {"productEditionId", "undefined"},
		{"SKU", offer.first}, {"friendlyFileName", "undefined"}, {"Locale", localeName()},
		{"sessionID", offer.second}}), [this, index](const QByteArray &answer) {
		QString error;
		const auto url = parseLink(answer, error);
		if (url.isValid()) {
			transfer(url);
			return;
		}
		if (!error.isEmpty()) {
			emit log(QStringLiteral("Microsoft: ") + error);
			mLastError = error;
		}
		fetchLink(index + 1);
	});
}

void WindowsDownload::transfer(const QUrl &url)
{
	mPath = mFolder + QLatin1Char('/') + QFileInfo(url.path()).fileName();
	if (QFile::exists(mPath)) {
		emit finished(mPath);
		return;
	}
	// An interrupted download goes on where it stopped.
	mFile.setFileName(mPath + QStringLiteral(".part"));
	if (!mFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
		fail(tr("The file cannot be saved: %1").arg(mFile.errorString()));
		return;
	}
	mOffset = mFile.size();
	emit log(QStringLiteral("Download to %1, starting at %2").arg(mPath).arg(mOffset));
	QNetworkRequest request(url);
	request.setTransferTimeout(Timeout);
	if (mOffset > 0)
		request.setRawHeader("Range", "bytes=" + QByteArray::number(mOffset) + '-');
	mReply = mNetwork.get(request);
	mReply->setReadBufferSize(16 * 1024 * 1024);
	connect(mReply, &QNetworkReply::readyRead, this, &WindowsDownload::received);
	connect(mReply, &QNetworkReply::finished, this, &WindowsDownload::transferred);
}

void WindowsDownload::received()
{
	const auto status = mReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	if (status != 200 && status != 206)
		return;
	if (status == 200 && mOffset > 0) {
		// The server sends the file from the start.
		mFile.resize(0);
		mOffset = 0;
	}
	const auto data = mReply->readAll();
	if (mFile.write(data) != data.size()) {
		fail(tr("The file cannot be saved: %1").arg(mFile.errorString()));
		return;
	}
	const auto length = mReply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
	emit progress(mFile.size(), length > 0 ? mOffset + length : 0);
}

void WindowsDownload::transferred()
{
	const auto reply = mReply;
	if (!reply || sender() != reply)
		return;
	const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	// 416 means that the whole file was there before.
	if (reply->error() != QNetworkReply::NoError && status != 416) {
		fail(reply->errorString());
		return;
	}
	if (reply->bytesAvailable() > 0)
		received();
	if (!mReply)
		return;
	const auto length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
	mReply = nullptr;
	reply->deleteLater();
	mFile.close();
	if (status != 416 && length > 0 && QFileInfo(mFile.fileName()).size() != mOffset + length) {
		fail(tr("The download is incomplete. Start it again to go on."));
		return;
	}
	if (!QFile::rename(mFile.fileName(), mPath)) {
		fail(tr("The file cannot be saved: %1").arg(mPath));
		return;
	}
	emit finished(mPath);
}

void WindowsDownload::cancel()
{
	const auto reply = mReply;
	mReply = nullptr;
	if (reply) {
		disconnect(reply, nullptr, this, nullptr);
		reply->abort();
		reply->deleteLater();
	}
	mFile.close();
}

void WindowsDownload::fail(const QString &message, bool blocked)
{
	cancel();
	emit log(QStringLiteral("Download failed: ") + message);
	emit failed(message, blocked);
}

} // namespace lifus
