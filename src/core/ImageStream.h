// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

struct archive;

namespace lifus {

// Reads an image from start to end and unpacks .gz, .xz, .zst, .bz2 and .zip on the way.
class ImageStream
{
public:
	// The descriptor stays open and belongs to the caller.
	explicit ImageStream(int descriptor);
	~ImageStream();
	ImageStream(const ImageStream &) = delete;
	ImageStream &operator=(const ImageStream &) = delete;

	bool isOpen() const { return mError.isEmpty(); }
	bool isCompressed() const { return mArchive != nullptr; }
	QString error() const { return mError; }

	// Fills the buffer unless the image ends. Returns -1 on errors.
	qint64 read(char *data, qint64 size);
	// How much of the file was read, to tell the progress.
	qint64 position() const;
	qint64 fileSize() const { return mFileSize; }

	static bool isCompressed(int descriptor);

private:
	int mDescriptor;
	qint64 mFileSize = 0;
	qint64 mPosition = 0;
	// What was read before this is out of the cache.
	qint64 mDropped = 0;
	archive *mArchive = nullptr;
	QString mError;
};

} // namespace lifus
