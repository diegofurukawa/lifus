// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ProgressPage.h"

#include "core/Format.h"
#include "gui/PartitionMap.h"
#include "gui/Widgets.h"

#include <QHBoxLayout>
#include <QStyle>
#include <QVBoxLayout>

namespace lifus {

ProgressPage::ProgressPage(QWidget *parent) :
	QWidget(parent),
	mTitle(makeLabel({}, "pageTitle")),
	mDevice(makeLabel({}, "muted")),
	mMap(new PartitionMap),
	mPercent(makeLabel({}, "strong")),
	mSpeed(makeLabel({}, "muted")),
	mStepsLayout(new QVBoxLayout)
{
	setObjectName(QStringLiteral("page"));
	mTitle->setWordWrap(true);
	mDevice->setWordWrap(true);

	auto card = new QFrame;
	card->setObjectName(QStringLiteral("card"));
	auto cardLayout = new QVBoxLayout(card);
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
	layout->addWidget(card);
	layout->addSpacing(16);
	layout->addLayout(mStepsLayout);
	layout->addStretch();
}

void ProgressPage::start(const QString &title, const DeviceInfo &device, const QVector<PlannedPartition> &plan, SourceKind kind)
{
	mTitle->setText(title);
	mDevice->setText(tr("%1, %2 (%3)", "name, size (path)").arg(device.name, humanSize(device.size, 0), device.path));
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
	if (seconds < 60)
		return tr("%1 s left").arg(seconds);
	if (seconds < 3600)
		return tr("%1 min %2 s left").arg(seconds / 60).arg(seconds % 60);
	return tr("%1 h %2 min left").arg(seconds / 3600).arg(seconds / 60 % 60);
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
	QStringList speed;
	if (info.bytesPerSecond > 0)
		speed.append(tr("%1 per second").arg(humanSize(info.bytesPerSecond)));
	const auto remaining = remainingTime(info.secondsLeft);
	if (!remaining.isEmpty())
		speed.append(remaining);
	mSpeed->setText(speed.join(QStringLiteral(", ")));
	mMap->setProgress(info.progress);
}

} // namespace lifus
