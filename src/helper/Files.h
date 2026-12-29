// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/System.h"

#include <QHash>
#include <QSet>

#include <functional>

namespace lifus {

// Copies the files of a mounted image to a mounted drive and compares them later.
class FileCopier
{
public:
	FileCopier(Reporter &reporter, const QString &partition);

	// Finds everything below a folder. Paths that the filter refuses are left out.
	void scan(const QString &from, const std::function<bool(const QByteArray &)> &filter = {});
	quint64 size() const { return mSize; }
	void copy(const QString &to);
	// Copies a tree right away, e.g. the files of an EFI image. Existing files are kept unless they are too small to be real.
	void copyTree(const QString &from, const QString &to);

	// Records a file that was created or changed after it was copied.
	void record(const QString &root, const QByteArray &path);
	void forget(const QByteArray &path) { mHashes.remove(path); }
	QList<QByteArray> files() const { return mHashes.keys(); }
	void verify(const QString &root);

private:
	struct Entry
	{
		QByteArray path;
		quint64 size;
		bool isFolder;
	};
	void scanFolder(const QByteArray &root, const QByteArray &folder, const std::function<bool(const QByteArray &)> &filter,
		QVector<Entry> &entries, int depth);
	void copyFile(const QByteArray &from, const QByteArray &root, const QByteArray &path);
	QByteArray hashFile(const QByteArray &path, bool isDrive);
	void flush(const QByteArray &folder);

	Reporter &mReporter;
	QString mPartition;
	QByteArray mFrom;
	QVector<Entry> mEntries;
	QHash<QByteArray, QByteArray> mHashes;
	QHash<QByteArray, quint64> mSizes;
	quint64 mSize = 0;
	quint64 mDone = 0;
	quint64 mUnflushed = 0;
	AlignedBuffer mBuffer;
};

// FAT and NTFS do not accept some of the characters that Linux allows.
QByteArray portablePath(const QByteArray &path);

QByteArray readFile(const QString &path, qint64 maximum = 4 * 1024 * 1024);
void writeFile(const QString &path, const QByteArray &data);

} // namespace lifus
