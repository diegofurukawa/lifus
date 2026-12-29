// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Target.h"

#include "core/Devices.h"
#include "core/Format.h"

#include <QFile>
#include <QFileInfo>
#include <QThread>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

// From linux/fs.h, which cannot be used together with sys/mount.h.
#ifndef BLKGETDISKSEQ
#define BLKGETDISKSEQ _IOR(0x12, 128, quint64)
#endif

namespace lifus {

namespace {

const quint64 WipeSize = 8 * MiB;

// Undoes the octal escapes of /proc/self/mountinfo.
QByteArray unescape(const QByteArray &text)
{
	QByteArray result;
	for (auto i = 0; i < text.size(); ++i) {
		if (text[i] == '\\' && i + 3 < text.size()) {
			result.append(char(text.mid(i + 1, 3).toInt(nullptr, 8)));
			i += 3;
		} else {
			result.append(text[i]);
		}
	}
	return result;
}

QString partitionType(PartitionSpec::Type type, PartitionScheme scheme)
{
	const auto gpt = scheme == PartitionScheme::Gpt;
	switch (type) {
	case PartitionSpec::Type::Data: return gpt ? QStringLiteral("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7") : QStringLiteral("7");
	case PartitionSpec::Type::FatData: return gpt ? QStringLiteral("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7") : QStringLiteral("c");
	// Windows gives the small boot partition a drive letter unless it has this type.
	case PartitionSpec::Type::UefiNtfs: return gpt ? QStringLiteral("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7") : QStringLiteral("ef");
	case PartitionSpec::Type::Efi: return gpt ? QStringLiteral("C12A7328-F81F-11D2-BA4B-00A0C93EC93B") : QStringLiteral("ef");
	case PartitionSpec::Type::Reserved: return gpt ? QStringLiteral("E3C9E316-0B5C-4DB8-817D-F92DF00215AE") : QStringLiteral("7");
	// Only used with MBR, for old BIOSes. No system knows this type, so nobody tries to open it.
	case PartitionSpec::Type::Compatibility: return QStringLiteral("ea");
	case PartitionSpec::Type::Linux: return gpt ? QStringLiteral("0FC63DAF-8483-4772-8E79-3D69D8477DE4") : QStringLiteral("83");
	}
	return {};
}

} // namespace

Target::Target(const Job &job, Reporter &reporter, const QVector<dev_t> &holding) :
	mReporter(reporter),
	mPath(job.device.path)
{
	check(job, holding);
}

Target::~Target()
{
	if (mDevice.isValid())
		fsync(mDevice.get());
}

void Target::check(const Job &job, const QVector<dev_t> &holding)
{
	const auto name = QFileInfo(mPath).fileName();
	if (mPath != QStringLiteral("/dev/") + name)
		throw makeError("changed", QStringLiteral("Not the path of a disk: ") + mPath);

	// Opened first, so the name cannot move on to another drive during the checks.
	mDevice.reset(open(mPath.toLatin1().constData(), O_RDWR | O_CLOEXEC));
	if (!mDevice.isValid()) {
		if (errno == ENOENT)
			throw makeError("unplugged", mPath);
		throw driveError(QStringLiteral("Open ") + mPath);
	}
	struct stat info;
	quint64 sequence = 0;
	int sector = 0;
	if (fstat(mDevice.get(), &info) != 0 || !S_ISBLK(info.st_mode) || ioctl(mDevice.get(), BLKGETSIZE64, &mSize) != 0
			|| ioctl(mDevice.get(), BLKSSZGET, &sector) != 0)
		throw driveError(QStringLiteral("Read the properties of ") + mPath);
	mSectorSize = quint32(sector);
	if (ioctl(mDevice.get(), BLKGETDISKSEQ, &sequence) != 0)
		sequence = 0;

	const Disk *disk = nullptr;
	const auto disks = Devices::read();
	for (const auto &candidate : disks) {
		if (candidate.info.path == mPath)
			disk = &candidate;
	}
	if (!disk)
		throw makeError("unplugged", mPath);
	// The serial number is unknown for a moment after the drive was plugged in.
	const auto differs = [](const QString &now, const QString &before) { return !now.isEmpty() && !before.isEmpty() && now != before; };
	if (mSize != job.device.size || differs(disk->info.name, job.device.name) || differs(disk->info.serial, job.device.serial)
			|| (job.device.sequence != 0 && sequence != job.device.sequence))
		throw makeError("changed", QStringLiteral("%1 is now %2 with %3 bytes").arg(mPath, disk->info.name).arg(mSize));
	const auto allowed = disk->protection == Protection::None || (disk->protection == Protection::HardDrive && job.allowHardDrive);
	if (!allowed)
		throw makeError("protected", mPath + QStringLiteral(": ") + Devices::describe(disk->protection));
	for (const auto device : holding) {
		if (Devices::disksOf(quint64(device)).contains(name))
			throw makeError("protected", mPath + QStringLiteral(": ") + Devices::describe(Protection::HoldsImage));
	}
	mReporter.log(QStringLiteral("Drive: %1, %2, %3 bytes, sectors of %4 bytes").arg(mPath, disk->info.name).arg(mSize).arg(mSectorSize));

	unmount(QStringList(disk->nodes) << mPath);
	// While this lock is held, udev ignores the drive and the desktop does not mount it.
	for (auto attempt = 0; flock(mDevice.get(), LOCK_EX | LOCK_NB) != 0; ++attempt) {
		mReporter.checkCancelled();
		if (attempt == 100)
			throw makeError("busy", QStringLiteral("Another program locks ") + mPath);
		QThread::msleep(100);
	}
	openExclusive(O_RDONLY);

	// Mounts made from here on are only visible to this program.
	if (unshare(CLONE_NEWNS) != 0 || ::mount("none", "/", nullptr, MS_REC | MS_SLAVE, nullptr) != 0)
		throw makeError("internal", QStringLiteral("Cannot create a mount namespace: ") + QString::fromLocal8Bit(strerror(errno)));
}

void Target::unmount(const QStringList &nodes)
{
	QStringList numbers;
	for (const auto &node : nodes) {
		struct stat info;
		if (stat(node.toLocal8Bit().constData(), &info) == 0)
			numbers.append(QStringLiteral("%1:%2").arg(major(info.st_rdev)).arg(minor(info.st_rdev)));
	}
	QFile mounts(QStringLiteral("/proc/self/mountinfo"));
	if (!mounts.open(QIODevice::ReadOnly))
		throw makeError("internal", QStringLiteral("Cannot read the list of mounts"));
	const auto lines = mounts.readAll().split('\n');
	// Backwards, because later mounts may be inside of earlier ones.
	for (auto line = lines.crbegin(); line != lines.crend(); ++line) {
		const auto fields = line->split(' ');
		const auto source = QString::fromLocal8Bit(fields.value(fields.indexOf("-") + 2));
		if (fields.size() < 10 || (!numbers.contains(QString::fromLatin1(fields[2])) && !nodes.contains(source)))
			continue;
		const auto folder = unescape(fields[4]);
		mReporter.log(QStringLiteral("Unmount: ") + QString::fromLocal8Bit(folder));
		for (auto attempt = 0; umount2(folder.constData(), UMOUNT_NOFOLLOW) != 0; ++attempt) {
			mReporter.checkCancelled();
			if (errno != EBUSY || attempt == 30)
				throw makeError("busy", QStringLiteral("%1: %2").arg(QString::fromLocal8Bit(folder), QString::fromLocal8Bit(strerror(errno))));
			QThread::msleep(100);
		}
	}
}

Descriptor Target::openExclusive(int flags) const
{
	for (auto attempt = 0;; ++attempt) {
		Descriptor result(open(mPath.toLatin1().constData(), flags | O_EXCL | O_CLOEXEC));
		if (result.isValid())
			return result;
		if (errno != EBUSY || attempt == 30)
			throw driveError(QStringLiteral("Open ") + mPath);
		QThread::msleep(100);
	}
}

void Target::write(quint64 offset, const QByteArray &data)
{
	const auto operation = QStringLiteral("Write at %1").arg(offset);
	// The cache accepts everything, and only the first sync tells about an error. So both are repeated together.
	const auto result = withRetries(mReporter, operation, [&]() -> ssize_t {
		for (qint64 done = 0; done < data.size();) {
			const auto count = pwrite(mDevice.get(), data.constData() + done, size_t(data.size() - done), off_t(offset) + done);
			if (count == 0)
				errno = ENOSPC;
			if (count <= 0)
				return -1;
			done += count;
		}
		return fdatasync(mDevice.get());
	});
	if (result < 0)
		throw driveError(operation);
}

QByteArray Target::read(quint64 offset, qint64 size)
{
	QByteArray result(size, '\0');
	const auto operation = QStringLiteral("Read at %1").arg(offset);
	if (withRetries(mReporter, operation, [&] { return pread(mDevice.get(), result.data(), size_t(size), off_t(offset)); }) != size)
		throw driveError(operation);
	return result;
}

void Target::sync()
{
	if (fsync(mDevice.get()) != 0)
		throw driveError(QStringLiteral("Write the last data"));
}

void Target::dropCache(const QString &partition)
{
	sync();
	ioctl(mDevice.get(), BLKFLSBUF, 0);
	if (!partition.isEmpty()) {
		const Descriptor device(open(partition.toLatin1().constData(), O_RDONLY | O_CLOEXEC));
		if (device.isValid())
			ioctl(device.get(), BLKFLSBUF, 0);
	}
}

void Target::wipe()
{
	const auto size = qMin(WipeSize, mSize / 2);
	const QByteArray zeros(qsizetype(size), '\0');
	write(0, zeros);
	write(mSize - size, zeros);
	sync();
}

void Target::createPartitions(PartitionScheme scheme, const QVector<PartitionSpec> &partitions)
{
	const auto gpt = scheme == PartitionScheme::Gpt;
	if (!gpt && mSize / mSectorSize > 0xffffffffull)
		throw makeError("needs-gpt", QStringLiteral("%1 bytes").arg(mSize));
	auto script = gpt ? QStringLiteral("label: gpt\nunit: sectors\n") : QStringLiteral("label: dos\nunit: sectors\n");
	for (const auto &partition : partitions) {
		script += QStringLiteral("start=%1, size=%2, type=%3").arg(partition.start / mSectorSize).arg(partition.size / mSectorSize)
			.arg(partitionType(partition.type, scheme));
		if (gpt && !partition.name.isEmpty())
			script += QStringLiteral(", name=\"%1\"").arg(partition.name);
		// Hides the boot partition from the list of drives in Windows.
		if (gpt && (partition.type == PartitionSpec::Type::UefiNtfs || partition.type == PartitionSpec::Type::Reserved))
			script += QStringLiteral(", attrs=\"GUID:63\"");
		if (!gpt && partition.active)
			script += QStringLiteral(", bootable");
		script += QLatin1Char('\n');
	}
	Tool(mReporter).run(QStringLiteral("sfdisk"), {QStringLiteral("--no-reread"), QStringLiteral("--no-tell-kernel"),
		QStringLiteral("--wipe"), QStringLiteral("always"), mPath}, script.toUtf8());
	sync();
	for (auto attempt = 0; ioctl(mDevice.get(), BLKRRPART) != 0; ++attempt) {
		if (errno != EBUSY || attempt == 50)
			throw driveError(QStringLiteral("Read the new partition table"));
		QThread::msleep(100);
	}
	for (auto number = 1; number <= partitions.size(); ++number) {
		for (auto attempt = 0; !QFile::exists(partition(number)); ++attempt) {
			mReporter.checkCancelled();
			if (attempt == 100)
				throw makeError("drive", QStringLiteral("The partition %1 did not appear").arg(partition(number)));
			QThread::msleep(100);
		}
	}
}

QString Target::partition(int number) const
{
	const auto separator = mPath.back().isDigit() ? QStringLiteral("p") : QString();
	return mPath + separator + QString::number(number);
}

} // namespace lifus
