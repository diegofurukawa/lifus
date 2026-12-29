// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace lifus {

class IconLabel;

struct ResultInfo
{
	bool success = true;
	QString title;
	QString message;
	QString listTitle;
	QStringList list;
	// Numbers the list, for steps that follow each other.
	bool ordered = false;
	// Some of several drives are ready, others failed.
	bool partial = false;
};

class ResultPage : public QWidget
{
	Q_OBJECT
public:
	explicit ResultPage(QWidget *parent = nullptr);
	void setResult(const ResultInfo &result);

private:
	IconLabel *mIcon;
	QLabel *mTitle;
	QLabel *mMessage;
	QWidget *mCard;
	QLabel *mListTitle;
	QVBoxLayout *mList;
	QVector<QWidget *> mRows;
};

} // namespace lifus
