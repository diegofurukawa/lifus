// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

#include <QByteArray>

namespace lifus {

// What the window asks the helper to do. It travels as one line of JSON.
struct Job
{
	enum class Action { Write, Save };

	Action action = Action::Write;
	DeviceInfo device;
	// All drives, if the same job is meant for more than one. The first one is the device above.
	QVector<DeviceInfo> devices;
	// How many jobs run at the same time and share the disk of this PC.
	int simultaneous = 1;
	bool allowHardDrive = false;
	ImageInfo image;
	WriteOptions options;
	// The answer file for the Windows setup, empty if nothing is customized.
	QString unattend;
	// The script that protects PCs with several disks from a silent installation.
	QString diskCheck;
	// The layout for FreeDOS, e.g. "br".
	QString dosKeyboard;
	QString saveTo;

	QByteArray toJson() const;
	static Job fromJson(const QByteArray &json);
};

} // namespace lifus
