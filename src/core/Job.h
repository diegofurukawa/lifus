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
	bool allowHardDrive = false;
	ImageInfo image;
	WriteOptions options;
	// The answer file for the Windows setup, empty if nothing is customized.
	QString unattend;
	// The layout for FreeDOS, e.g. "br".
	QString dosKeyboard;
	QString saveTo;

	QByteArray toJson() const;
	static Job fromJson(const QByteArray &json);
};

} // namespace lifus
