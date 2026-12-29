// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QCheckBox>
#include <QFrame>
#include <QLabel>
#include <QVariantAnimation>

class QButtonGroup;
class QHBoxLayout;
class QPushButton;
class QToolButton;
class QVBoxLayout;

namespace lifus {

QLabel *makeLabel(const QString &text, const char *objectName = nullptr, QWidget *parent = nullptr);
QPushButton *makeButton(const QString &text, const char *objectName = nullptr, QWidget *parent = nullptr);

// A single line that is shortened in the middle, so that the end of a file name stays visible.
class ElidedLabel : public QLabel
{
	Q_OBJECT
public:
	explicit ElidedLabel(QWidget *parent = nullptr);
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *event) override;
};

// Shows an icon in a color of the theme and follows theme changes.
class IconLabel : public QLabel
{
	Q_OBJECT
public:
	enum class Tone { Muted, Text, Accent, Success, Warning, Danger };

	IconLabel(const QString &icon, Tone tone, int size, QWidget *parent = nullptr);
	void setIcon(const QString &icon, Tone tone);

private:
	void refresh();

	QString mIcon;
	Tone mTone;
	int mSize;
};

// One of the numbered steps of the main window.
class Card : public QFrame
{
	Q_OBJECT
public:
	Card(int number, QWidget *parent = nullptr);
	void setTitle(const QString &title);

protected:
	QHBoxLayout *header() const { return mHeader; }
	QVBoxLayout *content() const { return mContent; }

private:
	QLabel *mTitle;
	QHBoxLayout *mHeader;
	QVBoxLayout *mContent;
};

// A check box drawn as a row with the text on the left and a switch on the right.
class ToggleRow : public QCheckBox
{
	Q_OBJECT
public:
	explicit ToggleRow(const QString &text, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;

protected:
	bool hitButton(const QPoint &pos) const override;
	void paintEvent(QPaintEvent *event) override;

private:
	QVariantAnimation mKnob;
};

// Two or more choices next to each other of which exactly one is active.
class SegmentedControl : public QFrame
{
	Q_OBJECT
public:
	explicit SegmentedControl(QWidget *parent = nullptr);
	void addSegment(const QString &text, int id, const QString &toolTip = {});
	int current() const;
	void setCurrent(int id);

signals:
	void changed(int id);

private:
	QHBoxLayout *mLayout;
	QButtonGroup *mGroup;
};

} // namespace lifus
