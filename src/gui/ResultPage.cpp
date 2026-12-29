// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ResultPage.h"

#include "gui/Widgets.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace lifus {

ResultPage::ResultPage(QWidget *parent) :
	QWidget(parent),
	mIcon(new IconLabel(QStringLiteral("check"), IconLabel::Tone::Success, 40)),
	mTitle(makeLabel({}, "pageTitle")),
	mMessage(makeLabel({})),
	mCard(new QFrame),
	mListTitle(makeLabel({}, "strong")),
	mList(new QVBoxLayout)
{
	setObjectName(QStringLiteral("page"));
	mTitle->setWordWrap(true);
	mMessage->setWordWrap(true);
	mMessage->setTextInteractionFlags(Qt::TextSelectableByMouse);
	mCard->setObjectName(QStringLiteral("card"));
	auto cardLayout = new QVBoxLayout(mCard);
	cardLayout->setContentsMargins(16, 14, 16, 16);
	cardLayout->setSpacing(10);
	cardLayout->addWidget(mListTitle);
	cardLayout->addLayout(mList);
	mList->setSpacing(8);

	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(20, 28, 20, 20);
	layout->setSpacing(6);
	layout->addWidget(mIcon);
	layout->addSpacing(6);
	layout->addWidget(mTitle);
	layout->addWidget(mMessage);
	layout->addSpacing(16);
	layout->addWidget(mCard);
	layout->addStretch();
}

void ResultPage::setResult(const ResultInfo &result)
{
	if (result.success)
		mIcon->setIcon(QStringLiteral("check"), IconLabel::Tone::Success);
	else
		mIcon->setIcon(QStringLiteral("alert"), result.partial ? IconLabel::Tone::Warning : IconLabel::Tone::Danger);
	mTitle->setText(result.title);
	mMessage->setText(result.message);
	mListTitle->setText(result.listTitle);
	mCard->setVisible(!result.list.isEmpty());
	qDeleteAll(mRows);
	mRows.clear();
	for (auto i = 0; i < result.list.size(); ++i) {
		auto row = new QWidget;
		auto layout = new QHBoxLayout(row);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(8);
		auto marker = makeLabel(result.ordered ? QStringLiteral("%1.").arg(i + 1) : QStringLiteral("•"), "muted");
		marker->setFixedWidth(18);
		auto text = makeLabel(result.list[i]);
		text->setWordWrap(true);
		layout->addWidget(marker, 0, Qt::AlignTop);
		layout->addWidget(text, 1);
		mList->addWidget(row);
		mRows.append(row);
	}
}

} // namespace lifus
