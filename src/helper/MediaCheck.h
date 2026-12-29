// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/Files.h"

namespace lifus {

// Puts a program in front of the UEFI loader that compares all files with their MD5 before anything else starts.
// Has to be the last change to the files. The copier must have collected the MD5 sums.
void addMediaCheck(const QString &root, FileCopier &files, Reporter &reporter);

} // namespace lifus
