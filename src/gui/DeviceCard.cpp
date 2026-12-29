// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/DeviceCard.h"

#include "core/Format.h"
#include "gui/PartitionMap.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QPushButton>

#include <algorithm>

namespace lifus {

namespace {

QString describe(const DeviceInfo &device)
{
	return DeviceCard::tr("%1, %2 (%3)", "name, size (path)").arg(device.name, humanSize(device.size, 0), device.path);
}

bool isSame(const DeviceInfo &one, const DeviceInfo &other)
{
	return one.path == other.path && one.sequence == other.sequence;
}

} // namespace

DeviceCard::DeviceCard(QWidget *parent) :
	Card(2, parent),
	mCombo(new QComboBox),
	mSeveral(makeButton(tr("Write to several"), "headerLink")),
	mList(new QWidget),
	mListLayout(new QVBoxLayout(mList)),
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
	mSeveral->setCheckable(true);
	mSeveral->setToolTip(tr("Writes the same to more than one USB stick at a time"));
	header()->addWidget(mSeveral);
	header()->addSpacing(12);
	header()->addWidget(hardDrives);
	connect(mSeveral, &QPushButton::toggled, this, &DeviceCard::setSeveral);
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
	mListLayout->setContentsMargins(0, 0, 0, 0);
	mListLayout->setSpacing(0);
	content()->addWidget(mList);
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
	const auto previous = mDevices.value(mCombo->currentIndex());
	const auto checked = this->devices();
	{
		const QSignalBlocker blocker(mCombo);
		mDevices = devices;
		mCombo->clear();
		for (const auto &device : devices) {
			mCombo->addItem(describe(device), device.path);
			mCombo->setItemData(mCombo->count() - 1, contents(device), Qt::ToolTipRole);
		}
		// A single drive is chosen right away. With more of them, only the user knows which one to erase.
		auto index = devices.size() == 1 ? 0 : -1;
		for (auto i = 0; i < devices.size(); ++i) {
			if (isSame(devices[i], previous))
				index = i;
		}
		mCombo->setCurrentIndex(index);
	}
	createRows(checked);
	refresh();
	emit deviceChanged();
}

DeviceInfo DeviceCard::device() const
{
	const auto all = devices();
	const auto smallest = std::min_element(all.begin(), all.end(), [](const DeviceInfo &one, const DeviceInfo &other) { return one.size < other.size; });
	return smallest == all.end() ? DeviceInfo() : *smallest;
}

QVector<DeviceInfo> DeviceCard::devices() const
{
	QVector<DeviceInfo> result;
	if (mSeveral->isChecked()) {
		for (const auto &row : mRows) {
			if (row.second->isChecked())
				result.append(row.first);
		}
	} else if (mCombo->currentIndex() >= 0) {
		result.append(mDevices.value(mCombo->currentIndex()));
	}
	return result;
}

void DeviceCard::createRows(const QVector<DeviceInfo> &checked)
{
	for (const auto &row : qAsConst(mRows))
		delete row.second;
	mRows.clear();
	for (const auto &device : qAsConst(mDevices)) {
		if (!device.removable)
			continue;
		auto row = new ToggleRow(describe(device));
		row->setToolTip(contents(device));
		row->setChecked(std::any_of(checked.begin(), checked.end(), [&device](const DeviceInfo &other) { return isSame(device, other); }));
		connect(row, &QCheckBox::toggled, this, [this] {
			refresh();
			emit deviceChanged();
		});
		mListLayout->addWidget(row);
		mRows.append({device, row});
	}
}

void DeviceCard::setSeveral(bool several)
{
	// The drive that was chosen before stays chosen.
	if (several)
		createRows({mDevices.value(mCombo->currentIndex())});
	mSeveral->setText(several ? tr("Write to one") : tr("Write to several"));
	refresh();
	emit deviceChanged();
}

void DeviceCard::refresh()
{
	const auto several = mSeveral->isChecked();
	const auto chosen = devices();
	QStringList texts;
	for (const auto &device : chosen) {
		if (!device.partitions.isEmpty())
			texts.append(contents(device));
	}
	const auto isEmpty = several ? mRows.isEmpty() : mDevices.isEmpty();
	// Without a second drive there is nothing to choose, but the way back always stays.
	mSeveral->setVisible(several || mRows.size() > 1);
	mEmpty->setVisible(isEmpty);
	mCombo->setVisible(!isEmpty && !several);
	mList->setVisible(!isEmpty && several);
	mContents->setVisible(!isEmpty && (!several || !chosen.isEmpty()));
	mContents->setText(!texts.isEmpty() ? tr("Will be erased: %1").arg(texts.join(QStringLiteral(", "))) :
		chosen.size() > 1 ? tr("The drives are empty") : tr("The drive is empty"));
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
