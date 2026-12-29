// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/LayoutPlan.h"

#include <QWidget>

namespace lifus {

// Draws the drive as a bar divided into its future partitions with a legend below.
// While the drive is written the same bar fills up and shows the progress.
class PartitionMap : public QWidget
{
	Q_OBJECT
public:
	explicit PartitionMap(QWidget *parent = nullptr);

	void setPlan(const QVector<PlannedPartition> &plan, SourceKind kind);
	// From 0 to 1, or a negative value to show the plan without progress.
	void setProgress(qreal progress);
	void setFailed(bool failed);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	struct Entry
	{
		PartitionRole role;
		QString name;
		QString details;
		quint64 size;
	};

	int entryWidth(const Entry &entry) const;
	int legendRows(int width) const;
	void updateAccessibleText();

	QVector<Entry> mEntries;
	qreal mProgress = -1;
	bool mFailed = false;
};

} // namespace lifus
