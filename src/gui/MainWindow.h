// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"
#include "gui/ProgressPage.h"
#include "gui/ResultPage.h"

#include <QMainWindow>

class QBoxLayout;
class QMenu;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QToolButton;

namespace lifus {

class DeviceCard;
class ImageCard;
class OptionsCard;

class MainWindow : public QMainWindow
{
	Q_OBJECT
public:
	explicit MainWindow(QWidget *parent = nullptr);

	void setImage(const ImageInfo &image);
	void setDevices(const QVector<DeviceInfo> &devices);
	// The notice tells what happened to the last job, if it needs no page of its own.
	void showSetup(const QString &notice = {});
	void showProgress();
	void showSaving(const DeviceInfo &device);
	void showAnalyzing(bool active);
	// The drives the user agreed to erase.
	const QVector<DeviceInfo> &confirmedDevices() const { return mConfirmed; }
	QVector<DeviceInfo> selectedDevices() const;
	const ImageInfo &image() const { return mImage; }
	void setProgress(const ProgressInfo &info);
	void setDriveProgress(const QString &drive, const ProgressInfo &info);
	void setDriveResult(const QString &drive, bool success, const QString &text);
	// After the user cancelled, until the result is there.
	void showStopping();
	void showResult(const ResultInfo &result);

	OptionsCard *options() const { return mOptionsCard; }
	QMenu *menu() const { return mMenu; }

signals:
	// An empty path asks for a file.
	void openImageRequested(const QString &path);
	void imageChanged();
	void downloadRequested();
	void startRequested();
	void cancelRequested();
	void ejectRequested();
	void saveDriveRequested();
	void checksumsRequested();
	void logRequested();
	void aboutRequested();
	// An empty code follows the language of the system.
	void languageRequested(const QString &code);
	void hardDrivesToggled(bool visible);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	QScrollArea *createSetupPage();
	QWidget *createFooter();
	void createMenu();
	void choose(SourceKind kind);
	void confirmAndStart();
	void refresh();
	void refreshIcons();
	void arrangeCards();

	ImageInfo mImage;
	QVector<DeviceInfo> mConfirmed;
	QString mNotice;
	bool mFailed = false;
	bool mAnalyzing = false;

	ImageCard *mImageCard = nullptr;
	DeviceCard *mDeviceCard = nullptr;
	OptionsCard *mOptionsCard = nullptr;
	QBoxLayout *mCardsLayout = nullptr;
	QBoxLayout *mFirstColumn = nullptr;

	QMenu *mMenu = nullptr;
	QToolButton *mMenuButton = nullptr;
	QToolButton *mThemeButton = nullptr;
	QToolButton *mLogButton = nullptr;
	QLabel *mStatus = nullptr;
	QPushButton *mSecondary = nullptr;
	QPushButton *mPrimary = nullptr;

	QStackedWidget *mPages;
	// Created last, because creating it fills in the cards above.
	QScrollArea *mSetupPage;
	ProgressPage *mProgressPage;
	ResultPage *mResultPage;
};

} // namespace lifus
