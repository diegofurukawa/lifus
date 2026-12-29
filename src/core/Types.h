// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace lifus {

struct PartitionInfo
{
	QString label;
	QString fileSystem;
	quint64 size = 0;
};

struct DeviceInfo
{
	QString path;
	QString name;
	quint64 size = 0;
	bool removable = true;
	QVector<PartitionInfo> partitions;
	QString serial;
	// Counts up for every drive the kernel sees, so a replugged drive has another number.
	quint64 sequence = 0;
};

// What the drive is prepared with. Format and FreeDos do not need an image.
enum class SourceKind { None, Windows, Linux, Raw, Format, FreeDos };

struct WindowsEdition
{
	int index = 0;
	QString name;
	// The space it needs after it was unpacked.
	quint64 size = 0;
};

enum class PersistenceKind { None, Casper, DebianLive };

struct ImageInfo
{
	SourceKind kind = SourceKind::None;
	QString fileName;
	QString system;
	quint64 size = 0;
	// The free space inside of a disk image that does not have to be written.
	quint64 unusedSize = 0;
	bool canBootAsIso = true;
	bool canBootAsRaw = false;
	// Both work, but an exact copy is the safer choice.
	bool prefersRaw = false;
	bool canPersist = false;
	bool canRunFromDrive = false;
	QString path;
	QString volumeLabel;
	bool compressed = false;
	// FAT32 cannot hold files of 4 GiB and more.
	bool needsNtfs = false;
	// Some systems cannot start from NTFS.
	bool canUseNtfs = true;
	bool bootsBios = true;
	bool bootsUefi = true;
	// The same for an exact copy, which depends on how the image was made. Both are false if that is unknown.
	bool rawBootsBios = false;
	bool rawBootsUefi = false;
	PersistenceKind persistence = PersistenceKind::None;
	int windowsBuild = 0;
	QString windowsArchitecture;
	QString windowsLanguage;
	QVector<WindowsEdition> windowsEditions;
	// Of the image with the editions, relative to the root of the ISO.
	QString windowsInstallFile;
};

enum class WriteMode { Extract, Raw, WindowsToGo };
enum class PartitionScheme { Gpt, Mbr };
enum class FileSystem { Fat32, Ntfs, ExFat, Ext4 };

struct WindowsOptions
{
	bool bypassRequirements = false;
	bool noOnlineAccount = false;
	bool noDataCollection = false;
	// Empty if no local account is created.
	QString accountName;
	bool useRegion = false;
	bool noBitLocker = false;
	bool removeExtras = false;
	// The setup erases the first disk of the PC and installs Windows without any question.
	bool silentInstall = false;
	int editionIndex = 0;
};

struct WriteOptions
{
	WriteMode mode = WriteMode::Extract;
	PartitionScheme scheme = PartitionScheme::Gpt;
	FileSystem fileSystem = FileSystem::Fat32;
	QString label;
	quint64 persistence = 0;
	// 0 leaves the choice to the tool that formats.
	quint32 clusterSize = 0;
	int badBlockPasses = 0;
	bool verify = true;
	// Leaves out the free space of ext4 partitions when a disk image is copied.
	bool skipUnused = true;
	// Leaves out the UEFI part of a Windows drive, because some old PCs only start from a drive with a single partition.
	bool biosOnly = false;
	// The layout that old BIOSes recognize as a hard disk: an early start and an extra hidden partition.
	bool oldBiosFixes = false;
	// The drive checks its files by itself each time it starts on a PC with UEFI.
	bool validateUefi = false;
	WindowsOptions windows;
};

} // namespace lifus
