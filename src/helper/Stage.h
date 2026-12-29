// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/Raw.h"
#include "helper/System.h"

#include <memory>

namespace lifus {

// A partition that is put together on the disk of this PC and then written to the drive from start to end.
// Cheap drives are many times slower when files and file system data are written here and there.
class Stage
{
public:
	// Returns nothing if this PC has no room for the data, also of the other jobs that run at the same time.
	static std::unique_ptr<Stage> create(Reporter &reporter, quint64 partitionSize, quint64 dataSize, quint32 sectorSize,
		int simultaneous = 1);

	// Stands in for the partition.
	QString path() const { return mDevice->path(); }
	// Everything has to be unmounted before. The partition starts at the offset.
	void write(Target &target, quint64 offset, bool verify, Reporter &reporter);

private:
	Stage() = default;

	Descriptor mFile;
	std::unique_ptr<LoopDevice> mDevice;
	quint64 mSize = 0;
};

} // namespace lifus
