// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Checksums.h"

#include <QCryptographicHash>
#include <QFile>

#include <future>

namespace lifus {

QVector<Checksum> calculateChecksums(const QString &path, const std::function<void(qreal)> &progress,
	const std::atomic<bool> &cancelled)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
		return {};
	QCryptographicHash hashes[] = {QCryptographicHash(QCryptographicHash::Md5), QCryptographicHash(QCryptographicHash::Sha1),
		QCryptographicHash(QCryptographicHash::Sha256), QCryptographicHash(QCryptographicHash::Sha512)};
	const auto blockSize = 8 * 1024 * 1024;
	QByteArray current(blockSize, Qt::Uninitialized);
	QByteArray next(blockSize, Qt::Uninitialized);
	auto size = file.read(current.data(), blockSize);
	qint64 done = 0;
	while (size > 0) {
		if (cancelled)
			return {};
		std::vector<std::future<void>> threads;
		for (auto &hash : hashes) {
			threads.push_back(std::async(std::launch::async, [&hash, &current, size] {
				hash.addData(current.constData(), size);
			}));
		}
		const auto nextSize = file.read(next.data(), blockSize);
		for (auto &thread : threads)
			thread.wait();
		done += size;
		progress(qreal(done) / qreal(qMax<qint64>(file.size(), 1)));
		current.swap(next);
		size = nextSize;
	}
	if (size < 0)
		return {};
	const QString names[] = {QStringLiteral("MD5"), QStringLiteral("SHA-1"), QStringLiteral("SHA-256"), QStringLiteral("SHA-512")};
	QVector<Checksum> result;
	for (auto i = 0; i < 4; ++i)
		result.append({names[i], QString::fromLatin1(hashes[i].result().toHex())});
	return result;
}

} // namespace lifus
