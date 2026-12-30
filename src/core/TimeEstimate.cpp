// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/TimeEstimate.h"

#include "core/Format.h"

#include <cmath>

namespace lifus {

namespace {

// Ordinary drives. The first job with a drive starts with these.
const double UsualWrite = 10 * MB;
const double UsualRead = 25 * MB;
const double UsualLocal = 100 * MB;
// After this many seconds a measurement counts about a third.
const double Memory = 180;
// The expected speed counts like a measurement of this many seconds.
const double Trust = 15;
// Many drives write very slowly at the beginning, which says little about the rest.
const double TrustIfWritingSlower = 120;
const double TrustIfKnown = 300;
// The shown time follows a new estimate within about this many seconds, so that it does not jump.
const double Smoothing = 8;
// A shorter measurement is not worth remembering.
const double LeastMeasured = 20;

} // namespace

void TimeEstimate::Speed::add(double newBytes, double seconds)
{
	const auto keep = std::exp(-seconds / Memory);
	recentBytes = recentBytes * keep + newBytes;
	recentTime = recentTime * keep + seconds;
	time += seconds;
}

double TimeEstimate::Speed::value() const
{
	if (recentTime <= 0)
		return expected;
	const auto worth = (recentBytes / recentTime < expected ? trust : Trust) * std::exp(-time / Memory);
	return (recentBytes + expected * worth) / (recentTime + worth);
}

TimeEstimate::TimeEstimate(const Job &job, const DeviceInfo &device, const DriveSpeed &known) :
	mImageSize(double(job.image.size - qMin(job.image.size, job.image.unusedSize))),
	mUnpackedSize(double(job.image.size) * 2),
	mDeviceSize(double(device.size)),
	mPasses(qBound(0, job.options.badBlockPasses, 4)),
	mToGo(job.image.kind == SourceKind::Windows && job.options.mode == WriteMode::WindowsToGo)
{
	for (const auto &edition : job.image.windowsEditions) {
		if (edition.index == job.options.windows.editionIndex && edition.size > 0)
			mUnpackedSize = double(edition.size);
	}
	mSpeeds[Local].trust = mSpeeds[Read].trust = Trust;
	mSpeeds[Write].trust = known.write > 0 ? TrustIfKnown : TrustIfWritingSlower;
	mSpeeds[Local].expected = UsualLocal;
	mSpeeds[Write].expected = known.write > 0 ? known.write : UsualWrite;
	mSpeeds[Read].expected = known.read > 0 ? known.read : UsualRead;
}

QVector<TimeEstimate::Part> TimeEstimate::parts(const QString &step) const
{
	const auto files = mToGo ? mUnpackedSize : mImageSize;
	if (step == QLatin1String("collect"))
		return {{Local, files, 0}};
	if (step == QLatin1String("copy") || step == QLatin1String("write"))
		return {{Write, files, 0}};
	if (step == QLatin1String("verify"))
		return {{Read, files, 0}};
	if (step == QLatin1String("save"))
		return {{Read, mDeviceSize, 0}};
	if (step == QLatin1String("badblocks")) {
		QVector<Part> result;
		for (auto pass = 0; pass < mPasses; ++pass)
			result += {{Write, mDeviceSize, 0}, {Read, mDeviceSize, 0}};
		return result;
	}
	return {{Fixed, 0, step == QLatin1String("prepare") ? 5.0 : 10.0}};
}

void TimeEstimate::setSteps(const QStringList &steps)
{
	mNames = steps;
	mSteps.clear();
	for (const auto &step : steps)
		mSteps.append(parts(step));
	mStep = -1;
}

double TimeEstimate::speedOf(Kind kind) const
{
	const auto speed = mSpeeds[kind].value();
	// Drives read at least as fast as they write.
	return qMax(kind == Read && mSpeeds[Read].time <= 0 ? qMax(speed, mSpeeds[Write].value()) : speed, 1.0);
}

int TimeEstimate::update(qint64 time, int step, double fraction, quint64 moved, quint64 total)
{
	if (step < 0 || step >= mSteps.size() || mSteps[step].isEmpty())
		return -1;
	fraction = qBound(0.0, fraction, 1.0);
	const auto passed = mShown < 0 ? 0 : double(time - mLastTime) / 1000;
	if (step != mStep) {
		mStep = step;
		mStepStart = mLastTime = time;
		mLastMoved = 0;
	}
	auto &current = mSteps[step];
	const auto position = fraction * current.size();
	const auto index = qMin(int(position), int(current.size()) - 1);

	// The real size replaces the guess, also for the steps that handle the same data again.
	const auto real = total > 0 ? double(total) : fraction > 0.02 && moved > 0 ? double(moved) / fraction : 0;
	if (real > 0 && current.size() == 1 && current[0].kind != Fixed) {
		for (auto i = step; i < mSteps.size(); ++i) {
			if (mSteps[i].size() == 1 && mSteps[i][0].kind != Fixed)
				mSteps[i][0].bytes = real;
		}
	}
	const auto kind = current[index].kind;
	const auto measured = double(time - mLastTime) / 1000;
	if (kind != Fixed && measured > 0 && moved >= mLastMoved)
		mSpeeds[kind].add(double(moved - mLastMoved), measured);
	mLastTime = time;
	mLastMoved = moved;

	double left = 0;
	for (auto i = step; i < mSteps.size(); ++i) {
		for (auto j = i == step ? index : 0; j < mSteps[i].size(); ++j) {
			const auto &part = mSteps[i][j];
			const auto isCurrent = i == step && j == index;
			if (part.kind == Fixed)
				left += isCurrent ? qMax(0.0, part.seconds - double(time - mStepStart) / 1000) : part.seconds;
			else
				left += part.bytes * (isCurrent ? 1 - (position - index) : 1) / speedOf(part.kind);
		}
	}
	if (mShown < 0) {
		mShown = left;
	} else {
		mShown = qMax(0.0, mShown - passed);
		mShown += (left - mShown) * (1 - std::exp(-passed / Smoothing));
	}
	return int(std::lround(mShown));
}

DriveSpeed TimeEstimate::measured() const
{
	const auto latest = [](const Speed &speed) { return speed.time >= LeastMeasured ? speed.recentBytes / speed.recentTime : 0; };
	return {latest(mSpeeds[Write]), latest(mSpeeds[Read])};
}

} // namespace lifus
