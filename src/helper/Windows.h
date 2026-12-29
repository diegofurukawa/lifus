// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "helper/Files.h"
#include "helper/Target.h"

namespace lifus {

// Adds the choices of the user to a drive with the Windows setup.
void customizeSetup(const Job &job, const QString &root, const QString &workFolder, FileCopier &files, Reporter &reporter);

// Unpacks an edition of Windows into an NTFS partition that is not mounted.
void applyWindows(const QString &wim, int edition, const QString &partition, Reporter &reporter);

// Lets Windows start from the drive. Both partitions are mounted.
void makeBootable(const Job &job, Target &target, const QString &windows, const QString &efi, Reporter &reporter);

} // namespace lifus
