// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Files.h"

#include "core/Format.h"

#include <QElapsedTimer>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lifus {

namespace {

const size_t CopyBlock = 1024 * 1024;
// Data waiting in memory is limited, so that the progress shows what really is on the drive
// and cancelling does not take long. The limit follows the speed of the drive.
const quint64 LeastFlush = 8 * MiB;
const quint64 MostFlush = 128 * MiB;
const qint64 FlushTime = 3000;
// The disk of the PC is fast, but the kernel slows everything down once a few hundred MB wait to be written.
const quint64 StagedFlush = 64 * MiB;
const quint64 SmallestDropped = 256 * 1024;
const int MaxDepth = 64;

} // namespace

QByteArray portablePath(const QByteArray &path)
{
	auto parts = path.split('/');
	for (auto &part : parts) {
		for (auto &character : part) {
			if (strchr("<>:\"|?*\\", character) || (character > 0 && character < 32))
				character = '_';
		}
		if (part.endsWith('.') || part.endsWith(' '))
			part.back() = '_';
	}
	return parts.join('/');
}

QByteArray readFile(const QString &path, qint64 maximum)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.read(maximum) : QByteArray();
}

void writeFile(const QString &path, const QByteArray &data)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(data) != data.size() || !file.flush())
		throw makeError("drive", QStringLiteral("Write %1: %2").arg(path, file.errorString()));
}

FileCopier::FileCopier(Reporter &reporter, const QString &partition, bool isStaged) :
	mReporter(reporter),
	mPartition(partition),
	mIsStaged(isStaged),
	mFlushEvery(isStaged ? StagedFlush : LeastFlush),
	mBuffer(makeBuffer(CopyBlock))
{
}

void FileCopier::scan(const QString &from, const std::function<bool(const QByteArray &)> &filter)
{
	mFrom = from.toLocal8Bit();
	mEntries.clear();
	mSize = 0;
	scanFolder(mFrom, {}, filter, mEntries, 0);
	for (const auto &entry : qAsConst(mEntries))
		mSize += entry.size;
	mReporter.log(QStringLiteral("Files: %1, %2 bytes").arg(mEntries.size()).arg(mSize));
}

void FileCopier::scanFolder(const QByteArray &root, const QByteArray &folder, const std::function<bool(const QByteArray &)> &filter,
	QVector<Entry> &entries, int depth)
{
	if (depth > MaxDepth)
		return;
	const std::unique_ptr<DIR, int (*)(DIR *)> directory(opendir((root + '/' + folder).constData()), closedir);
	if (!directory)
		throw makeError("image", QStringLiteral("Open the folder %1: %2").arg(QString::fromLocal8Bit(folder), QString::fromLocal8Bit(strerror(errno))));
	QList<QByteArray> names;
	while (const auto item = readdir(directory.get())) {
		const QByteArray name(item->d_name);
		if (name != "." && name != "..")
			names.append(name);
	}
	std::sort(names.begin(), names.end());
	for (const auto &name : qAsConst(names)) {
		mReporter.checkCancelled();
		const auto path = folder.isEmpty() ? name : folder + '/' + name;
		if (filter && !filter(path))
			continue;
		const auto full = root + '/' + path;
		struct stat info;
		if (lstat(full.constData(), &info) != 0)
			throw makeError("image", QString::fromLocal8Bit(path));
		const auto isLink = S_ISLNK(info.st_mode);
		if (isLink) {
			// FAT has no links, so the file itself is copied. Linked folders could contain themselves.
			char target[PATH_MAX];
			const auto inside = realpath(full.constData(), target) && QByteArray(target).startsWith(root + '/');
			if (!inside || stat(full.constData(), &info) != 0 || !S_ISREG(info.st_mode)) {
				mReporter.log(QStringLiteral("Link left out: ") + QString::fromLocal8Bit(path));
				continue;
			}
		}
		if (S_ISDIR(info.st_mode)) {
			entries.append({path, 0, true});
			scanFolder(root, path, filter, entries, depth + 1);
		} else if (S_ISREG(info.st_mode)) {
			entries.append({path, quint64(info.st_size), false});
		}
	}
}

