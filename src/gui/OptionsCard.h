// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"
#include "gui/Widgets.h"

class QComboBox;
class QGridLayout;
class QLineEdit;
class QSettings;
class QSlider;

namespace lifus {

// Shows only the options that make sense for the chosen image.
class OptionsCard : public Card
{
	Q_OBJECT
public:
	explicit OptionsCard(QWidget *parent = nullptr);
	void setSource(const ImageInfo &image, const DeviceInfo &device);
	WriteOptions options() const;
	// Tells what is missing before the drive can be written, if anything.
	QString problem() const;
	void readSettings(const QSettings &settings);
	void writeSettings(QSettings &settings) const;
	void setPersistence(quint64 size);
	void setAdvancedVisible(bool visible);
	void setWindowsToGo();

signals:
	void changed();
	void advancedOpened();

private:
	QWidget *createWindowsView();
	QWidget *createLinuxView();
	QWidget *createAdvancedView();
	void addField(QGridLayout *layout, int row, int column, const QString &title, QWidget *field);
	void fillChoices();
	void refresh();
	bool isWindows11() const;
	// Whether the choice between one and two ways to start exists.
	bool canLimitToBios() const;
	bool canFixOldBios() const;
	bool canValidateUefi(const WriteOptions &options) const;
	bool canBeSilent(const WriteOptions &options) const;
	QVector<QPair<QString, ToggleRow *>> windowsToggles() const;

	ImageInfo mImage;
	quint64 mDeviceSize = 0;
	quint64 mMaxPersistence = 0;

	SegmentedControl *mWindowsMode = nullptr;
	QWidget *mEditionView = nullptr;
	QComboBox *mEdition = nullptr;
	ToggleRow *mBypassRequirements = nullptr;
	ToggleRow *mNoOnlineAccount = nullptr;
	ToggleRow *mNoDataCollection = nullptr;
	ToggleRow *mLocalAccount = nullptr;
	QLineEdit *mAccountName = nullptr;
	ToggleRow *mRegion = nullptr;
	ToggleRow *mNoBitLocker = nullptr;
	ToggleRow *mRemoveExtras = nullptr;
	ToggleRow *mSilentInstall = nullptr;

	SegmentedControl *mLinuxMode = nullptr;
	QLabel *mLinuxModeHint = nullptr;
	QWidget *mPersistenceView = nullptr;
	QSlider *mPersistence = nullptr;
	QLabel *mPersistenceValue = nullptr;

	QFrame *mSeparator = nullptr;
	QPushButton *mAdvancedButton = nullptr;
	QLabel *mAdvancedSummary = nullptr;
	QWidget *mLayoutFields = nullptr;
	QComboBox *mScheme = nullptr;
	bool mBiosOnly = false;
	QWidget *mDriveView = nullptr;
	ToggleRow *mOldBiosFixes = nullptr;
	ToggleRow *mValidateUefi = nullptr;
	QComboBox *mTarget = nullptr;
	QLineEdit *mLabel = nullptr;
	QComboBox *mFileSystem = nullptr;
	QComboBox *mCluster = nullptr;
	QComboBox *mBadBlocks = nullptr;
	ToggleRow *mVerify = nullptr;
	ToggleRow *mSkipUnused = nullptr;

	// Created last, because creating them fills in the pointers above.
	QWidget *mWindowsView;
	QWidget *mLinuxView;
	QWidget *mAdvancedView;
};

} // namespace lifus
