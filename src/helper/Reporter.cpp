// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Reporter.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <cerrno>
#include <cstring>
#include <unistd.h>

namespace lifus {

JobError makeError(const char *code, const QString &detail, const QJsonObject &values)
{
	return {QString::fromLatin1(code), detail, values};
}

JobError driveError(const QString &operation)
{
	const auto number = errno;
	const auto detail = operation + QStringLiteral(": ") + QString::fromLocal8Bit(strerror(number));
	switch (number) {
	case ENODEV:
	case ENXIO:
	case ENOMEDIUM: return makeError("unplugged", detail);
	case ENOSPC: return makeError("space", detail);
	case EROFS:
	case EPERM:
	case EACCES: return makeError("read-only", detail);
	case EBUSY: return makeError("busy", detail);
	default: return makeError("drive", detail);
	}
}

void Reporter::send(const QJsonObject &object)
{
	const auto line = QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
	for (qint64 done = 0; done < line.size();) {
		const auto count = ::write(STDOUT_FILENO, line.constData() + done, size_t(line.size() - done));
		if (count <= 0)
			return;
		done += count;
	}
}

void Reporter::setSteps(const QVector<JobStep> &steps)
{
	mSteps = steps;
	QJsonArray ids;
	for (const auto &step : steps)
		ids.append(step.id);
	send({{"event", "steps"}, {"steps", ids}});
}

void Reporter::begin(const QString &id)
{
	for (auto i = 0; i < mSteps.size(); ++i) {
		if (mSteps[i].id == id)
			mCurrent = i;
	}
	mSpeed = 0;
	mBytes = mBytesAtSpeed = 0;
	mSinceSpeed.start();
	mSinceReport.invalidate();
	log(QStringLiteral("Step: ") + id);
	progress(0);
}

void Reporter::progress(double fraction, const QString &detail, quint64 done, quint64 total)
{
	if (mSinceReport.isValid() && mSinceReport.elapsed() < 150)
		return;
	mSinceReport.start();
	if (mSinceSpeed.elapsed() >= 1000) {
		const auto speed = double(mBytes - mBytesAtSpeed) * 1000 / double(mSinceSpeed.restart());
		mSpeed = mSpeed == 0 ? speed : mSpeed * 0.7 + speed * 0.3;
		mBytesAtSpeed = mBytes;
	}
	double finished = 0;
	double all = 0;
	for (auto i = 0; i < mSteps.size(); ++i) {
		all += mSteps[i].weight;
		if (i < mCurrent)
			finished += mSteps[i].weight;
		else if (i == mCurrent)
			finished += mSteps[i].weight * qBound(0.0, fraction, 1.0);
	}
	send({{"event", "progress"}, {"step", mCurrent}, {"value", all > 0 ? finished / all : 0}, {"detail", detail}, {"speed", mSpeed},
		{"fraction", qBound(0.0, fraction, 1.0)}, {"moved", double(mBytes)}, {"done", double(done)}, {"total", double(total)}});
}

void Reporter::log(const QString &text)
{
	send({{"event", "log"}, {"text", text}});
}

void Reporter::fail(const JobError &error)
{
	send({{"event", "error"}, {"code", error.code}, {"detail", error.detail}, {"values", error.values}});
}

void Reporter::finish(const QJsonObject &values)
{
	send({{"event", "done"}, {"values", values}});
}

void Reporter::checkCancelled() const
{
	if (mCancelled)
		throw makeError("cancelled");
}

} // namespace lifus
