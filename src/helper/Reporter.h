// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include <atomic>

namespace lifus {

// Ends the job. The window turns the code into a text for the user, the detail goes to the log.
struct JobError
{
	QString code;
	QString detail;
	QJsonObject values;
};

JobError makeError(const char *code, const QString &detail = {}, const QJsonObject &values = {});
// Picks the code that fits errno, for an operation on the drive.
JobError driveError(const QString &operation);

struct JobStep
{
	QString id;
	// Roughly the bytes to move, to share out the progress bar.
	double weight;
};

// Tells the window what happens, as one JSON object in each line of the standard output.
class Reporter
{
public:
	void setSteps(const QVector<JobStep> &steps);
	void begin(const QString &id);
	// The part of the current step that is done, from 0 to 1.
	// The bytes are shown if they are known.
	void progress(double fraction, const QString &detail = {}, quint64 done = 0, quint64 total = 0);
	void addBytes(quint64 bytes) { mBytes += bytes; }
	void log(const QString &text);
	void fail(const JobError &error);
	void finish(const QJsonObject &values = {});

	void cancel() { mCancelled = true; }
	bool isCancelled() const { return mCancelled; }
	void checkCancelled() const;

	static void send(const QJsonObject &object);

private:

	QVector<JobStep> mSteps;
	int mCurrent = -1;
	QElapsedTimer mSinceReport;
	QElapsedTimer mSinceSpeed;
	quint64 mBytes = 0;
	quint64 mBytesAtSpeed = 0;
	double mSpeed = 0;
	std::atomic<bool> mCancelled {false};
};

} // namespace lifus
