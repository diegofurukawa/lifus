// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/MainWindow.h"

#include "core/Format.h"
#include "gui/ConfirmDialog.h"
#include "gui/DeviceCard.h"
#include "gui/ImageCard.h"
#include "gui/OptionsCard.h"
#include "gui/Theme.h"
#include "gui/Widgets.h"

#include <QActionGroup>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>

namespace lifus {

namespace {

// From this width on the options move next to the image and the drive.
const int WideLayout = 860;

} // namespace

MainWindow::MainWindow(QWidget *parent) :
	QMainWindow(parent),
	mPages(new QStackedWidget),
	mSetupPage(createSetupPage()),
	mProgressPage(new ProgressPage),
	mResultPage(new ResultPage)
{
	setWindowTitle(QStringLiteral("LiFus"));
	createMenu();

	mPages->addWidget(mSetupPage);
	mPages->addWidget(mProgressPage);
	mPages->addWidget(mResultPage);

	auto central = new QWidget;
	central->setObjectName(QStringLiteral("page"));
	auto layout = new QVBoxLayout(central);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(mPages, 1);
	layout->addWidget(createFooter());
	setCentralWidget(central);

	setMinimumSize(460, 420);
	resize(560, qMin(790, screen()->availableGeometry().height() - 60));

	connect(&Theme::instance(), &Theme::changed, this, &MainWindow::refreshIcons);
	refreshIcons();
	refresh();
}

QScrollArea *MainWindow::createSetupPage()
{
	mImageCard = new ImageCard;
	mDeviceCard = new DeviceCard;
	mOptionsCard = new OptionsCard;

	auto page = new QWidget;
	page->setObjectName(QStringLiteral("page"));
	mCardsLayout = new QBoxLayout(QBoxLayout::TopToBottom, page);
	mCardsLayout->setContentsMargins(16, 16, 16, 16);
	mCardsLayout->setSpacing(12);
	mFirstColumn = new QVBoxLayout;
	mFirstColumn->setSpacing(12);
	mFirstColumn->addWidget(mImageCard);
	mFirstColumn->addWidget(mDeviceCard);
	mFirstColumn->addStretch();
	auto second = new QVBoxLayout;
	second->addWidget(mOptionsCard);
	second->addStretch();
	mCardsLayout->addLayout(mFirstColumn);
	mCardsLayout->addLayout(second);

	auto scroll = new QScrollArea;
	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setWidget(page);

	connect(mImageCard, &ImageCard::chooseFile, this, [this] { emit openImageRequested({}); });
	connect(mImageCard, &ImageCard::fileDropped, this, &MainWindow::openImageRequested);
	connect(mImageCard, &ImageCard::downloadWindows, this, &MainWindow::downloadRequested);
	connect(mImageCard, &ImageCard::cleared, this, [this] { choose(SourceKind::None); });
	connect(mImageCard, &ImageCard::formatOnly, this, [this] { choose(SourceKind::Format); });
	connect(mImageCard, &ImageCard::freeDos, this, [this] { choose(SourceKind::FreeDos); });
	connect(mDeviceCard, &DeviceCard::deviceChanged, this, [this] {
		mOptionsCard->setSource(mImage, mDeviceCard->device());
		refresh();
	});
	connect(mDeviceCard, &DeviceCard::hardDrivesToggled, this, &MainWindow::hardDrivesToggled);
	connect(mOptionsCard, &OptionsCard::changed, this, &MainWindow::refresh);
	connect(mOptionsCard, &OptionsCard::advancedOpened, this, [this] {
		// The new fields only have a place after the layout was updated.
		QTimer::singleShot(0, this, [this] {
			auto bar = mSetupPage->verticalScrollBar();
			bar->setValue(bar->maximum());
		});
	});
	return scroll;
}

QWidget *MainWindow::createFooter()
{
	auto footer = new QFrame;
	footer->setObjectName(QStringLiteral("footer"));
	const auto makeTool = [](const QString &name) {
		auto button = new QToolButton;
		button->setToolTip(name);
		button->setAccessibleName(name);
		button->setIconSize({20, 20});
		return button;
	};
	mMenuButton = makeTool(tr("Menu"));
	mMenuButton->setMenu(mMenu);
	mMenuButton->setPopupMode(QToolButton::InstantPopup);
	mThemeButton = makeTool(tr("Switch between light and dark"));
	mLogButton = makeTool(tr("Show the log"));
	mStatus = makeLabel({}, "muted");
	mStatus->setWordWrap(true);
	mStatus->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	mSecondary = makeButton({}, "large");
	mPrimary = makeButton({}, "primary");

	auto layout = new QHBoxLayout(footer);
	layout->setContentsMargins(12, 10, 16, 10);
	layout->setSpacing(4);
	layout->addWidget(mMenuButton);
	layout->addWidget(mThemeButton);
	layout->addWidget(mLogButton);
	layout->addWidget(mStatus, 1);
	layout->addSpacing(8);
	layout->addWidget(mSecondary);
	layout->addSpacing(6);
	layout->addWidget(mPrimary);

	connect(mThemeButton, &QToolButton::clicked, this, [] {
		auto &theme = Theme::instance();
		theme.setMode(theme.isDark() ? Theme::Mode::Light : Theme::Mode::Dark);
	});
	connect(mLogButton, &QToolButton::clicked, this, &MainWindow::logRequested);
	connect(mPrimary, &QPushButton::clicked, this, [this] {
		if (mPages->currentWidget() == mSetupPage)
			confirmAndStart();
		else if (mFailed)
			showSetup();
		else
			emit ejectRequested();
	});
	connect(mSecondary, &QPushButton::clicked, this, [this] {
		if (mPages->currentWidget() == mProgressPage)
			emit cancelRequested();
		else if (mFailed)
			emit logRequested();
		else
			showSetup();
	});
	return footer;
}

void MainWindow::createMenu()
{
	mMenu = new QMenu(this);
	mMenu->addAction(tr("Save drive to a file…"), this, &MainWindow::saveDriveRequested);
	mMenu->addAction(tr("Checksums of the image…"), this, &MainWindow::checksumsRequested);
	mMenu->addSeparator();
	auto themes = mMenu->addMenu(tr("Theme"));
	auto group = new QActionGroup(this);
	const QVector<QPair<QString, Theme::Mode>> modes = {
		{tr("Same as the system"), Theme::Mode::System}, {tr("Light"), Theme::Mode::Light}, {tr("Dark"), Theme::Mode::Dark}};
	for (const auto &mode : modes) {
		auto action = themes->addAction(mode.first);
		action->setCheckable(true);
		action->setActionGroup(group);
		action->setChecked(Theme::instance().mode() == mode.second);
		connect(action, &QAction::triggered, this, [mode] { Theme::instance().setMode(mode.second); });
		connect(&Theme::instance(), &Theme::changed, action, [action, mode] {
			action->setChecked(Theme::instance().mode() == mode.second);
		});
	}
	auto languages = mMenu->addMenu(tr("Language"));
	languages->addAction(tr("Same as the system"), this, [this] { emit languageRequested({}); });
	languages->addAction(QStringLiteral("English"), this, [this] { emit languageRequested(QStringLiteral("en")); });
	languages->addAction(QStringLiteral("Português"), this, [this] { emit languageRequested(QStringLiteral("pt_BR")); });
	mMenu->addAction(tr("Show the log"), this, &MainWindow::logRequested);
	mMenu->addSeparator();
	mMenu->addAction(tr("About LiFus"), this, &MainWindow::aboutRequested);
}

void MainWindow::choose(SourceKind kind)
{
	ImageInfo image;
	image.kind = kind;
	setImage(image);
}

void MainWindow::confirmAndStart()
{
	const auto action = mImage.kind == SourceKind::Format ? tr("Erase and format") : tr("Erase and write");
	// The list may change while the question is open, but the answer is only about these drives.
	mConfirmed = mDeviceCard->devices();
	ConfirmDialog dialog(mConfirmed, action, mOptionsCard->options().windows.silentInstall, this);
	if (dialog.exec() == QDialog::Accepted)
		emit startRequested();
}

void MainWindow::setImage(const ImageInfo &image)
{
	mImage = image;
	mImageCard->setImage(image);
	mOptionsCard->setSource(image, mDeviceCard->device());
	mNotice.clear();
	arrangeCards();
	refresh();
	emit imageChanged();
}

QVector<DeviceInfo> MainWindow::selectedDevices() const
{
	return mDeviceCard->devices();
}

void MainWindow::setDevices(const QVector<DeviceInfo> &devices)
{
	mDeviceCard->setDevices(devices);
}

void MainWindow::showAnalyzing(bool active)
{
	mAnalyzing = active;
	refresh();
}

void MainWindow::showSetup(const QString &notice)
{
	mNotice = notice;
	mPages->setCurrentWidget(mSetupPage);
	refresh();
}

void MainWindow::showProgress()
{
	const auto devices = mConfirmed.isEmpty() ? mDeviceCard->devices() : mConfirmed;
	const auto title = mImage.kind == SourceKind::Format ? (devices.size() > 1 ? tr("Formatting the drives") : tr("Formatting the drive")) :
		mImage.kind == SourceKind::FreeDos ? tr("Writing FreeDOS") : tr("Writing %1").arg(mImage.system);
	// Without this, the focus moves on to the menu when the start button disappears.
	mProgressPage->setFocusPolicy(Qt::TabFocus);
	mProgressPage->start(title, devices, planLayout(devices.value(0), mImage, mOptionsCard->options()), mImage.kind);
	mPages->setCurrentWidget(mProgressPage);
	mProgressPage->setFocus();
	refresh();
}

void MainWindow::showSaving(const DeviceInfo &device)
{
	mConfirmed = {device};
	mProgressPage->start(tr("Saving the drive to a file"), {device}, {{PartitionRole::Main, {}, device.size}}, SourceKind::Raw);
	mPages->setCurrentWidget(mProgressPage);
	refresh();
}

void MainWindow::setProgress(const ProgressInfo &info)
{
	mProgressPage->setProgress(info);
}

void MainWindow::setDriveProgress(const QString &drive, const ProgressInfo &info)
{
	mProgressPage->setDriveProgress(drive, info);
}

void MainWindow::setDriveResult(const QString &drive, bool success, const QString &text)
{
	mProgressPage->setDriveResult(drive, success, text);
}

void MainWindow::showStopping()
{
	mSecondary->setEnabled(false);
	mStatus->setText(mConfirmed.size() > 1 ? tr("Stopping… Do not unplug the drives") : tr("Stopping… Do not unplug the drive"));
}

void MainWindow::showResult(const ResultInfo &result)
{
	// After a partial success there are drives to eject.
	mFailed = !result.success && !result.partial;
	mResultPage->setResult(result);
	mPages->setCurrentWidget(mResultPage);
	refresh();
	mPrimary->setFocus();
}

void MainWindow::refresh()
{
	// The cards report changes while the window is still being created.
	if (!mPrimary)
		return;

	const auto page = mPages->currentWidget();
	mPrimary->setVisible(page != mProgressPage);
	mSecondary->setVisible(page != mSetupPage);
	mSecondary->setEnabled(true);
	mStatus->setText({});
	if (page == mProgressPage) {
		mStatus->setText(mConfirmed.size() > 1 ? tr("Do not unplug the drives") : tr("Do not unplug the drive"));
		mSecondary->setText(tr("Cancel"));
		return;
	}
	if (page == mResultPage) {
		mPrimary->setEnabled(true);
		mPrimary->setText(mFailed ? tr("Try again") : mConfirmed.size() > 1 ? tr("Eject drives") : tr("Eject drive"));
		mSecondary->setText(mFailed ? tr("Show the log") : tr("Write another"));
		return;
	}

	const auto device = mDeviceCard->device();
	const auto several = mDeviceCard->devices().size() > 1;
	const auto hasSource = mImage.kind != SourceKind::None;
	const auto fits = device.size == 0 || mImage.size < device.size;
	mOptionsCard->setVisible(hasSource && fits);
	mDeviceCard->setProblem(fits ? QString() :
		tr("The image needs %1 and does not fit on this drive. Use a larger one.").arg(humanSize(mImage.size)));
	mDeviceCard->setPlan(fits ? planLayout(device, mImage, mOptionsCard->options()) : QVector<PlannedPartition>(), mImage.kind);
	mPrimary->setText(mImage.kind == SourceKind::Format ? (several ? tr("Format drives") : tr("Format drive")) :
		several ? tr("Write drives") : tr("Write drive"));
	const auto problem = fits ? mOptionsCard->problem() : QString();
	mPrimary->setEnabled(hasSource && device.size > 0 && fits && problem.isEmpty() && !mAnalyzing);
	mImageCard->setEnabled(!mAnalyzing);
	if (mAnalyzing)
		mStatus->setText(tr("Reading the image…"));
	else if (!mNotice.isEmpty())
		mStatus->setText(mNotice);
	else if (!hasSource)
		mStatus->setText(tr("Choose an image"));
	else if (device.size == 0)
		mStatus->setText(mDeviceCard->hasDevices() ? tr("Choose a drive") : tr("Plug in a USB drive"));
	else
		mStatus->setText(problem);
}

void MainWindow::refreshIcons()
{
	const auto &theme = Theme::instance();
	const auto color = theme.colors().muted;
	mMenuButton->setIcon(theme.icon(QStringLiteral("menu"), color));
	mThemeButton->setIcon(theme.icon(QStringLiteral("theme"), color));
	mLogButton->setIcon(theme.icon(QStringLiteral("log"), color));
}

void MainWindow::arrangeCards()
{
	const auto wide = width() >= WideLayout && mImage.kind != SourceKind::None;
	mCardsLayout->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
	const auto empty = mImage.kind == SourceKind::None;
	mCardsLayout->setStretch(0, wide || empty ? 1 : 0);
	mCardsLayout->setStretch(1, empty ? 0 : 1);
	// Without an image there is nothing else to do, so the drop area gets the free space.
	mFirstColumn->setStretch(0, empty ? 1 : 0);
	mFirstColumn->setStretch(2, empty ? 0 : 1);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
	QMainWindow::resizeEvent(event);
	arrangeCards();
}

} // namespace lifus
