// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/System.h"

#include <QCryptographicHash>
#include <QHash>
#include <QSet>

#include <functional>

namespace lifus {

// Copies the files of a mounted image to a mounted drive and compares them later.
class FileCopier
{
public:
	// A staged partition is on the disk of the PC, which is fast enough to write in larger parts.
	FileCopier(Reporter &reporter, const QString &partition, bool isStaged);

	// Also keeps the MD5 of each file, for drives that check themselves.
	void collectMd5() { mWantsMd5 = true; }
	QByteArray md5(const QByteArray &path) const { return mMd5.value(path); }
	quint64 fileSize(const QByteArray &path) const { return mSizes.value(path); }
	// Whether the file on the drive is not the one of the image.
	bool isChanged(const QByteArray &path) const { return mChanged.contains(path); }

	// Finds everything below a folder. Paths that the filter refuses are left out.
	void scan(const QString &from, const std::function<bool(const QByteArray &)> &filter = {});
	quint64 size() const { return mSize; }
	// Large files stay in one piece on a tight file system if they come first.
	void copy(const QString &to, bool largestFirst = false);
	// Copies a tree right away, e.g. the files of an EFI image. Existing files are kept unless they are too small to be real.
	void copyTree(const QString &from, const QString &to);

	// Records a file that was created or changed after it was copied.
	void record(const QString &root, const QByteArray &path);
	void forget(const QByteArray &path) { mHashes.remove(path); mSizes.remove(path); mMd5.remove(path); }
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
	QByteArray hashFile(const QByteArray &path, bool isDrive, QCryptographicHash *md5 = nullptr);
	void flush(const QByteArray &folder);
	void writeOutStaged(int output);

	Reporter &mReporter;
	QString mPartition;
	bool mIsStaged;
	QByteArray mFrom;
	QVector<Entry> mEntries;
	QHash<QByteArray, QByteArray> mHashes;
	QHash<QByteArray, quint64> mSizes;
	QHash<QByteArray, QByteArray> mMd5;
	QSet<QByteArray> mChanged;
	bool mWantsMd5 = false;
	quint64 mSize = 0;
	quint64 mDone = 0;
	quint64 mUnflushed = 0;
	// Finished files that may still be in the cache.
	QVector<QByteArray> mCached;
	quint64 mFlushEvery;
	AlignedBuffer mBuffer;
};

// FAT and NTFS do not accept some of the characters that Linux allows.
QByteArray portablePath(const QByteArray &path);

QByteArray readFile(const QString &path, qint64 maximum = 4 * 1024 * 1024);
void writeFile(const QString &path, const QByteArray &data);

} // namespace lifus
