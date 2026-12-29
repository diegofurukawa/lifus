// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "helper/Reporter.h"

#include <QStringList>

#include <hivex.h>

namespace lifus {

// Changes a file of the Windows registry while Windows is not running.
class Registry
{
public:
	explicit Registry(const QString &path);
	~Registry();
	Registry(const Registry &) = delete;
	Registry &operator=(const Registry &) = delete;

	// Creates the parts of the path that are missing.
	hive_node_h key(const QStringList &path);
	// 0 if there is no such key.
	hive_node_h find(const QStringList &path);
	QStringList children(hive_node_h node);
	void remove(hive_node_h node);

	void setNumber(hive_node_h node, const QString &name, quint32 value);
	void setText(hive_node_h node, const QString &name, const QString &value);
	void setTexts(hive_node_h node, const QString &name, const QStringList &values);
	void setBytes(hive_node_h node, const QString &name, const QByteArray &value);
	void save();

private:
	void set(hive_node_h node, const QString &name, hive_type type, QByteArray value);
	[[noreturn]] void fail(const QString &operation);

	QString mPath;
	hive_h *mHive;
};

} // namespace lifus
