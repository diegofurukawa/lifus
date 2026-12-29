// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QVector>

namespace lifus {

struct Extent
{
	quint64 start;
	quint64 size;
	quint64 end() const { return start + size; }
};

// Finds the parts of an unpacked disk image that hold something, by looking at the free space of its ext2, ext3 and ext4
// partitions. Everything that is not known for sure to be free counts as used.
// Returns nothing if there is no free space worth skipping.
QVector<Extent> usedExtents(int image);
// The space between these extents.
quint64 unusedSize(int image);

} // namespace lifus
