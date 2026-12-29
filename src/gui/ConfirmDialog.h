// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

#include <QDialog>

namespace lifus {

// The last question before drives are erased. A hard drive has to be confirmed by typing its name.
// A drive that later erases a PC by itself needs three more confirmations.
class ConfirmDialog : public QDialog
{
	Q_OBJECT
public:
	ConfirmDialog(const QVector<DeviceInfo> &devices, const QString &action, bool silentInstall, QWidget *parent = nullptr);

	// The text to type for a hard drive: the name of its largest partition or else the model.
	static QString requiredText(const DeviceInfo &device);
};

} // namespace lifus
