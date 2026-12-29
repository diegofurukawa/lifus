// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ImageCard.h"

#include "core/Format.h"

#include <QDragEnterEvent>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPushButton>
#include <QStyle>

namespace lifus {

ImageCard::ImageCard(QWidget *parent) :
	Card(1, parent),
	mEmptyView(createEmptyView()),
	mImageView(createImageView())
{
	setAcceptDrops(true);
	content()->addWidget(mEmptyView, 1);
	content()->addWidget(mImageView);
	setImage({});
}

QWidget *ImageCard::createEmptyView()
{
	auto view = new QWidget;
	auto layout = new QVBoxLayout(view);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);

	mDropArea = new QFrame;
	mDropArea->setObjectName(QStringLiteral("dropArea"));
	auto area = new QVBoxLayout(mDropArea);
	area->setContentsMargins(16, 22, 16, 22);
	area->setSpacing(14);
	area->addStretch();
	area->addWidget(new IconLabel(QStringLiteral("disc"), IconLabel::Tone::Muted, 40), 0, Qt::AlignCenter);
	auto hint = makeLabel(tr("Drop an ISO or disk image here"));
	hint->setAlignment(Qt::AlignCenter);
	hint->setWordWrap(true);
	area->addWidget(hint);
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	auto choose = makeButton(tr("Choose file"));
	auto download = makeButton(tr("Download Windows"));
	buttons->addStretch();
	buttons->addWidget(choose);
	buttons->addWidget(download);
	buttons->addStretch();
	area->addLayout(buttons);
	area->addStretch();
	layout->addWidget(mDropArea, 1);

	auto alternatives = new QHBoxLayout;
	alternatives->setSpacing(4);
	auto format = makeButton(tr("Just format"), "link");
	auto freeDosButton = makeButton(tr("Create FreeDOS drive"), "link");
	alternatives->addWidget(makeLabel(tr("Without an image:"), "muted"));
	alternatives->addWidget(format);
	alternatives->addWidget(freeDosButton);
	alternatives->addStretch();
	layout->addLayout(alternatives);

	connect(choose, &QPushButton::clicked, this, &ImageCard::chooseFile);
	connect(download, &QPushButton::clicked, this, &ImageCard::downloadWindows);
	connect(format, &QPushButton::clicked, this, &ImageCard::formatOnly);
	connect(freeDosButton, &QPushButton::clicked, this, &ImageCard::freeDos);
	return view;
}

QWidget *ImageCard::createImageView()
{
	auto view = new QWidget;
	auto layout = new QHBoxLayout(view);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(12);
	mIcon = new IconLabel(QStringLiteral("file"), IconLabel::Tone::Accent, 32);
	mName = makeLabel({}, "strong");
	mName->setTextInteractionFlags(Qt::TextSelectableByMouse);
	mDetails = new ElidedLabel;
	mDetails->setObjectName(QStringLiteral("muted"));
	auto change = makeButton(tr("Change"));
	auto texts = new QVBoxLayout;
	texts->setSpacing(2);
	texts->addWidget(mName);
	texts->addWidget(mDetails);
	layout->addWidget(mIcon);
	layout->addLayout(texts, 1);
	layout->addWidget(change);
	connect(change, &QPushButton::clicked, this, &ImageCard::cleared);
	return view;
}

void ImageCard::setImage(const ImageInfo &image)
{
	const auto hasSource = image.kind != SourceKind::None;
	mEmptyView->setVisible(!hasSource);
	mImageView->setVisible(hasSource);
	setTitle(tr("Image"));

	QString icon;
	switch (image.kind) {
	case SourceKind::None: return;
	case SourceKind::Windows: icon = QStringLiteral("windows"); break;
	case SourceKind::Linux: icon = QStringLiteral("disc"); break;
	case SourceKind::Raw: icon = QStringLiteral("file"); break;
	case SourceKind::Format:
		icon = QStringLiteral("erase");
		mName->setText(tr("Just format"));
		mDetails->setText(tr("An empty drive, ready for files"));
		break;
	case SourceKind::FreeDos:
		icon = QStringLiteral("terminal");
		mName->setText(tr("FreeDOS"));
		mDetails->setText(tr("For BIOS updates. Starts on PCs with legacy BIOS"));
		break;
	}
	mIcon->setIcon(icon, IconLabel::Tone::Accent);
	if (!image.fileName.isEmpty()) {
		mName->setText(image.system);
		mDetails->setText(tr("%1, %2", "size, file name").arg(humanSize(image.size), image.fileName));
		mDetails->setToolTip(image.fileName);
	}
}

void ImageCard::setDropActive(bool active)
{
	mDropArea->setProperty("active", active);
	mDropArea->style()->unpolish(mDropArea);
	mDropArea->style()->polish(mDropArea);
}

void ImageCard::dragEnterEvent(QDragEnterEvent *event)
{
	const auto urls = event->mimeData()->urls();
	if (urls.size() == 1 && urls.first().isLocalFile()) {
		event->acceptProposedAction();
		setDropActive(true);
	}
}

void ImageCard::dragLeaveEvent(QDragLeaveEvent *)
{
	setDropActive(false);
}

void ImageCard::dropEvent(QDropEvent *event)
{
	setDropActive(false);
	emit fileDropped(event->mimeData()->urls().first().toLocalFile());
}

} // namespace lifus
