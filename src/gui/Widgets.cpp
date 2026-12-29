// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/Widgets.h"

#include "gui/Theme.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>

namespace lifus {

namespace {

const int SwitchWidth = 36;
const int SwitchHeight = 20;
const int SwitchGap = 16;
const int RowPadding = 6;

} // namespace

QLabel *makeLabel(const QString &text, const char *objectName, QWidget *parent)
{
	auto label = new QLabel(text, parent);
	if (objectName)
		label->setObjectName(QLatin1String(objectName));
	return label;
}

QPushButton *makeButton(const QString &text, const char *objectName, QWidget *parent)
{
	auto button = new QPushButton(text, parent);
	if (objectName)
		button->setObjectName(QLatin1String(objectName));
	return button;
}

ElidedLabel::ElidedLabel(QWidget *parent) :
	QLabel(parent)
{
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

QSize ElidedLabel::minimumSizeHint() const
{
	return {40, fontMetrics().height()};
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setPen(palette().color(foregroundRole()));
	painter.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
}

IconLabel::IconLabel(const QString &icon, Tone tone, int size, QWidget *parent) :
	QLabel(parent),
	mIcon(icon),
	mTone(tone),
	mSize(size)
{
	setFixedSize(size, size);
	connect(&Theme::instance(), &Theme::changed, this, &IconLabel::refresh);
	refresh();
}

void IconLabel::setIcon(const QString &icon, Tone tone)
{
	mIcon = icon;
	mTone = tone;
	refresh();
}

void IconLabel::refresh()
{
	const auto &c = Theme::instance().colors();
	QColor color;
	switch (mTone) {
	case Tone::Muted: color = c.muted; break;
	case Tone::Text: color = c.text; break;
	case Tone::Accent: color = Theme::instance().isDark() ? c.accentMid : c.accent; break;
	case Tone::Success: color = c.success; break;
	case Tone::Warning: color = c.warning; break;
	case Tone::Danger: color = Theme::instance().isDark() ? QColor("#ff9a93") : c.danger; break;
	}
	setPixmap(Theme::instance().pixmap(mIcon, color, mSize, devicePixelRatioF()));
}

Card::Card(int number, QWidget *parent) :
	QFrame(parent),
	mTitle(makeLabel({}, "cardTitle")),
	mHeader(new QHBoxLayout),
	mContent(new QVBoxLayout(this))
{
	setObjectName(QStringLiteral("card"));
	mHeader->setSpacing(8);
	mHeader->addWidget(makeLabel(QString::number(number), "cardNumber"));
	mHeader->addWidget(mTitle);
	mHeader->addStretch();
	mContent->setContentsMargins(16, 12, 16, 14);
	mContent->setSpacing(10);
	mContent->addLayout(mHeader);
}

void Card::setTitle(const QString &title)
{
	mTitle->setText(title);
}

ToggleRow::ToggleRow(const QString &text, QWidget *parent) :
	QCheckBox(text, parent)
{
	setCursor(Qt::PointingHandCursor);
	auto policy = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
	mKnob.setDuration(120);
	mKnob.setStartValue(0.0);
	mKnob.setEndValue(1.0);
	connect(&mKnob, &QVariantAnimation::valueChanged, this, [this] { update(); });
	connect(this, &QCheckBox::toggled, this, [this](bool checked) {
		mKnob.stop();
		mKnob.setDirection(checked ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
		if (Theme::instance().animate() && isVisible())
			mKnob.start();
	});
}

QSize ToggleRow::sizeHint() const
{
	const auto text = fontMetrics().size(0, this->text());
	return {text.width() + SwitchGap + SwitchWidth + 4, qMax(text.height(), SwitchHeight) + 2 * RowPadding};
}

QSize ToggleRow::minimumSizeHint() const
{
	return {160, sizeHint().height()};
}

int ToggleRow::heightForWidth(int width) const
{
	const auto textWidth = width - SwitchGap - SwitchWidth - 4;
	const auto text = fontMetrics().boundingRect(0, 0, textWidth, 1000, Qt::TextWordWrap, this->text());
	return qMax(text.height(), SwitchHeight) + 2 * RowPadding;
}

bool ToggleRow::hitButton(const QPoint &pos) const
{
	return rect().contains(pos);
}

void ToggleRow::paintEvent(QPaintEvent *)
{
	const auto &c = Theme::instance().colors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	const QRectF track(width() - SwitchWidth - 3, (height() - SwitchHeight) / 2.0, SwitchWidth, SwitchHeight);
	const auto textRect = rect().adjusted(0, 0, -(SwitchWidth + SwitchGap), 0);
	painter.setPen(isEnabled() ? c.text : c.muted);
	painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, text());

	const auto moving = mKnob.state() == QAbstractAnimation::Running;
	const auto position = moving ? mKnob.currentValue().toReal() : (isChecked() ? 1.0 : 0.0);
	const auto fill = isEnabled() ? (isChecked() ? c.accent : c.surface) : c.line;
	painter.setBrush(fill);
	painter.setPen(QPen(isChecked() && isEnabled() ? c.accent : c.control, 1.25));
	painter.drawRoundedRect(track.adjusted(0.6, 0.6, -0.6, -0.6), SwitchHeight / 2.0, SwitchHeight / 2.0);

	const qreal radius = 6;
	const auto travel = SwitchWidth - SwitchHeight;
	const QPointF center(track.left() + SwitchHeight / 2.0 + position * travel, track.center().y());
	painter.setPen(Qt::NoPen);
	painter.setBrush(isChecked() ? c.accentText : c.control);
	painter.drawEllipse(center, radius, radius);

	if (hasFocus()) {
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(Theme::instance().isDark() ? c.accentMid : c.accent, 2));
		painter.drawRoundedRect(track.adjusted(-2, -3, 2, 3), SwitchHeight / 2.0 + 3, SwitchHeight / 2.0 + 3);
	}
}

SegmentedControl::SegmentedControl(QWidget *parent) :
	QFrame(parent),
	mLayout(new QHBoxLayout(this)),
	mGroup(new QButtonGroup(this))
{
	setObjectName(QStringLiteral("track"));
	mLayout->setContentsMargins(3, 3, 3, 3);
	mLayout->setSpacing(3);
	connect(mGroup, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
		if (checked)
			emit changed(id);
	});
}

void SegmentedControl::addSegment(const QString &text, int id, const QString &toolTip)
{
	auto button = makeButton(text, "segment");
	button->setCheckable(true);
	button->setToolTip(toolTip);
	button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	mGroup->addButton(button, id);
	mLayout->addWidget(button, 1);
	if (mGroup->buttons().size() == 1)
		button->setChecked(true);
}

int SegmentedControl::current() const
{
	return mGroup->checkedId();
}

void SegmentedControl::setCurrent(int id)
{
	if (auto button = mGroup->button(id))
		button->setChecked(true);
}

} // namespace lifus