void FileCopier::copy(const QString &to, bool largestFirst)
{
	if (largestFirst) {
		std::stable_sort(mEntries.begin(), mEntries.end(), [](const Entry &a, const Entry &b) {
			return a.isFolder != b.isFolder ? a.isFolder : a.size > b.size;
		});
	}
	const auto root = to.toLocal8Bit();
	mDone = 0;
	mUnflushed = 0;
	for (const auto &entry : qAsConst(mEntries)) {
		mReporter.checkCancelled();
		const auto path = portablePath(entry.path);
		if (entry.isFolder) {
			if (mkdir((root + '/' + path).constData(), 0755) != 0 && errno != EEXIST)
				throw driveError(QStringLiteral("Create ") + QString::fromLocal8Bit(path));
			continue;
		}
		copyFile(mFrom + '/' + entry.path, root, path);
	}
	flush(root);
}

void FileCopier::copyTree(const QString &from, const QString &to)
{
	const auto source = from.toLocal8Bit();
	const auto root = to.toLocal8Bit();
	QVector<Entry> entries;
	scanFolder(source, {}, {}, entries, 0);
	for (const auto &entry : qAsConst(entries)) {
		const auto full = root + '/' + entry.path;
		struct stat info;
		if (entry.isFolder) {
			if (mkdir(full.constData(), 0755) != 0 && errno != EEXIST)
				throw driveError(QStringLiteral("Create ") + QString::fromLocal8Bit(entry.path));
		} else if (stat(full.constData(), &info) != 0 || info.st_size < 256) {
			unlink(full.constData());
			copyFile(source + '/' + entry.path, root, entry.path);
		}
	}
	flush(root);
}

void FileCopier::copyFile(const QByteArray &from, const QByteArray &root, const QByteArray &path)
{
	const auto name = QString::fromLocal8Bit(path);
	const Descriptor source(open(from.constData(), O_RDONLY | O_CLOEXEC));
	if (!source.isValid())
		throw makeError("image", QStringLiteral("Open %1: %2").arg(name, QString::fromLocal8Bit(strerror(errno))));
	const Descriptor output(open((root + '/' + path).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644));
	if (!output.isValid()) {
		if (errno == EEXIST) {
			// Names that only differ in upper and lower case are the same file on the drive.
			mReporter.log(QStringLiteral("Name exists twice, left out: ") + name);
			return;
		}
		throw driveError(QStringLiteral("Create ") + name);
	}
	posix_fadvise(source.get(), 0, 0, POSIX_FADV_SEQUENTIAL);
	QCryptographicHash hash(QCryptographicHash::Blake2b_256);
	QCryptographicHash md5(QCryptographicHash::Md5);
	quint64 size = 0;
	for (;;) {
		mReporter.checkCancelled();
		const auto count = ::read(source.get(), mBuffer.get(), CopyBlock);
		if (count < 0)
			throw makeError("image", QStringLiteral("Read %1: %2").arg(name, QString::fromLocal8Bit(strerror(errno))));
		if (count == 0)
			break;
		hash.addData(mBuffer.get(), count);
		if (mWantsMd5)
			md5.addData(mBuffer.get(), count);
		for (ssize_t part = 0; part < count;) {
			const auto written = ::write(output.get(), mBuffer.get() + part, size_t(count - part));
			if (written <= 0)
				throw driveError(QStringLiteral("Write ") + name);
			part += written;
		}
		size += quint64(count);
		mDone += quint64(count);
		mUnflushed += quint64(count);
		if (mIsStaged && mUnflushed >= mFlushEvery) {
			writeOutStaged(output.get());
			dropCache(source.get());
		} else if (mUnflushed >= mFlushEvery) {
			QElapsedTimer time;
			time.start();
			if (fdatasync(output.get()) != 0)
				throw driveError(QStringLiteral("Write ") + name);
			flush(root);
			dropCache(source.get());
			dropCache(output.get());
			mFlushEvery = qBound(LeastFlush, time.elapsed() < FlushTime / 2 ? mFlushEvery * 2 : time.elapsed() > FlushTime * 2 ? mFlushEvery / 2 : mFlushEvery, MostFlush);
		}
		mReporter.addBytes(quint64(count));
		mReporter.progress(double(mDone) / double(qMax<quint64>(mSize, 1)), name, mDone, mSize);
	}
	dropCache(source.get());
	// Tiny files are not worth opening them again.
	if (size >= SmallestDropped)
		mCached.append(root + '/' + path);
	mHashes.insert(path, hash.result());
	if (mWantsMd5)
		mMd5.insert(path, md5.result());
	mSizes.insert(path, size);
}

