// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Format.h"

#include <QLocale>

namespace lifus {

QString humanSize(quint64 bytes, int decimals)
{
	const QLocale locale;
	auto text = locale.formattedDataSize(qint64(bytes), bytes < GB ? 0 : decimals, QLocale::DataSizeSIFormat);
	// "32 GB" instead of "32.0 GB".
	if (decimals == 1 && bytes >= GB)
		text.replace(QString(locale.decimalPoint()) + locale.zeroDigit() + QLatin1Char(' '), QStringLiteral(" "));
	return text;
}

QString fileSystemName(FileSystem fileSystem)
{
	switch (fileSystem) {
	case FileSystem::Fat32: return QStringLiteral("FAT32");
	case FileSystem::Ntfs: return QStringLiteral("NTFS");
	case FileSystem::ExFat: return QStringLiteral("exFAT");
	case FileSystem::Ext4: return QStringLiteral("ext4");
	}
	return {};
}

} // namespace lifus
