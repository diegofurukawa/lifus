// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LayoutPlan.h"

#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace lifus {

class IconLabel;
class PartitionMap;

struct ProgressInfo
{
	QStringList steps;
	int currentStep = 0;
	// Of the whole job, from 0 to 1.
	qreal progress = 0;
	QString detail;
	quint64 bytesPerSecond = 0;
	int secondsLeft = -1;
	// Of the current step, 0 if unknown.
	quint64 done = 0;
	quint64 total = 0;
};

class ProgressPage : public QWidget
{
	Q_OBJECT
public:
	explicit ProgressPage(QWidget *parent = nullptr);
	void start(const QString &title, const DeviceInfo &device, const QVector<PlannedPartition> &plan, SourceKind kind);
	void setProgress(const ProgressInfo &info);

private:
	struct Step
	{
		QWidget *row;
		IconLabel *icon;
		QLabel *name;
		QLabel *detail;
	};
	void createSteps(const QStringList &names);
	QString remainingTime(int seconds) const;

	QLabel *mTitle;
	QLabel *mDevice;
	PartitionMap *mMap;
	QLabel *mPercent;
	QLabel *mSpeed;
	QVBoxLayout *mStepsLayout;
	QVector<Step> mSteps;
	QStringList mStepNames;
};

} // namespace lifus
