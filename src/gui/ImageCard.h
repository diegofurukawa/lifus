// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"
#include "gui/Widgets.h"

class QStackedLayout;

namespace lifus {

class ImageCard : public Card
{
	Q_OBJECT
public:
	explicit ImageCard(QWidget *parent = nullptr);
	void setImage(const ImageInfo &image);

signals:
	void chooseFile();
	void fileDropped(const QString &path);
	void downloadWindows();
	void formatOnly();
	void freeDos();
	void cleared();

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	QWidget *createEmptyView();
	QWidget *createImageView();
	void setDropActive(bool active);

	QFrame *mDropArea = nullptr;
	IconLabel *mIcon = nullptr;
	QLabel *mName = nullptr;
	QLabel *mDetails = nullptr;
	// Created last, because creating them fills in the pointers above.
	QWidget *mEmptyView;
	QWidget *mImageView;
};

} // namespace lifus
