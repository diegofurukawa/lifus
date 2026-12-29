// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Devices.h"

#include "core/Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace lifus {

namespace {

QString text(const QJsonObject &object, const char *key)
{
	return object.value(QLatin1String(key)).toString().simplified();
}

bool flag(const QJsonObject &object, const char *key)
{
	const auto value = object.value(QLatin1String(key));
	return value.isString() ? value.toString() == QLatin1String("1") : value.toBool();
}

quint64 number(const QJsonObject &object, const char *key)
{
	return object.value(QLatin1String(key)).toVariant().toULongLong();
}

QStringList mountPoints(const QJsonObject &object)
{
	QStringList result;
	const auto points = object.value(QLatin1String("mountpoints")).toArray();
	for (const auto &point : points) {
		if (!point.toString().isEmpty())
			result.append(point.toString());
	}
	return result;
}

// Anything mounted elsewhere, such as / or /home, belongs to the system.
bool isUserMount(const QString &path)
{
	for (const auto &root : {QStringLiteral("/media/"), QStringLiteral("/run/media/"), QStringLiteral("/mnt/")}) {
		if (path.startsWith(root))
			return true;
	}
	return path == QLatin1String("/mnt");
}

QString readSysfs(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

QString displayName(const QJsonObject &object)
{
	const auto vendor = text(object, "vendor");
	const auto model = text(object, "model").replace(QLatin1Char('_'), QLatin1Char(' '));
	// Adapters report a vendor such as "ATA" or "USB" that says nothing about the drive.
	const auto generic = QStringList {QStringLiteral("ATA"), QStringLiteral("USB"), QStringLiteral("Generic")}.contains(vendor);
	const auto name = generic || model.startsWith(vendor, Qt::CaseInsensitive) ? model : (vendor + QLatin1Char(' ') + model).trimmed();
	return name.isEmpty() ? (vendor.isEmpty() ? text(object, "name") : vendor) : name;
}

struct Walk
{
	Disk &disk;
	bool system = false;
	bool inUse = false;

	void visit(const QJsonObject &node, bool isDisk)
	{
		const auto points = mountPoints(node);
		for (const auto &point : points) {
			if (point == QLatin1String("[SWAP]"))
				inUse = true;
			else if (!isUserMount(point))
				system = true;
		}
		const auto type = text(node, "type");
		const auto isPartition = type == QLatin1String("part");
		if (!isDisk)
			disk.nodes.append(text(node, "path"));
		if (!isDisk && !isPartition)
			inUse = true;
		// The kernel writes these names differently than the rest of the world.
		static const QHash<QString, QString> names = {{QStringLiteral("vfat"), QStringLiteral("FAT32")},
			{QStringLiteral("ntfs"), QStringLiteral("NTFS")}, {QStringLiteral("exfat"), QStringLiteral("exFAT")}};
		const auto kernelName = text(node, "fstype");
		const auto fileSystem = names.value(kernelName, kernelName);
		if (isPartition || (isDisk && !fileSystem.isEmpty() && node.value(QLatin1String("children")).toArray().isEmpty()))
			disk.info.partitions.append({text(node, "label"), fileSystem, number(node, "size")});
		const auto children = node.value(QLatin1String("children")).toArray();
		for (const auto &child : children)
			visit(child.toObject(), false);
	}
};

} // namespace

QStringList Devices::lsblkArguments()
{
	return {QStringLiteral("-J"), QStringLiteral("-b"), QStringLiteral("-o"),
		QStringLiteral("NAME,PATH,TYPE,SIZE,RM,RO,TRAN,VENDOR,MODEL,SERIAL,LABEL,FSTYPE,MOUNTPOINTS")};
}

QVector<Disk> Devices::parse(const QByteArray &json, const QHash<QString, KernelFacts> &facts)
{
	QVector<Disk> result;
	const auto nodes = QJsonDocument::fromJson(json).object().value(QLatin1String("blockdevices")).toArray();
	for (const auto &value : nodes) {
		const auto node = value.toObject();
		if (text(node, "type") != QLatin1String("disk"))
			continue;
		const auto fact = facts.value(text(node, "name"));
		Disk disk;
		disk.info.path = text(node, "path");
		disk.info.name = displayName(node);
		disk.info.size = number(node, "size");
		disk.info.serial = text(node, "serial");
		disk.info.sequence = fact.sequence;
		disk.info.removable = flag(node, "rm") || fact.isSdCard;
		Walk walk {disk};
		walk.visit(node, true);

		if (walk.system)
			disk.protection = Protection::System;
		else if (text(node, "tran") != QLatin1String("usb") && !fact.isSdCard)
			disk.protection = Protection::NotUsb;
		else if (walk.inUse)
			disk.protection = Protection::InUse;
		else if (disk.info.size == 0)
			disk.protection = Protection::Empty;
		else if (flag(node, "ro"))
			disk.protection = Protection::ReadOnly;
		else if (!disk.info.removable)
			disk.protection = Protection::HardDrive;
		result.append(disk);
	}
	return result;
}

QVector<Disk> Devices::read(const QByteArray &json, const QStringList &filesInUse)
{
	QHash<QString, KernelFacts> facts;
	const auto names = QDir(QStringLiteral("/sys/block")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const auto &name : names) {
		const auto path = QStringLiteral("/sys/block/") + name;
		facts.insert(name, {readSysfs(path + QStringLiteral("/diskseq")).toULongLong(),
			readSysfs(path + QStringLiteral("/device/type")) == QLatin1String("SD")});
	}
	auto disks = parse(json, facts);

	QStringList holding;
	for (const auto &file : filesInUse)
		holding += disksOf(file);
	for (auto &disk : disks) {
		const auto name = QFileInfo(disk.info.path).fileName();
		if (holding.contains(name) && (disk.protection == Protection::None || disk.protection == Protection::HardDrive))
			disk.protection = Protection::HoldsImage;
	}
	return disks;
}

QVector<Disk> Devices::read(const QStringList &filesInUse)
{
	QProcess process;
	process.start(findTool(QStringLiteral("lsblk")), lsblkArguments());
	if (!process.waitForFinished(20000) || process.exitCode() != 0)
		return {};
	return read(process.readAllStandardOutput(), filesInUse);
}

QVector<DeviceInfo> Devices::offered(const QVector<Disk> &disks, bool withHardDrives)
{
	QVector<DeviceInfo> result;
	for (const auto &disk : disks) {
		if (disk.protection == Protection::None || (withHardDrives && disk.protection == Protection::HardDrive))
			result.append(disk.info);
	}
	return result;
}

QString Devices::describe(Protection protection)
{
	switch (protection) {
	case Protection::None: return QStringLiteral("available");
	case Protection::NotUsb: return QStringLiteral("not a USB drive");
	case Protection::HardDrive: return QStringLiteral("USB hard drive");
	case Protection::System: return QStringLiteral("used by the system");
	case Protection::InUse: return QStringLiteral("in use as swap, encrypted, LVM or RAID storage");
	case Protection::ReadOnly: return QStringLiteral("read only");
	case Protection::Empty: return QStringLiteral("no media");
	case Protection::HoldsImage: return QStringLiteral("holds the image or this program");
	}
	return {};
}

QStringList Devices::disksOf(quint64 device)
{
	auto id = QStringLiteral("%1:%2").arg(major(device)).arg(minor(device));
	if (major(device) == 0) {
		// Btrfs and drivers such as ntfs-3g have a number of their own. The list of mounts knows the device.
		QFile mounts(QStringLiteral("/proc/self/mountinfo"));
		if (!mounts.open(QIODevice::ReadOnly))
			return {};
		const auto lines = mounts.readAll().split('\n');
		for (const auto &line : lines) {
			const auto fields = line.split(' ');
			const auto separator = fields.indexOf("-");
			if (fields.value(2) != id.toUtf8() || separator < 0)
				continue;
			struct stat source;
			if (stat(fields.value(separator + 2).constData(), &source) == 0 && S_ISBLK(source.st_mode))
				return disksOf(source.st_rdev);
		}
		return {};
	}

	const QFileInfo node(QFileInfo(QStringLiteral("/sys/dev/block/") + id).canonicalFilePath());
	if (!node.exists())
		return {};
	QStringList result;
	const auto below = QDir(node.filePath() + QStringLiteral("/slaves")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const auto &name : below) {
		const auto numbers = readSysfs(QStringLiteral("/sys/class/block/%1/dev").arg(name)).split(QLatin1Char(':'));
		result += disksOf(makedev(numbers.value(0).toUInt(), numbers.value(1).toUInt()));
	}
	const auto backing = readSysfs(node.filePath() + QStringLiteral("/loop/backing_file"));
	if (!backing.isEmpty())
		result += disksOf(backing);
	if (result.isEmpty())
		result.append(QFileInfo::exists(node.filePath() + QStringLiteral("/partition")) ? node.dir().dirName() : node.fileName());
	return result;
}

QStringList Devices::disksOf(const QString &file)
{
	struct stat info;
	return stat(QFile::encodeName(file).constData(), &info) == 0 ? disksOf(info.st_dev) : QStringList();
}

} // namespace lifus
