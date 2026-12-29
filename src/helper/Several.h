// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Job.h"

#include <atomic>

namespace lifus {

// Starts this program once for every drive of the job, so that the failure of one drive does not touch the others.
// Their reports are passed on with the path of the drive in "drive".
class Several
{
public:
	// Returns whether all of them succeeded.
	bool run(const Job &job);
	// May be called from another thread at any time.
	void cancel() { mCancelled = true; }

private:
	std::atomic<bool> mCancelled {false};
};

} // namespace lifus
