// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/Target.h"

namespace lifus {

// Copies an image to the drive byte by byte, unpacking it if needed. Checks the result if asked to.
void writeRaw(Target &target, int image, bool verify, Reporter &reporter);

// Writes patterns to the whole drive and reads them back. Throws if any of it was lost, which also
// happens on drives that claim more space than they have.
void searchBadBlocks(Target &target, int passes, Reporter &reporter);

// Copies the drive to a file, compressed if the name ends in ".zst".
void saveDrive(Target &target, int output, bool compress, Reporter &reporter);

} // namespace lifus
