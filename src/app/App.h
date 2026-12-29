// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "gui/Backend.h"

#include <QDialog>
#include <QPointer>
#include <QSettings>
#include <QTranslator>

#include <memory>

class QThread;

namespace lifus {

class LogDialog;
class MainWindow;

// Connects the window with the drives, the images and the helper.
class App : public QObject
{
	Q_OBJECT
public:
	App();
	~App() override;
	void open(const QString &path);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void createWindow();
	void changeLanguage(const QString &code);
	void loadTranslation();
	void saveSettings();
	QString lastFolder() const;
	void setLastFolder(const QString &file);

	void analyzed(const ImageInfo &image, const QString &error);
	void download();
	void showChecksums();
	void showLog();

	void write();
	void saveDrive();
	void run(const Job &job);
	bool confirmCancel();
	void cancel();
	void showProgress(const HelperProgress &progress);
	void driveFinished(const QString &drive, const HelperError &error);
	void finished(const HelperError &error);
	void eject();
	void log(const QString &text);

	QSettings mSettings;
	QTranslator mTranslator;
	QTranslator mQtTranslator;
	DeviceWatcher mWatcher;
	Helper mHelper;
	Job mJob;
	QStringList mLog;
	QPointer<LogDialog> mLogDialog;
	QPointer<QDialog> mQuestion;
	QThread *mAnalysis = nullptr;
	int mPercent = 0;
	// For a job with several drives, by their paths.
	QHash<QString, int> mPercents;
	QHash<QString, HelperError> mOutcomes;
	QVector<DeviceInfo> mDevices;
	// Last, so that it closes before everything it talks to.
	std::unique_ptr<MainWindow> mWindow;
};

} // namespace lifus
