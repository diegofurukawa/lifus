// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ImageStream.h"

#include <QByteArray>

#include <archive.h>
#include <archive_entry.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lifus {

namespace {

const size_t InputBlock = 1024 * 1024;
const qint64 DropSize = 16 * 1024 * 1024;

} // namespace

bool ImageStream::isCompressed(int descriptor)
{
	char start[6] = {};
	if (pread(descriptor, start, sizeof(start), 0) != ssize_t(sizeof(start)))
		return false;
	for (const auto &magic : {QByteArray("\x1f\x8b", 2), QByteArray("\xfd" "7zXZ\0", 6), QByteArray("\x28\xb5\x2f\xfd", 4),
			QByteArray("BZh", 3), QByteArray("PK\x03\x04", 4)}) {
		if (memcmp(start, magic.constData(), size_t(magic.size())) == 0)
			return true;
	}
	return false;
}

ImageStream::ImageStream(int descriptor) :
	mDescriptor(descriptor)
{
	struct stat info;
	if (fstat(descriptor, &info) == 0)
		mFileSize = info.st_size;
	posix_fadvise(descriptor, 0, 0, POSIX_FADV_SEQUENTIAL);
	if (!isCompressed(descriptor))
		return;

	// Only formats that libarchive reads by itself. Others would start external programs.
	mArchive = archive_read_new();
	archive_read_support_filter_gzip(mArchive);
	archive_read_support_filter_xz(mArchive);
	archive_read_support_filter_zstd(mArchive);
	archive_read_support_filter_bzip2(mArchive);
	archive_read_support_format_raw(mArchive);
	archive_read_support_format_zip(mArchive);
	lseek(descriptor, 0, SEEK_SET);
	archive_entry *entry = nullptr;
	auto status = archive_read_open_fd(mArchive, descriptor, InputBlock);
	while (status == ARCHIVE_OK || status == ARCHIVE_WARN) {
		status = archive_read_next_header(mArchive, &entry);
		if (status == ARCHIVE_EOF || (status >= ARCHIVE_WARN && archive_format(mArchive) == ARCHIVE_FORMAT_RAW)
				|| (status >= ARCHIVE_WARN && archive_entry_filetype(entry) == AE_IFREG))
			break;
	}
	if (status == ARCHIVE_EOF)
		mError = QStringLiteral("The archive is empty");
	else if (status < ARCHIVE_WARN)
		mError = QString::fromUtf8(archive_error_string(mArchive));
}

ImageStream::~ImageStream()
{
	if (mArchive)
		archive_read_free(mArchive);
}

qint64 ImageStream::read(char *data, qint64 size)
{
	qint64 total = 0;
	while (total < size) {
		const auto count = mArchive ? archive_read_data(mArchive, data + total, size_t(size - total)) :
			pread(mDescriptor, data + total, size_t(size - total), mPosition);
		if (count < 0) {
			if (!mArchive && errno == EINTR)
				continue;
			mError = mArchive ? QString::fromUtf8(archive_error_string(mArchive)) : QString::fromLocal8Bit(strerror(errno));
			return -1;
		}
		if (count == 0)
			break;
		total += count;
		if (!mArchive)
			mPosition += count;
	}
	// Nobody needs it again, and it would push the programs of the user out of memory.
	if (position() - mDropped >= DropSize) {
		// From the start, because the cache keeps large pieces that reach beyond the end of a part.
		posix_fadvise(mDescriptor, 0, position(), POSIX_FADV_DONTNEED);
		mDropped = position();
	}
	return total;
}

qint64 ImageStream::position() const
{
	return mArchive ? archive_filter_bytes(mArchive, -1) : mPosition;
}

} // namespace lifus
