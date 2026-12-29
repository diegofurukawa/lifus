// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/UsedBlocks.h"
#include "helper/Target.h"

namespace lifus {

// Copies an image to the drive byte by byte, unpacking it if needed. Checks the result if asked to.
// The free space of its partitions can be left out, which keeps old data of the drive there.
void writeRaw(Target &target, int image, bool skipUnused, bool verify, Reporter &reporter);

// Copies these parts of a file to the same places behind an offset on the drive, in the order of their position.
void writeExtents(Target &target, quint64 offset, int file, const QVector<Extent> &extents, bool verify, Reporter &reporter);

// Writes patterns to the whole drive and reads them back. Throws if any of it was lost, which also
// happens on drives that claim more space than they have.
void searchBadBlocks(Target &target, int passes, Reporter &reporter);

// Copies the drive to a file, compressed if the name ends in ".zst".
void saveDrive(Target &target, int output, bool compress, Reporter &reporter);

} // namespace lifus