// Does not wait until the disk of the PC emptied its own cache, which takes long on some and only matters at the end.
void FileCopier::writeOutStaged(int output)
{
	mUnflushed = 0;
	auto worked = writeOut(output, 0, 0);
	for (const auto &path : qAsConst(mCached)) {
		const Descriptor file(open(path.constData(), O_RDONLY | O_CLOEXEC));
		worked = worked && (!file.isValid() || writeOut(file.get(), 0, 0));
	}
	mCached.clear();
	// ntfs-3g writes through the cache of the partition.
	const Descriptor partition(open(mPartition.toLocal8Bit().constData(), O_RDONLY | O_CLOEXEC));
	if (!worked || (partition.isValid() && !writeOut(partition.get(), 0, 0)))
		throw makeError("internal", QStringLiteral("Write the temporary file: ") + QString::fromLocal8Bit(strerror(errno)));
}

void FileCopier::flush(const QByteArray &folder)
{
	mUnflushed = 0;
	const Descriptor root(open(folder.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
	// ntfs-3g writes through the cache of the partition, which has to be flushed as well.
	const Descriptor partition(open(mPartition.toLocal8Bit().constData(), O_RDONLY | O_CLOEXEC));
	if ((root.isValid() && syncfs(root.get()) != 0) || (partition.isValid() && fsync(partition.get()) != 0))
		throw driveError(QStringLiteral("Write the last data"));
	for (const auto &path : qAsConst(mCached)) {
		const Descriptor file(open(path.constData(), O_RDONLY | O_CLOEXEC));
		if (file.isValid())
			dropCache(file.get());
	}
	mCached.clear();
	if (partition.isValid())
		dropCache(partition.get());
}

QByteArray FileCopier::hashFile(const QByteArray &path, bool isDrive, QCryptographicHash *md5)
{
	const Descriptor file(open(path.constData(), O_RDONLY | O_CLOEXEC));
	if (!file.isValid())
		return {};
	posix_fadvise(file.get(), 0, 0, POSIX_FADV_SEQUENTIAL);
	QCryptographicHash hash(QCryptographicHash::Blake2b_256);
	quint64 cached = 0;
	for (;;) {
		mReporter.checkCancelled();
		const auto count = ::read(file.get(), mBuffer.get(), CopyBlock);
		if (count < 0) {
			if (errno == ENODEV || errno == ENXIO)
				throw driveError(QStringLiteral("Read ") + QString::fromLocal8Bit(path));
			return {};
		}
		if (count == 0)
			break;
		cached += quint64(count);
		if (cached >= StagedFlush) {
			dropCache(file.get());
			cached = 0;
		}
		hash.addData(mBuffer.get(), count);
		if (md5)
			md5->addData(mBuffer.get(), count);
		if (isDrive) {
			mDone += quint64(count);
			mReporter.addBytes(quint64(count));
			mReporter.progress(double(mDone) / double(qMax<quint64>(mSize, 1)));
		}
	}
	return hash.result();
}

void FileCopier::record(const QString &root, const QByteArray &path)
{
	const auto full = root.toLocal8Bit() + '/' + path;
	struct stat info;
	if (stat(full.constData(), &info) != 0)
		throw driveError(QStringLiteral("Read ") + QString::fromLocal8Bit(path));
	QCryptographicHash md5(QCryptographicHash::Md5);
	mHashes.insert(path, hashFile(full, false, mWantsMd5 ? &md5 : nullptr));
	if (mWantsMd5)
		mMd5.insert(path, md5.result());
	mChanged.insert(path);
	mSizes.insert(path, quint64(info.st_size));
}

void FileCopier::verify(const QString &root)
{
	mDone = 0;
	mSize = 0;
	for (const auto size : qAsConst(mSizes))
		mSize += size;
	QStringList wrong;
	auto paths = mHashes.keys();
	std::sort(paths.begin(), paths.end());
	for (const auto &path : qAsConst(paths)) {
		if (hashFile(root.toLocal8Bit() + '/' + path, true) != mHashes.value(path))
			wrong.append(QString::fromLocal8Bit(path));
	}
	if (!wrong.isEmpty())
		throw makeError("verify", QStringLiteral("Files that differ: ") + wrong.mid(0, 50).join(QStringLiteral(", ")));
	mReporter.log(QStringLiteral("Checked %1 files").arg(paths.size()));
}

} // namespace lifus
