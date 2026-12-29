// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/LayoutPlan.h"

#include "core/Format.h"

namespace lifus {

namespace {

const quint64 UefiNtfsSize = 1 * MiB;
const quint64 EfiSystemSize = 260 * MiB;
// Files take more room on FAT32 than in the image, and the boot files need some space as well.
const quint64 ExtractReserve = 512 * MiB;
const quint64 MinPersistence = 512 * MiB;

} // namespace

QVector<PlannedPartition> planLayout(const DeviceInfo &device, const ImageInfo &image, const WriteOptions &options)
{
	const auto fileSystem = fileSystemName(options.fileSystem);
	const auto remaining = [&](quint64 used) { return device.size > used ? device.size - used : 0; };

	if (device.size == 0 || image.kind == SourceKind::None)
		return {};
	if (image.kind == SourceKind::Format || image.kind == SourceKind::FreeDos)
		return {{PartitionRole::Main, fileSystem, device.size}};
	if (options.mode == WriteMode::Raw || image.kind == SourceKind::Raw)
		return {{PartitionRole::Main, {}, qMin(image.size, device.size)}, {PartitionRole::Unused, {}, remaining(image.size)}};
	if (options.mode == WriteMode::WindowsToGo)
		return {{PartitionRole::Boot, QStringLiteral("FAT32"), EfiSystemSize},
			{PartitionRole::Main, QStringLiteral("NTFS"), remaining(EfiSystemSize)}};
	if (options.fileSystem == FileSystem::Ntfs && !options.biosOnly)
		return {{PartitionRole::Main, fileSystem, remaining(UefiNtfsSize)},
			{PartitionRole::Boot, QStringLiteral("FAT"), UefiNtfsSize}};
	if (options.persistence > 0)
		return {{PartitionRole::Main, fileSystem, remaining(options.persistence)},
			{PartitionRole::Persistence, QStringLiteral("ext4"), options.persistence}};
	return {{PartitionRole::Main, fileSystem, device.size}};
}

quint64 maxPersistence(const DeviceInfo &device, const ImageInfo &image)
{
	const auto needed = image.size + ExtractReserve;
	if (!image.canPersist || device.size < needed + MinPersistence)
		return 0;
	return device.size - needed;
}

} // namespace lifus
