// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/Reporter.h"

#include <QByteArray>
#include <QPair>
#include <QStringList>

#include <cstdlib>
#include <functional>
#include <memory>
#include <sys/types.h>

namespace lifus {

// Closes a file descriptor when it goes out of scope.
class Descriptor
{
public:
	Descriptor(int value = -1) : mValue(value) {}
	Descriptor(Descriptor &&other) noexcept : mValue(other.release()) {}
	Descriptor &operator=(Descriptor &&other) noexcept { reset(other.release()); return *this; }
	~Descriptor() { reset(); }
	void reset(int value = -1);
	int release() { const auto value = mValue; mValue = -1; return value; }
	int get() const { return mValue; }
	bool isValid() const { return mValue >= 0; }

private:
	int mValue;
};

// Memory at an address that direct reads and writes accept.
struct FreeDeleter { void operator()(char *data) const { free(data); } };
using AlignedBuffer = std::unique_ptr<char, FreeDeleter>;
AlignedBuffer makeBuffer(size_t size);

// Takes data that is not needed again out of the cache, so that it does not push the programs of the user out of memory.
// Data that is not on the disk yet stays. A size of 0 means up to the end.
void dropCache(int file, qint64 offset = 0, qint64 size = 0);

// Writes a part of a file to the disk and takes everything up to its end out of the cache. The kernel slows a program down a lot
// once too much data is waiting. A size of 0 means up to the end. Returns false if writing failed.
bool writeOut(int file, qint64 offset, qint64 size);

// Repeats a read or write that failed with an error which often goes away by itself, like the SDK of Etcher does.
// Bad contacts and overheated drives cause them. Leaves errno alone, so the caller can report the last error.
ssize_t withRetries(Reporter &reporter, const QString &operation, const std::function<ssize_t()> &transfer);

// Opens a file with the permissions of the user who started the program, never with those of root.
class UserFiles
{
public:
	static int open(const QString &path, int flags, mode_t mode = 0);
	// Also tells the device that holds the file.
	static int open(const QString &path, int flags, mode_t mode, dev_t &device);
	static void remove(const QString &path);
	// The user and group that own what the job creates.
	static QPair<uid_t, gid_t> owner();
};

// Runs an external program without a shell and stops it when the job is cancelled.
class Tool
{
public:
	explicit Tool(Reporter &reporter) : mReporter(reporter) {}
	// Throws if the program is missing or fails. Returns what it printed.
	QByteArray run(const QString &name, const QStringList &arguments, const QByteArray &input = {});

private:
	Reporter &mReporter;
};

// A folder in /run for the mounts of this job.
class WorkFolder
{
public:
	WorkFolder();
	~WorkFolder();
	QString create(const QString &name);

private:
	QByteArray mPath;
	QList<QByteArray> mFolders;
};

class Mount
{
public:
	Mount() = default;
	Mount(const QString &source, const QString &folder, const QByteArray &type, unsigned long flags, const QByteArray &options);
	Mount(Mount &&other) noexcept;
	Mount &operator=(Mount &&other) noexcept;
	~Mount();
	QString path() const { return QString::fromLocal8Bit(mPath); }
	// Throws if data could not be written.
	void unmount();

	static Mount ntfs(Reporter &reporter, const QString &source, const QString &folder, bool readOnly);

private:
	QByteArray mPath;
};

// Shows a file as a block device.
class LoopDevice
{
public:
	// Read only.
	explicit LoopDevice(int file);
	// Can be written to and has sectors of this size.
	LoopDevice(int file, quint32 sectorSize);
	QString path() const { return mPath; }
	// Whether the data goes past the cache of the file.
	bool isDirect() const { return mIsDirect; }

private:
	void attach(int file, quint32 flags, quint32 sectorSize);

	Descriptor mDevice;
	bool mIsDirect = false;
	QString mPath;
};

} // namespace lifus
