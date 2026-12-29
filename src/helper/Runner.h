// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"
#include "helper/Reporter.h"

namespace lifus {

// Does what the job asks for. Throws a JobError if it fails or is cancelled.
void runJob(const Job &job, Reporter &reporter);

} // namespace lifus
