// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "helper/Files.h"
#include "helper/Target.h"

namespace lifus {

QByteArray bootResource(const QString &name);

// Installs the boot loader for PCs with BIOS in front of the first partition of an MBR drive.
void installBiosLoader(Target &target);
// Writes the partition that lets UEFI start from NTFS.
void writeUefiNtfs(Target &target, quint64 offset);

// Changes the files of a Linux system, so that it starts from its new place.
void prepareLinux(const Job &job, const QString &root, WorkFolder &folder, FileCopier &files, Reporter &reporter);
// Prepares the partition that keeps the changes of a live system.
void createPersistence(const Job &job, const QString &partition, WorkFolder &folder, Reporter &reporter);

void writeFreeDos(const Job &job, const QString &root, FileCopier &files);

} // namespace lifus
