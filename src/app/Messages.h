// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "gui/Backend.h"
#include "gui/ResultPage.h"

namespace lifus {

// Turns the codes of the helper into texts for the user.
QString stepName(const QString &id, const Job &job);
ResultInfo successMessage(const Job &job);
ResultInfo errorMessage(const Job &job, const HelperError &error, int percent);
// How one of several drives ended, in a line or two.
QString driveResult(const Job &job, const QString &drive, const HelperError &error, int percent);
// The outcomes and the progress in percent are looked up by the path of the drive.
ResultInfo severalMessage(const Job &job, const QHash<QString, HelperError> &outcomes, const QHash<QString, int> &percents);

} // namespace lifus
