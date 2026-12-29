// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Paths.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QStandardPaths>

namespace lifus {

QString findTool(const QString &name)
{
	const auto here = QCoreApplication::applicationDirPath();
	const QStringList bundled = {here + QStringLiteral("/tools"), here + QStringLiteral("/../lib/lifus/tools")};
	const auto own = QStandardPaths::findExecutable(name, bundled);
	if (!own.isEmpty())
		return QFileInfo(own).canonicalFilePath();
	// The path of the user is not used, because the helper runs these programs as root.
	return QStandardPaths::findExecutable(name, {QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin"),
		QStringLiteral("/sbin"), QStringLiteral("/bin")});
}

} // namespace lifus
