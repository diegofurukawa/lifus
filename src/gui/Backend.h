// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVector>

namespace lifus {

// Keeps the list of drives up to date without waking up any disk.
class DeviceWatcher : public QObject
{
	Q_OBJECT
public:
	explicit DeviceWatcher(QObject *parent = nullptr);
	void start();
	void setHardDrivesVisible(bool visible);
	// The drive with this file is never offered.
	void setImage(const QString &path);
	// Stops while a job runs, because the drive comes and goes then.
	void setPaused(bool paused);

signals:
	void changed(const QVector<lifus::DeviceInfo> &devices);
	void log(const QString &text);

private:
	void check();
	void list();
	void finished(int code);

	QTimer mTimer;
	QTimer mAgain;
	QProcess mLsblk;
	QByteArray mState;
	QString mImage;
	QString mLastLog;
	bool mHardDrives = false;
};

struct HelperProgress
{
	QStringList steps;
	int step = 0;
	qreal value = 0;
	QString detail;
	quint64 speed = 0;
	int secondsLeft = -1;
	// Of the current step, 0 if unknown.
	quint64 done = 0;
	quint64 total = 0;
};

struct HelperError
{
	// Empty if the job succeeded.
	QString code;
	QString detail;
	QJsonObject values;
};

// Runs the part of the program that needs administrator rights and asks for the password through polkit.
class Helper : public QObject
{
	Q_OBJECT
public:
	explicit Helper(QObject *parent = nullptr);
	~Helper() override;
	void run(const Job &job);
	void cancel();
	bool isRunning() const { return mProcess.state() != QProcess::NotRunning; }

signals:
	void progress(const lifus::HelperProgress &progress);
	void finished(const lifus::HelperError &error);
	void log(const QString &text);

private:
	void readReports();
	void ended();
	int estimate(int step, qreal value);

	QProcess mProcess;
	QByteArray mBuffer;
	QByteArray mErrors;
	QStringList mSteps;
	HelperError mResult;
	bool mStarted = false;
	bool mDone = false;
	bool mCancelled = false;
	QElapsedTimer mClock;
	// The recent progress of the current step.
	QVector<QPair<qint64, qreal>> mHistory;
	int mStep = -1;
};

} // namespace lifus
