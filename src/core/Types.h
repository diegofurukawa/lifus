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
	bool bootsBios = true;
	bool bootsUefi = true;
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
	WindowsOptions windows;
};

} // namespace lifus
