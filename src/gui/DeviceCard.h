// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LayoutPlan.h"
#include "gui/Widgets.h"

class QComboBox;

namespace lifus {

class PartitionMap;

class DeviceCard : public Card
{
	Q_OBJECT
public:
	explicit DeviceCard(QWidget *parent = nullptr);
	void setDevices(const QVector<DeviceInfo> &devices);
	DeviceInfo device() const;
	bool hasDevices() const { return !mDevices.isEmpty(); }
	void setPlan(const QVector<PlannedPartition> &plan, SourceKind kind);
	// An empty text hides the problem.
	void setProblem(const QString &problem);

	// Describes what is on the drive now, e.g. "PHOTOS (exFAT, 32 GB)".
	static QString contents(const DeviceInfo &device);

signals:
	void deviceChanged();
	void hardDrivesToggled(bool visible);

private:
	void refresh();

	QVector<DeviceInfo> mDevices;
	QComboBox *mCombo;
	QWidget *mEmpty;
	QLabel *mContents;
	QWidget *mProblem;
	QLabel *mProblemText;
	QLabel *mPlanTitle;
	PartitionMap *mMap;
};

} // namespace lifus
