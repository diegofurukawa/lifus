// SPDX-License-Identifier: GPL-3.0-or-later
// Follows ECMA-167 and the OSTA UDF 1.02 specification.
#include "core/Udf.h"

#include <QtEndian>

namespace lifus {

namespace {

const quint64 BlockSize = 2048;
const quint64 MaxFolderSize = 64 * 1024 * 1024;
const int MaxDepth = 32;
const int MaxEntries = 200000;

// Reads numbers without leaving the data, whatever a damaged image says.
template <typename T> T number(const QByteArray &data, qint64 offset)
{
	return offset >= 0 && offset + qint64(sizeof(T)) <= data.size() ? qFromLittleEndian<T>(data.constData() + offset) : T(0);
}

QString decodeName(const QByteArray &data)
{
	if (data.isEmpty())
		return {};
	if (data[0] == 16) {
		QString result;
		for (auto i = 1; i + 1 < data.size(); i += 2)
			result.append(QChar(ushort(uchar(data[i]) << 8 | uchar(data[i + 1]))));
		return result;
	}
	return QString::fromLatin1(data.mid(1));
}

} // namespace

QByteArray Udf::block(quint64 number, quint64 count)
{
	return mFile.seek(qint64(number * BlockSize)) ? mFile.read(qint64(count * BlockSize)) : QByteArray();
}

quint64 Udf::position(quint32 blockInPartition) const
{
	return (mPartitionStart + blockInPartition) * BlockSize;
}

bool Udf::read()
{
	auto recognized = false;
	for (quint64 i = 16; i < 24; ++i)
		recognized = recognized || block(i).mid(1, 4) == "NSR0";
	const auto anchor = block(256);
	if (!recognized || number<quint16>(anchor, 0) != 2)
		return false;

	const auto length = qMin<quint32>(number<quint32>(anchor, 16) / BlockSize, 64);
	const auto start = number<quint32>(anchor, 20);
	QByteArray volume;
	for (quint32 i = 0; i < length; ++i) {
		const auto descriptor = block(start + i);
		const auto tag = number<quint16>(descriptor, 0);
		if (tag == 5)
			mPartitionStart = number<quint32>(descriptor, 188);
		else if (tag == 6)
			volume = descriptor;
		else if (tag == 8)
			break;
	}
	// One plain partition is all that images for installation use.
	if (volume.isEmpty() || mPartitionStart == 0 || number<quint32>(volume, 212) != BlockSize || number<quint32>(volume, 268) != 1
			|| volume[440] != 1)
		return false;
	const auto labelSize = qBound(0, int(uchar(volume[84 + 127])), 127);
	mLabel = decodeName(volume.mid(84, labelSize)).trimmed();

	const auto fileSet = block(mPartitionStart + number<quint32>(volume, 252));
	Node root;
	if (number<quint16>(fileSet, 0) != 256 || !readNode(number<quint32>(fileSet, 404), root) || !root.isFolder)
		return false;
	readFolder(root, {}, 0);
	return !mEntries.isEmpty();
}

bool Udf::readNode(quint32 blockInPartition, Node &node)
{
	const auto entry = block(mPartitionStart + blockInPartition);
	const auto tag = number<quint16>(entry, 0);
	if (tag != 261 && tag != 266)
		return false;
	node.isFolder = entry[27] == 4;
	node.size = number<quint64>(entry, 56);
	const auto header = tag == 261 ? 168 : 208;
	const auto attributes = number<quint32>(entry, header);
	const auto length = number<quint32>(entry, header + 4);
	const quint64 first = quint64(header) + 8 + attributes;
	if (first + length > BlockSize)
		return false;

	const auto kind = number<quint16>(entry, 34) & 7;
	if (kind == 3) {
		node.extents.append({position(blockInPartition) + first, node.size});
		return node.size <= length;
	}
	if (kind > 1)
		return false;
	const auto step = kind == 0 ? 8 : 16;
	auto left = node.size;
	for (auto offset = first; offset + quint64(step) <= first + length && left > 0; offset += quint64(step)) {
		const auto raw = number<quint32>(entry, qint64(offset));
		const quint64 size = qMin<quint64>(raw & 0x3fffffff, left);
		if (raw >> 30 != 0)
			return false;
		if (size == 0)
			break;
		const auto at = position(number<quint32>(entry, qint64(offset) + 4));
		if (!node.extents.isEmpty() && node.extents.last().offset + node.extents.last().size == at)
			node.extents.last().size += size;
		else
			node.extents.append({at, size});
		left -= size;
	}
	return left == 0;
}

QByteArray Udf::readData(const Node &node, quint64 maximum)
{
	QByteArray result;
	if (node.size > maximum)
		return result;
	for (const auto &extent : node.extents) {
		if (!mFile.seek(qint64(extent.offset)))
			return {};
		result += mFile.read(qint64(extent.size));
	}
	return result;
}

void Udf::readFolder(const Node &node, const QString &path, int depth)
{
	const auto data = readData(node, MaxFolderSize);
	qint64 offset = 0;
	while (offset + 38 <= data.size() && number<quint16>(data, offset) == 257 && mEntries.size() < MaxEntries) {
		const auto flags = uchar(data[offset + 18]);
		const auto nameSize = uchar(data[offset + 19]);
		const auto useSize = number<quint16>(data, offset + 36);
		const auto name = decodeName(data.mid(offset + 38 + useSize, nameSize));
		const auto target = number<quint32>(data, offset + 24);
		offset += (38 + useSize + nameSize + 3) / 4 * 4;
		// Skips deleted files and the link to the parent folder.
		if (flags & 0x0c || name.isEmpty())
			continue;
		Node child;
		if (!readNode(target, child))
			continue;
		const auto childPath = path.isEmpty() ? name : path + QLatin1Char('/') + name;
		mEntries.append({childPath, child.size, child.isFolder, child.extents.size() == 1 ? child.extents[0].offset : 0});
		if (child.isFolder && depth < MaxDepth)
			readFolder(child, childPath, depth + 1);
	}
}

} // namespace lifus
