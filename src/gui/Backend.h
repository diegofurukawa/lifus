// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "core/TimeEstimate.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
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
	// The path, if the job has several drives.
	QString drive;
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
	// One of several drives has ended.
	void driveFinished(const QString &drive, const lifus::HelperError &error);
	// The error is about the whole job. It is empty if every drive of several told its own result.
	void finished(const lifus::HelperError &error);
	void log(const QString &text);

private:
	void readReports();
	void ended();
	// What is known about a drive. A job for a single one has no name for it.
	struct Drive
	{
		DeviceInfo device;
		QStringList steps;
		TimeEstimate estimate;
		bool ended = false;
	};
	// How fast a drive was the last time, which makes the first estimate good.
	static QString speedKey(const DeviceInfo &device);
	static DriveSpeed knownSpeed(const DeviceInfo &device);
	void rememberSpeeds() const;

	QProcess mProcess;
	QByteArray mBuffer;
	QByteArray mErrors;
	HelperError mResult;
	bool mStarted = false;
	bool mDone = false;
	bool mCancelled = false;
	QElapsedTimer mClock;
	QStringList mExpected;
	QHash<QString, Drive> mDrives;
};

} // namespace lifus
