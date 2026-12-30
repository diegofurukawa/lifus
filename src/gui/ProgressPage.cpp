// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ProgressPage.h"

#include "core/Format.h"
#include "gui/PartitionMap.h"
#include "gui/Widgets.h"

#include <QHBoxLayout>
#include <QProgressBar>
#include <QStyle>
#include <QVBoxLayout>

namespace lifus {

ProgressPage::ProgressPage(QWidget *parent) :
	QWidget(parent),
	mTitle(makeLabel({}, "pageTitle")),
	mDevice(makeLabel({}, "muted")),
	mCard(new QFrame),
	mMap(new PartitionMap),
	mPercent(makeLabel({}, "strong")),
	mSpeed(makeLabel({}, "muted")),
	mStepsLayout(new QVBoxLayout)
{
	setObjectName(QStringLiteral("page"));
	mTitle->setWordWrap(true);
	mDevice->setWordWrap(true);

	mCard->setObjectName(QStringLiteral("card"));
	auto cardLayout = new QVBoxLayout(mCard);
	cardLayout->setContentsMargins(16, 16, 16, 16);
	cardLayout->setSpacing(12);
	auto numbers = new QHBoxLayout;
	numbers->addWidget(mPercent);
	numbers->addStretch();
	numbers->addWidget(mSpeed);
	cardLayout->addLayout(numbers);
	cardLayout->addWidget(mMap);

	mStepsLayout->setSpacing(4);

	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(20, 24, 20, 20);
	layout->setSpacing(4);
	layout->addWidget(mTitle);
	layout->addWidget(mDevice);
	layout->addSpacing(16);
	layout->addWidget(mCard);
	layout->addSpacing(16);
	layout->addLayout(mStepsLayout);
	layout->addStretch();
}

void ProgressPage::start(const QString &title, const QVector<DeviceInfo> &devices, const QVector<PlannedPartition> &plan, SourceKind kind)
{
	const auto device = devices.value(0);
	for (const auto &old : qAsConst(mDrives))
		delete old.row;
	mDrives.clear();
	mDevices = devices;
	mTitle->setText(title);
	mDevice->setText(devices.size() > 1 ? tr("%1 drives at the same time").arg(devices.size()) : tr("%1, %2 (%3)", "name, size (path)").arg(device.name, humanSize(device.size, 0), device.path));
	// The map fits a single drive only. Several have a row each.
	mCard->setVisible(devices.size() < 2);
	mMap->setPlan(plan, kind);
	mMap->setProgress(0);
	mStepNames.clear();
}

void ProgressPage::createSteps(const QStringList &names)
{
	for (const auto &step : qAsConst(mSteps))
		delete step.row;
	mSteps.clear();
	mStepNames = names;
	for (const auto &name : names) {
		auto row = new QWidget;
		auto layout = new QHBoxLayout(row);
		layout->setContentsMargins(4, 5, 4, 5);
		layout->setSpacing(10);
		auto texts = new QVBoxLayout;
		texts->setSpacing(1);
		Step step {row, new IconLabel(QStringLiteral("check"), IconLabel::Tone::Muted, 20), makeLabel(name), new ElidedLabel};
		step.detail->setObjectName(QStringLiteral("muted"));
		texts->addWidget(step.name);
		texts->addWidget(step.detail);
		layout->addWidget(step.icon, 0, Qt::AlignTop);
		layout->addLayout(texts, 1);
		mStepsLayout->addWidget(row);
		mSteps.append(step);
	}
}

QString ProgressPage::remainingTime(int seconds) const
{
	if (seconds < 0)
		return {};
	// It is an estimate, so more digits would promise too much.
	if (seconds < 60)
		return tr("less than 1 min left");
	const auto minutes = (seconds + 30) / 60;
	if (minutes < 60)
		return tr("about %1 min left").arg(minutes);
	return tr("about %1 h %2 min left").arg(minutes / 60).arg(minutes % 60);
}

void ProgressPage::setProgress(const ProgressInfo &info)
{
	if (info.steps != mStepNames)
		createSteps(info.steps);
	for (auto i = 0; i < mSteps.size(); ++i) {
		const auto &step = mSteps[i];
		const auto isCurrent = i == info.currentStep;
		if (i < info.currentStep)
			step.icon->setIcon(QStringLiteral("check"), IconLabel::Tone::Success);
		else if (isCurrent)
			step.icon->setIcon(QStringLiteral("chevron-right"), IconLabel::Tone::Accent);
		else
			step.icon->setIcon(QStringLiteral("pending"), IconLabel::Tone::Muted);
		step.name->setObjectName(isCurrent ? QStringLiteral("strong") : i < info.currentStep ? QString() : QStringLiteral("muted"));
		step.name->style()->unpolish(step.name);
		step.name->style()->polish(step.name);
		const auto detail = !isCurrent ? QString() : info.total == 0 ? info.detail :
			tr("%1 of %2").arg(humanSize(info.done), humanSize(info.total));
		step.detail->setText(detail);
		step.detail->setVisible(!detail.isEmpty());
	}
	mPercent->setText(tr("%1%").arg(int(info.progress * 100)));
	mSpeed->setText(speedTexts(info).join(QStringLiteral(", ")));
	mMap->setProgress(info.progress);
}

QStringList ProgressPage::speedTexts(const ProgressInfo &info) const
{
	QStringList texts;
	if (info.bytesPerSecond > 0)
		texts.append(tr("%1 per second").arg(humanSize(info.bytesPerSecond)));
	const auto remaining = remainingTime(info.secondsLeft);
	if (!remaining.isEmpty())
		texts.append(remaining);
	return texts;
}

void ProgressPage::createDrives()
{
	// The steps only told that the password is awaited.
	createSteps({});
	for (const auto &device : qAsConst(mDevices)) {
		auto row = new QWidget;
		auto layout = new QHBoxLayout(row);
		layout->setContentsMargins(4, 6, 4, 6);
		layout->setSpacing(10);
		Drive drive {device.path, row, new IconLabel(QStringLiteral("chevron-right"), IconLabel::Tone::Accent, 20), makeLabel({}, "strong"),
			makeLabel({}, "muted"), new QProgressBar};
		drive.detail->setWordWrap(true);
		drive.bar->setTextVisible(false);
		drive.bar->setRange(0, 1000);
		drive.bar->setAccessibleName(device.name);
		auto name = new ElidedLabel;
		name->setTextFormat(Qt::PlainText);
		name->setText(tr("%1, %2 (%3)", "name, size (path)").arg(device.name, humanSize(device.size, 0), device.path));
		auto line = new QHBoxLayout;
		line->addWidget(name, 1);
		line->addWidget(drive.percent);
		auto texts = new QVBoxLayout;
		texts->setSpacing(4);
		texts->addLayout(line);
		texts->addWidget(drive.bar);
		texts->addWidget(drive.detail);
		layout->addWidget(drive.icon, 0, Qt::AlignTop);
		layout->addLayout(texts, 1);
		mStepsLayout->addWidget(row);
		mDrives.append(drive);
	}
}

ProgressPage::Drive *ProgressPage::drive(const QString &path)
{
	if (mDrives.isEmpty())
		createDrives();
	for (auto &one : mDrives) {
		if (one.path == path)
			return &one;
	}
	return nullptr;
}

void ProgressPage::setDriveProgress(const QString &path, const ProgressInfo &info)
{
	const auto row = drive(path);
	if (!row)
		return;
	row->bar->setValue(int(info.progress * 1000));
	row->percent->setText(tr("%1%").arg(int(info.progress * 100)));
	row->detail->setText((QStringList {info.steps.value(info.currentStep)} + speedTexts(info)).join(QStringLiteral(", ")));
}

void ProgressPage::setDriveResult(const QString &path, bool success, const QString &text)
{
	const auto row = drive(path);
	if (!row)
		return;
	row->icon->setIcon(success ? QStringLiteral("check") : QStringLiteral("alert"), success ? IconLabel::Tone::Success : IconLabel::Tone::Danger);
	row->bar->hide();
	row->percent->clear();
	row->detail->setText(text);
}

} // namespace lifus
