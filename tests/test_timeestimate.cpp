// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Format.h"
#include "core/TimeEstimate.h"

#include <QtTest>

#include <cmath>
#include <functional>

using namespace lifus;

// Plays jobs with a drive of a certain speed and compares the estimate with the time that was really left.
class TestTimeEstimate : public QObject
{
	Q_OBJECT
private:
	struct Step
	{
		QString id;
		double bytes;
		// Bytes per second, after this many seconds of the step.
		std::function<double(double)> speed;
	};
	struct Point
	{
		double time;
		QString step;
		int estimate;
	};
	static Job windowsJob()
	{
		Job job;
		job.image.kind = SourceKind::Windows;
		job.image.size = 5900 * MB;
		job.device.size = 16 * GB;
		return job;
	}
	static std::function<double(double)> steady(double megabytes)
	{
		return [megabytes](double) { return megabytes * MB; };
	}
	static QVector<Step> windowsSteps(const std::function<double(double)> &write, double read)
	{
		return {{"prepare", 0, {}}, {"collect", 5900.0 * MB, steady(170)}, {"customize", 0, {}}, {"copy", 5900.0 * MB, write},
			{"verify", 5900.0 * MB, steady(read)}};
	}
	static QVector<Point> play(TimeEstimate &estimate, const QVector<Step> &steps, bool tellsTotal = true)
	{
		QStringList names;
		for (const auto &step : steps)
			names.append(step.id);
		estimate.setSteps(names);
		QVector<Point> points;
		double time = 0;
		for (auto i = 0; i < steps.size(); ++i) {
			const auto &step = steps[i];
			points.append({time, step.id, estimate.update(qint64(time * 1000), i, 0, 0, 0)});
			if (step.bytes == 0) {
				time += 5;
				continue;
			}
			double moved = 0;
			for (double inStep = 0; moved < step.bytes; inStep += 0.5) {
				moved = qMin(step.bytes, moved + step.speed(inStep) * 0.5);
				time += 0.5;
				points.append({time, step.id, estimate.update(qint64(time * 1000), i, moved / step.bytes, quint64(moved), tellsTotal ? quint64(step.bytes) : 0)});
			}
		}
		return points;
	}
	// The largest estimate compared to the truth, while there is more than a minute left.
	static double worst(const QVector<Point> &points, double after, bool high)
	{
		double result = 1;
		const auto end = points.last().time;
		for (const auto &point : points) {
			if (point.time < after || end - point.time < 60)
				continue;
			const auto ratio = point.estimate / (end - point.time);
			result = high ? qMax(result, ratio) : qMin(result, ratio);
		}
		return result;
	}

private slots:
	// The case from a real drive: about 100 seconds with 1.4 MB per second, then 9.
	void slowBeginning()
	{
		const auto write = [](double time) { return (time < 100 ? 1.4 : 9) * MB; };
		TimeEstimate first(windowsJob(), windowsJob().device, {});
		auto points = play(first, windowsSteps(write, 20));
		qInfo() << "first job: high" << worst(points, 0, true) << "low" << worst(points, 0, false);
		QVERIFY(worst(points, 0, true) < 1.6);
		QVERIFY(worst(points, 0, false) > 0.6);

		TimeEstimate again(windowsJob(), windowsJob().device, first.measured());
		points = play(again, windowsSteps(write, 20));
		qInfo() << "second job: high" << worst(points, 0, true) << "low" << worst(points, 0, false);
		QVERIFY(worst(points, 0, true) < 1.6);
		QVERIFY(worst(points, 0, false) > 0.75);
	}
	// How fast a new drive reads shows only at the end, so these two are about writing.
	void slowDriveIsTold()
	{
		TimeEstimate estimate(windowsJob(), windowsJob().device, {0, 15.0 * MB});
		const auto points = play(estimate, windowsSteps(steady(2), 15));
		QVERIFY(worst(points, 600, false) > 0.85);
		QVERIFY(worst(points, 0, true) < 1.1);
	}
	void fastDriveIsTold()
	{
		TimeEstimate estimate(windowsJob(), windowsJob().device, {0, 120.0 * MB});
		const auto points = play(estimate, windowsSteps(steady(60), 120));
		QVERIFY(worst(points, 75, true) < 1.6);
	}
	void newDriveReadsAtAnotherSpeed()
	{
		TimeEstimate estimate(windowsJob(), windowsJob().device, {});
		const auto points = play(estimate, windowsSteps(steady(9), 15));
		const auto end = points.last().time;
		auto checked = 0;
		for (const auto &point : points) {
			// A minute later it is known.
			if (point.step == "verify" && point.time > end - 5900 / 15 + 60 && ++checked)
				QVERIFY(qAbs(point.estimate - (end - point.time)) < 60);
		}
		QVERIFY(checked > 0);
	}
	void noticesSlowerPort()
	{
		// The drive is in a slower port now.
		TimeEstimate estimate(windowsJob(), windowsJob().device, {40.0 * MB, 20.0 * MB});
		const auto points = play(estimate, windowsSteps(steady(4), 20));
		QVERIFY(worst(points, 900, false) > 0.85);
	}
	void knownDriveIsRightFromTheStart()
	{
		TimeEstimate estimate(windowsJob(), windowsJob().device, {9.0 * MB, 20.0 * MB});
		const auto points = play(estimate, windowsSteps(steady(9), 20));
		QVERIFY(worst(points, 0, true) < 1.1);
		QVERIFY(worst(points, 0, false) > 0.9);
	}
	void doesNotJump()
	{
		const auto write = [](double time) { return (std::fmod(time, 20) < 5 ? 0.5 : 12) * MB; };
		TimeEstimate estimate(windowsJob(), windowsJob().device, {9.0 * MB, 20.0 * MB});
		const auto points = play(estimate, windowsSteps(write, 20));
		for (auto i = 1; i < points.size(); ++i)
			QVERIFY(points[i].estimate - points[i - 1].estimate <= 10);
	}
	// A compressed image does not tell its size, so it follows from what was written.
	void unknownSize()
	{
		auto job = windowsJob();
		job.image.kind = SourceKind::Raw;
		job.image.size = 2000 * MB;
		TimeEstimate estimate(job, job.device, {9.0 * MB, 20.0 * MB});
		const auto points = play(estimate, {{"prepare", 0, {}}, {"write", 5900.0 * MB, steady(9)}, {"verify", 5900.0 * MB, steady(20)}}, false);
		QVERIFY(worst(points, 90, true) < 1.1);
		QVERIFY(worst(points, 90, false) > 0.9);
	}
	void badBlocks()
	{
		auto job = windowsJob();
		job.options.badBlockPasses = 1;
		TimeEstimate estimate(job, job.device, {10.0 * MB, 20.0 * MB});
		estimate.setSteps({"prepare", "badblocks"});
		// 1600 seconds to write and 800 to read.
		QVERIFY(qAbs(estimate.update(0, 1, 0, 0, 0) - 2400) < 5);
		TimeEstimate reading(job, job.device, {10.0 * MB, 20.0 * MB});
		reading.setSteps({"prepare", "badblocks"});
		QVERIFY(qAbs(reading.update(0, 1, 0.75, 24 * GB, 0) - 400) < 5);
	}
	void remembersOnlyWhatWasMeasured()
	{
		TimeEstimate estimate(windowsJob(), windowsJob().device, {});
		QCOMPARE(estimate.measured().write, 0.0);
		play(estimate, windowsSteps(steady(9), 20));
		QVERIFY(qAbs(estimate.measured().write / MB - 9) < 0.1);
		QVERIFY(qAbs(estimate.measured().read / MB - 20) < 0.2);
	}
	void withoutSteps()
	{
		TimeEstimate estimate;
		QCOMPARE(estimate.update(0, 0, 0, 0, 0), -1);
	}
};

QTEST_GUILESS_MAIN(TestTimeEstimate)
#include "test_timeestimate.moc"
