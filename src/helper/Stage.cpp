// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Stage.h"

#include "core/Format.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/magic.h>
#include <sys/statfs.h>
#include <unistd.h>

namespace lifus {

namespace {

const auto Folder = "/var/tmp";
// Stays free on the disk of the PC.
const quint64 Spare = 2 * GB;
// Shorter gaps are written as zeros, because going on is faster than skipping them.
const quint64 LongestGap = 4 * MiB;

} // namespace

std::unique_ptr<Stage> Stage::create(Reporter &reporter, quint64 partitionSize, quint64 dataSize, quint32 sectorSize,
	int simultaneous)
{
	const auto refuse = [&reporter](const QString &why) {
		reporter.log(QStringLiteral("Writing straight to the drive, which is slower: ") + why);
		return nullptr;
	};
	struct statfs info;
	if (statfs(Folder, &info) != 0)
		return refuse(QString::fromLocal8Bit(strerror(errno)));
	if (info.f_type == TMPFS_MAGIC || info.f_type == RAMFS_MAGIC)
		return refuse(QStringLiteral("/var/tmp is in memory"));
	const auto room = quint64(info.f_bavail) * quint64(info.f_bsize);
	// The file system needs some space for itself.
	const auto needed = (dataSize + dataSize / 20) * quint64(qMax(simultaneous, 1)) + Spare;
	if (room < needed)
		return refuse(QStringLiteral("/var/tmp has %1 bytes, %2 are needed").arg(room).arg(needed));

	std::unique_ptr<Stage> stage(new Stage);
	stage->mSize = partitionSize;
	// The file has no name, so nothing is left behind however the program ends.
	stage->mFile.reset(open(Folder, O_TMPFILE | O_RDWR | O_CLOEXEC, 0600));
	if (!stage->mFile.isValid()) {
		QByteArray name = QByteArray(Folder) + "/lifus-XXXXXX";
		stage->mFile.reset(mkostemp(name.data(), O_CLOEXEC));
		if (stage->mFile.isValid())
			unlink(name.constData());
	}
	if (!stage->mFile.isValid() || ftruncate(stage->mFile.get(), off_t(partitionSize)) != 0)
		return refuse(QString::fromLocal8Bit(strerror(errno)));
	// Without this the empty parts would have to be written as well.
	if (lseek(stage->mFile.get(), 0, SEEK_DATA) >= 0 || errno != ENXIO)
		return refuse(QStringLiteral("/var/tmp does not tell the empty parts of a file"));
	try {
		stage->mDevice = std::make_unique<LoopDevice>(stage->mFile.get(), sectorSize);
	} catch (const JobError &error) {
		return refuse(error.detail);
	}
	reporter.log(QStringLiteral("Putting the files together in /var/tmp"));
	if (!stage->mDevice->isDirect())
		reporter.log(QStringLiteral("The temporary file goes through the cache"));
	return stage;
}

void Stage::write(Target &target, quint64 offset, bool verify, Reporter &reporter)
{
	{
		const Descriptor device(open(path().toLatin1().constData(), O_RDONLY | O_CLOEXEC));
		if (!device.isValid() || fsync(device.get()) != 0)
			throw makeError("internal", QStringLiteral("Write the temporary file: ") + QString::fromLocal8Bit(strerror(errno)));
	}
	mDevice.reset();

	QVector<Extent> extents;
	for (off_t position = 0;;) {
		const auto start = lseek(mFile.get(), position, SEEK_DATA);
		if (start < 0 && errno == ENXIO)
			break;
		const auto end = start < 0 ? -1 : lseek(mFile.get(), start, SEEK_HOLE);
		if (end < 0)
			throw makeError("internal", QStringLiteral("Read the temporary file: ") + QString::fromLocal8Bit(strerror(errno)));
		if (!extents.isEmpty() && quint64(start) - extents.last().end() <= LongestGap)
			extents.last().size = quint64(end) - extents.last().start;
		else
			extents.append({quint64(start), quint64(end - start)});
		position = end;
	}
	writeExtents(target, offset, mFile.get(), extents, verify, reporter);
}

} // namespace lifus
