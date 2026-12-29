// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>

namespace lifus {

// Brings the md5sum.txt of an image up to date. Lines that are not mentioned stay as they are.
// The sums belong to the paths as they are listed, e.g. "EFI/BOOT/BOOTX64.EFI", without regard to upper and lower case.
QByteArray updateMd5List(const QByteArray &list, const QHash<QByteArray, QByteArray> &sums, const QHash<QByteArray, QByteArray> &newNames);
// Creates the list for an image without one. The size of all files lets the drive show its progress.
QByteArray createMd5List(const QMap<QByteArray, QByteArray> &sums, quint64 totalSize);

} // namespace lifus
