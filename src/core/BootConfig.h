// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

#include <QByteArray>

namespace lifus {

struct BootConfigChanges
{
	QString oldLabel;
	QString newLabel;
	PersistenceKind persistence = PersistenceKind::None;
};

// Changes the text of a boot menu, so that the system finds its files under the new name of the drive
// and uses the partition that keeps data.
QByteArray changeBootConfig(const QByteArray &text, const BootConfigChanges &changes);

// Turns a text into a name that the file system accepts. The boot files of Linux may refer to
// the name, and GRUB versions differ in how they read an escaped space, so a drive for Linux gets a name without spaces.
QString volumeLabel(const QString &text, FileSystem fileSystem, bool forLinux = false);

} // namespace lifus
