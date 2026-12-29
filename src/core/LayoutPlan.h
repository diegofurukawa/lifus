// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

namespace lifus {

enum class PartitionRole { Main, Boot, Persistence, Unused };

struct PlannedPartition
{
	PartitionRole role;
	QString fileSystem;
	quint64 size = 0;
};

// The partitions a drive will have after it was prepared, in disk order.
QVector<PlannedPartition> planLayout(const DeviceInfo &device, const ImageInfo &image, const WriteOptions &options);

// The most space persistence can use, 0 if the image does not leave enough room.
quint64 maxPersistence(const DeviceInfo &device, const ImageInfo &image);

} // namespace lifus
