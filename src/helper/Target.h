// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "helper/System.h"

namespace lifus {

struct PartitionSpec
{
	enum class Type { Data, FatData, Efi, Reserved, Linux, UefiNtfs, Compatibility };

	Type type;
	quint64 start;
	quint64 size;
	QString name;
	bool active = false;
};

// The drive to write to. It checks by itself that the drive may be used and keeps others away from it.
class Target
{
public:
	// The devices hold files that this job needs, so they cannot be the target.
	Target(const Job &job, Reporter &reporter, const QVector<dev_t> &holding);
	~Target();

	const QString &path() const { return mPath; }
	quint64 size() const { return mSize; }
	quint32 sectorSize() const { return mSectorSize; }

	// For writing all of the drive past the cache. Nobody else can use it at the same time.
	Descriptor openExclusive(int flags) const;
	// Removes old partition tables from the start and the end.
	void wipe();
	void createPartitions(PartitionScheme scheme, const QVector<PartitionSpec> &partitions);
	QString partition(int number) const;
	void write(quint64 offset, const QByteArray &data);
	QByteArray read(quint64 offset, qint64 size);
	// Forgets cached data, so that the next read comes from the drive.
	void dropCache(const QString &partition = {});
	void sync();

private:
	void check(const Job &job, const QVector<dev_t> &holding);
	void unmount(const QStringList &nodes);

	Reporter &mReporter;
	QString mPath;
	quint64 mSize = 0;
	quint32 mSectorSize = 512;
	Descriptor mDevice;
};

} // namespace lifus
