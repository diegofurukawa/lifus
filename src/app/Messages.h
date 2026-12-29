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

} // namespace lifus
