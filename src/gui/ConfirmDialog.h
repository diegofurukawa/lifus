// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

#include <QDialog>

namespace lifus {

// The last question before a drive is erased. A hard drive has to be confirmed by typing its name.
class ConfirmDialog : public QDialog
{
	Q_OBJECT
public:
	ConfirmDialog(const DeviceInfo &device, const QString &action, QWidget *parent = nullptr);

	// The text to type for a hard drive: the name of its largest partition or else the model.
	static QString requiredText(const DeviceInfo &device);
};

} // namespace lifus
