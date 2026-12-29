// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

#include <QByteArray>
#include <QHash>

namespace lifus {

// Why a disk must not be offered. The helper refuses the same disks again before it writes.
enum class Protection { None, NotUsb, HardDrive, System, InUse, ReadOnly, Empty, HoldsImage };

struct Disk
{
	DeviceInfo info;
	Protection protection = Protection::None;
	// Paths of the partitions and of everything on top of them.
	QStringList nodes;
};

// What the kernel knows about a disk but lsblk does not tell.
struct KernelFacts
{
	quint64 sequence = 0;
	bool isSdCard = false;
};

class Devices
{
public:
	static QStringList lsblkArguments();
	// Reads the output of lsblk. The facts are looked up by the name of the disk.
	static QVector<Disk> parse(const QByteArray &json, const QHash<QString, KernelFacts> &facts = {});
	// All disks of this PC. Files in use are the image and the running program.
	static QVector<Disk> read(const QStringList &filesInUse = {});
	// Reads the output of lsblk that was started elsewhere.
	static QVector<Disk> read(const QByteArray &json, const QStringList &filesInUse);
	static QVector<DeviceInfo> offered(const QVector<Disk> &disks, bool withHardDrives);
	static QString describe(Protection protection);

	// The disks, e.g. "sda", that hold the block device or mounted file system with this number.
	static QStringList disksOf(quint64 device);
	static QStringList disksOf(const QString &file);
};

} // namespace lifus
