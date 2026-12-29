// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>
#include <functional>

namespace lifus {

struct Checksum
{
	QString name;
	QString value;
};

// Calculates MD5, SHA-1, SHA-256 and SHA-512 in one pass over the file, with a thread for each.
// Returns nothing if the file could not be read or the calculation was cancelled.
QVector<Checksum> calculateChecksums(const QString &path, const std::function<void(qreal)> &progress,
	const std::atomic<bool> &cancelled);

} // namespace lifus
