// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/WindowsDownload.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QThread>

#include <atomic>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

namespace lifus {

class ElidedLabel;

class LogDialog : public QDialog
{
	Q_OBJECT
public:
	LogDialog(const QStringList &lines, QWidget *parent = nullptr);
	void append(const QString &text);

private:
	void save();

	QPlainTextEdit *mText;
};

class AboutDialog : public QDialog
{
	Q_OBJECT
public:
	explicit AboutDialog(QWidget *parent = nullptr);
};

class ChecksumDialog : public QDialog
{
	Q_OBJECT
public:
	ChecksumDialog(const QString &path, QWidget *parent = nullptr);
	~ChecksumDialog() override;

private:
	void compare();

	QGridLayout *mRows;
	QProgressBar *mProgress;
	QLabel *mResult;
	QLineEdit *mExpected;
	QVector<QPair<QString, QString>> mSums;
	std::atomic<bool> mCancelled {false};
	QThread *mThread = nullptr;
};

class DownloadDialog : public QDialog
{
	Q_OBJECT
public:
	explicit DownloadDialog(const QString &folder, QWidget *parent = nullptr);
	QString path() const { return mPath; }
	WindowsDownload &service() { return mService; }

protected:
	void reject() override;

private:
	void loadLanguages();
	void start();
	void setBusy(bool busy, const QString &status);

	WindowsDownload mService;
	QVector<WindowsDownload::Language> mLanguages;
	QString mFolder;
	QString mPath;
	QComboBox *mRelease;
	QComboBox *mLanguage;
	ElidedLabel *mFolderLabel;
	QPushButton *mChooseFolder;
	QProgressBar *mProgress;
	QLabel *mStatus;
	QPushButton *mBrowser;
	QPushButton *mCancel;
	QPushButton *mStart;
	qint64 mSpeedBytes = 0;
	qint64 mSpeed = 0;
	QElapsedTimer mSpeedClock;
};

// Tells something, or asks a question if there is an action. It is accepted when the action was chosen.
class MessageDialog : public QDialog
{
	Q_OBJECT
public:
	MessageDialog(const QString &title, const QString &text, const QString &action, QWidget *parent);
};

void tellUser(QWidget *parent, const QString &title, const QString &text);

} // namespace lifus
