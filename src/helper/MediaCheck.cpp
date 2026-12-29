// SPDX-License-Identifier: GPL-3.0-or-later
// Follows UpdateMD5Sum() in hash.c of Rufus, Copyright (C) 1998-2026 Pete Batard.
#include "helper/MediaCheck.h"

#include "core/Format.h"
#include "core/Md5List.h"
#include "helper/Boot.h"

#include <QFile>

namespace lifus {

void addMediaCheck(const QString &root, FileCopier &files, Reporter &reporter)
{
	const QByteArray listName = "md5sum.txt";
	const auto full = [&root](const QByteArray &path) { return root + QLatin1Char('/') + QString::fromLocal8Bit(path); };
	const auto paths = files.files();
	QByteArray listPath;
	QHash<QByteArray, QByteArray> newNames;
	for (const auto &path : paths) {
		const auto lower = path.toLower();
		if (lower == listName)
			listPath = path;
		// Only these are signed for Secure Boot.
		for (const QByteArray name : {"bootx64", "bootia32", "bootaa64"}) {
			if (lower != "efi/boot/" + name + ".efi")
				continue;
			const auto original = path.left(path.size() - 4) + "_original.efi";
			if (!QFile::rename(full(path), full(original)))
				throw makeError("drive", QStringLiteral("Rename ") + QString::fromLocal8Bit(path));
			newNames.insert(lower, original);
			files.forget(path);
			files.record(root, original);
			writeFile(full(path), bootResource(QStringLiteral("md5sum/%1.efi").arg(QString::fromLatin1(name))));
			files.record(root, path);
		}
	}
	if (newNames.isEmpty()) {
		reporter.log(QStringLiteral("The image has no UEFI loader that can be checked"));
		return;
	}

	QByteArray list;
	if (listPath.isEmpty()) {
		QMap<QByteArray, QByteArray> sums;
		quint64 size = 0;
		const auto all = files.files();
		for (const auto &path : all) {
			// The checking programs themselves are not part of the list.
			if (newNames.contains(path.toLower()))
				continue;
			sums.insert(path, files.md5(path));
			size += files.fileSize(path);
		}
		list = createMd5List(sums, size);
		listPath = listName;
	} else {
		QHash<QByteArray, QByteArray> sums;
		const auto all = files.files();
		for (const auto &path : all) {
			if (files.isChanged(path) && !newNames.contains(path.toLower()))
				sums.insert(path.toLower(), files.md5(path));
		}
		// The loaders are listed under their old name.
		for (auto name = newNames.cbegin(); name != newNames.cend(); ++name)
			sums.insert(name.key(), files.md5(name.value()));
		list = updateMd5List(readFile(full(listPath), 64 * qint64(MiB)), sums, newNames);
		// The file may be read only on the image.
		QFile::remove(full(listPath));
	}
	writeFile(full(listPath), list);
	files.record(root, listPath);
	reporter.log(QStringLiteral("The drive checks %1 when it starts").arg(QString::fromLocal8Bit(listPath)));
}

} // namespace lifus
