// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

namespace lifus {

struct Region
{
	// For example "pt-BR".
	QString locale;
	// The name Windows uses, for example "E. South America Standard Time".
	QString timeZone;
	static Region ofThisPc();
};

// Whether everything is chosen that the setup would ask for. Otherwise it stops halfway, after it erased the disk.
bool canInstallSilently(const WindowsOptions &options, const ImageInfo &image);

// A script that the silent setup runs before it erases the disk. It only goes on if the PC has a single disk besides the drive.
QString createDiskCheck();

// Creates the answer file for the Windows setup. Empty if no option needs it.
QString createUnattend(const WindowsOptions &options, const ImageInfo &image, const Region &region);

// Tells why a name cannot be used for an account, or nothing if it can.
QString accountNameProblem(const QString &name);

} // namespace lifus
