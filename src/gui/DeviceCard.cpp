// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/DeviceCard.h"

#include "core/Format.h"
#include "gui/PartitionMap.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QPushButton>

namespace lifus {

DeviceCard::DeviceCard(QWidget *parent) :
	Card(2, parent),
	mCombo(new QComboBox),
	mEmpty(new QWidget),
	mContents(makeLabel({}, "muted")),
	mProblem(new QWidget),
	mProblemText(makeLabel({}, "dangerLabel")),
	mPlanTitle(makeLabel({}, "muted")),
	mMap(new PartitionMap)
{
	setTitle(tr("USB drive"));

	auto hardDrives = makeButton(tr("Show USB hard drives"), "headerLink");
	hardDrives->setCheckable(true);
	hardDrives->setToolTip(tr("Hidden by default, so that a backup disk is not erased by mistake"));
	header()->addWidget(hardDrives);
	connect(hardDrives, &QPushButton::toggled, this, [this, hardDrives](bool visible) {
		hardDrives->setText(visible ? tr("Hide USB hard drives") : tr("Show USB hard drives"));
		emit hardDrivesToggled(visible);
	});

	auto emptyLayout = new QHBoxLayout(mEmpty);
	emptyLayout->setContentsMargins(0, 2, 0, 2);
	emptyLayout->setSpacing(12);
	auto emptyText = makeLabel(tr("Plug in a USB drive. It appears here on its own."), "muted");
	emptyText->setWordWrap(true);
	emptyLayout->addWidget(new IconLabel(QStringLiteral("usb"), IconLabel::Tone::Muted, 32));
	emptyLayout->addWidget(emptyText, 1);

	auto problemLayout = new QHBoxLayout(mProblem);
	problemLayout->setContentsMargins(0, 0, 0, 0);
	problemLayout->setSpacing(8);
	problemLayout->addWidget(new IconLabel(QStringLiteral("alert"), IconLabel::Tone::Danger, 20), 0, Qt::AlignTop);
	problemLayout->addWidget(mProblemText, 1);
	mProblemText->setWordWrap(true);
	mContents->setWordWrap(true);
	mCombo->setAccessibleName(tr("USB drive"));
	mCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	mCombo->setMinimumContentsLength(20);

	content()->addWidget(mEmpty);
	content()->addWidget(mCombo);
	content()->addWidget(mContents);
	content()->addWidget(mProblem);
	content()->addSpacing(4);
	content()->addWidget(mPlanTitle);
	content()->addWidget(mMap);

	connect(mCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
		refresh();
		emit deviceChanged();
	});
	setProblem({});
	setPlan({}, SourceKind::None);
	refresh();
}

QString DeviceCard::contents(const DeviceInfo &device)
{
	QStringList parts;
	for (const auto &partition : device.partitions) {
		const auto name = partition.label.isEmpty() ? tr("Unnamed") : partition.label;
		parts.append(tr("%1 (%2, %3)", "name (file system, size)").arg(name, partition.fileSystem, humanSize(partition.size)));
	}
	return parts.join(QStringLiteral(", "));
}

void DeviceCard::setDevices(const QVector<DeviceInfo> &devices)
{
	const auto previous = device();
	{
		const QSignalBlocker blocker(mCombo);
		mDevices = devices;
		mCombo->clear();
		for (const auto &device : devices) {
			mCombo->addItem(tr("%1, %2 (%3)", "name, size (path)").arg(device.name, humanSize(device.size, 0), device.path), device.path);
			mCombo->setItemData(mCombo->count() - 1, contents(device), Qt::ToolTipRole);
		}
		// A single drive is chosen right away. With more of them, only the user knows which one to erase.
		auto index = devices.size() == 1 ? 0 : -1;
		for (auto i = 0; i < devices.size(); ++i) {
			if (devices[i].path == previous.path && devices[i].sequence == previous.sequence)
				index = i;
		}
		mCombo->setCurrentIndex(index);
	}
	refresh();
	emit deviceChanged();
}

DeviceInfo DeviceCard::device() const
{
	return mDevices.value(mCombo->currentIndex());
}

void DeviceCard::refresh()
{
	const auto current = device();
	mEmpty->setVisible(mDevices.isEmpty());
	mCombo->setVisible(!mDevices.isEmpty());
	mContents->setVisible(!mDevices.isEmpty());
	mContents->setText(current.partitions.isEmpty() ? tr("The drive is empty") :
		tr("Will be erased: %1").arg(contents(current)));
}

void DeviceCard::setProblem(const QString &problem)
{
	mProblem->setVisible(!problem.isEmpty());
	mProblemText->setText(problem);
}

void DeviceCard::setPlan(const QVector<PlannedPartition> &plan, SourceKind kind)
{
	mMap->setVisible(!plan.isEmpty());
	mPlanTitle->setVisible(!plan.isEmpty());
	mPlanTitle->setText(kind == SourceKind::Format ? tr("After formatting") : tr("After writing"));
	mMap->setPlan(plan, kind);
}

} // namespace lifus
