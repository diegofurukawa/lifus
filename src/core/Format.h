// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"

namespace lifus {

// Decimal units, the ones printed on the drives.
QString humanSize(quint64 bytes, int decimals = 1);
QString fileSystemName(FileSystem fileSystem);

constexpr quint64 MB = 1000ull * 1000;
constexpr quint64 GB = 1000ull * MB;
constexpr quint64 MiB = 1024ull * 1024;

} // namespace lifus
