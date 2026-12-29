// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace lifus {

// The full path of an external program. The AppImage brings its own copies, which come first.
QString findTool(const QString &name);

} // namespace lifus
