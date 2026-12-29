// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Registry.h"

#include <QFile>
#include <QtEndian>

#include <cerrno>
#include <cstring>

namespace lifus {

namespace {

QByteArray utf16(const QString &text)
{
	QByteArray result;
	for (const auto character : text) {
		result.append(char(character.unicode() & 0xff));
		result.append(char(character.unicode() >> 8));
	}
	return result + QByteArray(2, '\0');
}

} // namespace

Registry::Registry(const QString &path) :
	mPath(path),
	mHive(hivex_open(QFile::encodeName(path).constData(), HIVEX_OPEN_WRITE))
{
	if (!mHive)
		fail(QStringLiteral("open"));
}

Registry::~Registry()
{
	if (mHive)
		hivex_close(mHive);
}

void Registry::fail(const QString &operation)
{
	throw makeError("registry", QStringLiteral("%1: %2: %3").arg(mPath, operation, QString::fromLocal8Bit(strerror(errno))));
}

hive_node_h Registry::find(const QStringList &path)
{
	auto node = hivex_root(mHive);
	for (const auto &name : path) {
		node = hivex_node_get_child(mHive, node, name.toUtf8().constData());
		if (node == 0)
			return 0;
	}
	return node;
}

hive_node_h Registry::key(const QStringList &path)
{
	auto node = hivex_root(mHive);
	for (const auto &name : path) {
		auto child = hivex_node_get_child(mHive, node, name.toUtf8().constData());
		if (child == 0)
			child = hivex_node_add_child(mHive, node, name.toUtf8().constData());
		if (child == 0)
			fail(QStringLiteral("create ") + path.join(QLatin1Char('\\')));
		node = child;
	}
	return node;
}

QStringList Registry::children(hive_node_h node)
{
	QStringList result;
	const auto nodes = hivex_node_children(mHive, node);
	for (auto child = nodes; child && *child; ++child) {
		const auto name = hivex_node_name(mHive, *child);
		result.append(QString::fromUtf8(name));
		free(name);
	}
	free(nodes);
	return result;
}

void Registry::remove(hive_node_h node)
{
	if (node != 0 && hivex_node_delete_child(mHive, node) != 0)
		fail(QStringLiteral("remove"));
}

void Registry::set(hive_node_h node, const QString &name, hive_type type, QByteArray value)
{
	auto key = name.toUtf8();
	const hive_set_value change = {key.data(), type, size_t(value.size()), value.data()};
	if (hivex_node_set_value(mHive, node, &change, 0) != 0)
		fail(QStringLiteral("change ") + name);
}

void Registry::setNumber(hive_node_h node, const QString &name, quint32 value)
{
	QByteArray data(4, '\0');
	qToLittleEndian(value, data.data());
	set(node, name, hive_t_REG_DWORD, data);
}

void Registry::setText(hive_node_h node, const QString &name, const QString &value)
{
	set(node, name, hive_t_REG_SZ, utf16(value));
}

void Registry::setTexts(hive_node_h node, const QString &name, const QStringList &values)
{
	QByteArray data;
	for (const auto &value : values)
		data += utf16(value);
	set(node, name, hive_t_REG_MULTI_SZ, data + QByteArray(2, '\0'));
}

void Registry::setBytes(hive_node_h node, const QString &name, const QByteArray &value)
{
	set(node, name, hive_t_REG_BINARY, value);
}

void Registry::save()
{
	if (hivex_commit(mHive, nullptr, 0) != 0)
		fail(QStringLiteral("save"));
}

} // namespace lifus
