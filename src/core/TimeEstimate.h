// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"

#include <QStringList>
#include <QVector>

namespace lifus {

// In bytes per second, 0 if unknown.
struct DriveSpeed
{
	double write = 0;
	double read = 0;
};

// Tells how long a job still takes. Every step has its own time, because the disk of the PC, writing to the drive and
// reading from it differ a lot in speed. The sum is what is left.
class TimeEstimate
{
public:
	TimeEstimate() = default;
	// The known speed comes from an earlier job with the same drive.
	TimeEstimate(const Job &job, const DeviceInfo &device, const DriveSpeed &known);
	// The steps may be told again if they change.
	void setSteps(const QStringList &steps);
	// The time is counted from any moment, in milliseconds. The fraction is the part of the step that is done.
	// Moved are the bytes since the step began, and total is its size, 0 if unknown. Returns seconds.
	int update(qint64 time, int step, double fraction, quint64 moved, quint64 total);
	// The latest speed without the slow beginning, 0 for what was not measured long enough.
	DriveSpeed measured() const;

private:
	enum Kind { Local, Write, Read, Fixed };
	// Searching for bad blocks writes and reads in turns, the other steps have one part.
	struct Part
	{
		Kind kind;
		double bytes;
		double seconds;
	};
	struct Speed
	{
		double expected = 0;
		// How many seconds of measuring the expectation is worth if the drive seems slower.
		double trust = 0;
		// What was measured, where the past counts less and less.
		double recentBytes = 0;
		double recentTime = 0;
		// How long it was measured in all.
		double time = 0;

		void add(double newBytes, double seconds);
		double value() const;
	};
	QVector<Part> parts(const QString &step) const;
	double speedOf(Kind kind) const;

	QStringList mNames;
	QVector<QVector<Part>> mSteps;
	Speed mSpeeds[3];
	double mImageSize = 0;
	double mUnpackedSize = 0;
	double mDeviceSize = 0;
	int mPasses = 0;
	bool mToGo = false;

	int mStep = -1;
	qint64 mStepStart = 0;
	qint64 mLastTime = 0;
	quint64 mLastMoved = 0;
	double mShown = -1;
};

} // namespace lifus
