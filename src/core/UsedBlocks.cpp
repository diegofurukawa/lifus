// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/UsedBlocks.h"

#include "core/Format.h"

#include <QByteArray>
#include <QtEndian>

#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>

namespace lifus {

namespace {

const quint64 Sector = 512;
// Shorter gaps are not worth it, and drives erase at least this much at once.
const quint64 Unit = MiB;

// Returns nothing unless all of it could be read.
QByteArray readAt(int file, quint64 offset, qint64 size)
{
	QByteArray result(size, '\0');
	return pread(file, result.data(), size_t(size), off_t(offset)) == size ? result : QByteArray();
}

template<typename Number>
Number number(const QByteArray &data, qint64 offset)
{
	return qFromLittleEndian<Number>(data.constData() + offset);
}

QVector<Extent> readGpt(int file)
{
	const auto header = readAt(file, Sector, Sector);
	if (!header.startsWith("EFI PART"))
		return {};
	const auto count = number<quint32>(header, 80);
	const auto size = number<quint32>(header, 84);
	const auto start = number<quint64>(header, 72);
	if (count > 1024 || size < 128 || size > 4096 || start > (quint64(1) << 40))
		return {};
	const auto table = readAt(file, start * Sector, qint64(count) * size);
	QVector<Extent> result;
	for (quint32 i = 0; i < count && !table.isEmpty(); ++i) {
		const auto entry = table.mid(qint64(i) * size, size);
		const auto first = number<quint64>(entry, 32);
		const auto last = number<quint64>(entry, 40);
		if (entry.left(16) != QByteArray(16, '\0') && first <= last && last < (quint64(1) << 40))
			result.append({first * Sector, (last - first + 1) * Sector});
	}
	return result;
}

QVector<Extent> readPartitions(int file)
{
	const auto sector = readAt(file, 0, Sector);
	if (!sector.endsWith("\x55\xaa"))
		return {};
	QVector<Extent> result;
	for (auto i = 0; i < 4; ++i) {
		const auto entry = 446 + i * 16;
		const auto type = quint8(sector[entry + 4]);
		if (type == 0xee)
			return readGpt(file);
		if (type != 0)
			result.append({number<quint32>(sector, entry + 8) * Sector, number<quint32>(sector, entry + 12) * Sector});
	}
	return result;
}

// Adds the free space of an ext file system. Adds nothing if there is any doubt about it.
void findFree(int file, const Extent &partition, quint64 imageSize, QVector<Extent> &result)
{
	const auto super = readAt(file, partition.start + 1024, 1024);
	if (super.isEmpty() || number<quint16>(super, 0x38) != 0xef53)
		return;
	const auto incompatible = number<quint32>(super, 0x60);
	const auto readOnly = number<quint32>(super, 0x64);
	// The others change where things are, or tell that the journal has to be played back first.
	const quint32 KnownIncompatible = 0x2 | 0x40 | 0x80 | 0x200 | 0x400 | 0x2000 | 0x4000 | 0x8000 | 0x10000 | 0x20000;
	const quint32 KnownReadOnly = 0x1 | 0x2 | 0x4 | 0x8 | 0x10 | 0x20 | 0x40 | 0x100 | 0x400 | 0x1000 | 0x2000 | 0x8000;
	const auto isClean = number<quint16>(super, 0x3a) == 1;
	const auto is64Bit = (incompatible & 0x80) != 0;
	if (!isClean || (incompatible & ~KnownIncompatible) != 0 || (readOnly & ~KnownReadOnly) != 0 || number<quint32>(super, 0x4c) > 1)
		return;
	const auto shift = number<quint32>(super, 0x18);
	const auto perGroup = quint64(number<quint32>(super, 0x20));
	const auto firstBlock = quint64(number<quint32>(super, 0x14));
	const auto blocks = number<quint32>(super, 0x04) | (is64Bit ? quint64(number<quint32>(super, 0x150)) << 32 : 0);
	const auto descriptorSize = is64Bit ? qint64(number<quint16>(super, 0xfe)) : 32;
	if (shift > 6)
		return;
	const auto blockSize = quint64(1024) << shift;
	if (perGroup == 0 || perGroup > blockSize * 8 || perGroup % 8 != 0 || firstBlock > 1 || blocks <= firstBlock
			|| blocks > partition.size / blockSize || descriptorSize < 32 || descriptorSize > 1024)
		return;
	const auto groups = (blocks - firstBlock + perGroup - 1) / perGroup;
	// More would be a file system of 128 TB.
	if (groups > 1024 * 1024)
		return;
	const auto table = readAt(file, partition.start + (firstBlock + 1) * blockSize, qint64(groups) * descriptorSize);
	if (table.isEmpty())
		return;

	const auto inodeSize = number<quint32>(super, 0x4c) == 0 ? 128 : quint64(number<quint16>(super, 0x58));
	const auto inodeBlocks = (number<quint32>(super, 0x28) * inodeSize + blockSize - 1) / blockSize;
	const auto place = [&](const QByteArray &entry, qint64 low, qint64 high) {
		return number<quint32>(entry, low) | (is64Bit && descriptorSize >= 64 ? quint64(number<quint32>(entry, high)) << 32 : 0);
	};
	// The groups that hold lists or inodes, which may belong to other groups.
	QVector<bool> holdsTables(int(groups), false);
	for (quint64 group = 0; group < groups; ++group) {
		const auto entry = table.mid(qint64(group) * descriptorSize, descriptorSize);
		const auto inodes = place(entry, 0x08, 0x28);
		for (const auto &tables : {Extent {place(entry, 0x00, 0x20), 1}, Extent {place(entry, 0x04, 0x24), 1}, Extent {inodes, qMax<quint64>(inodeBlocks, 1)}}) {
			if (tables.start < firstBlock || tables.start >= blocks || tables.size > blocks - tables.start)
				return;
			for (auto i = (tables.start - firstBlock) / perGroup; i <= (tables.end() - 1 - firstBlock) / perGroup; ++i)
				holdsTables[int(i)] = true;
		}
	}

	QVector<Extent> found;
	const auto addFree = [&](quint64 block) {
		const auto start = partition.start + block * blockSize;
		if (!found.isEmpty() && found.last().end() == start)
			found.last().size += blockSize;
		else
			found.append({start, blockSize});
	};
	for (quint64 group = 0; group < groups; ++group) {
		const auto entry = table.mid(qint64(group) * descriptorSize, descriptorSize);
		const auto hasHigh = is64Bit && descriptorSize >= 64;
		const auto start = firstBlock + group * perGroup;
		const auto count = qMin(perGroup, blocks - start);
		const auto free = number<quint16>(entry, 0x0c) | (hasHigh ? quint64(number<quint16>(entry, 0x2c)) << 16 : 0);
		if (number<quint16>(entry, 0x12) & 0x2) {
			// This group has no list of its blocks yet. All it can hold is a copy of the superblock and what follows it,
			// always at its start, and the tables above.
			for (auto i = count - qMin(free, count); !holdsTables[int(group)] && i < count; ++i)
				addFree(start + i);
			continue;
		}
		const auto bitmapBlock = place(entry, 0x00, 0x20);
		const auto bitmap = readAt(file, partition.start + bitmapBlock * blockSize, qint64(blockSize));
		if (bitmap.isEmpty())
			return;
		quint64 counted = 0;
		for (quint64 i = 0; i < count; ++i) {
			if ((quint8(bitmap[qint64(i / 8)]) >> (i % 8) & 1) == 0) {
				addFree(start + i);
				++counted;
			}
		}
		// A damaged file system must be copied as it is.
		if (counted != free)
			return;
	}
	for (const auto &gap : qAsConst(found)) {
		const auto start = (gap.start + Unit - 1) / Unit * Unit;
		const auto end = qMin(gap.end(), imageSize) / Unit * Unit;
		if (end > start)
			result.append({start, end - start});
	}
}

} // namespace

QVector<Extent> usedExtents(int image)
{
	struct stat info;
	if (fstat(image, &info) != 0 || info.st_size <= 0)
		return {};
	const auto size = quint64(info.st_size);
	auto partitions = readPartitions(image);
	std::sort(partitions.begin(), partitions.end(), [](const Extent &a, const Extent &b) { return a.start < b.start; });
	for (auto i = 1; i < partitions.size(); ++i) {
		// What is free in one of them may be in use by the other.
		if (partitions[i].start < partitions[i - 1].end())
			return {};
	}
	QVector<Extent> free;
	for (const auto &partition : qAsConst(partitions)) {
		// Cut off images lack a part of the file system.
		if (partition.start >= Sector && partition.end() <= size)
			findFree(image, partition, size, free);
	}
	if (free.isEmpty())
		return {};
	QVector<Extent> result;
	quint64 position = 0;
	for (const auto &gap : qAsConst(free)) {
		if (gap.start > position)
			result.append({position, gap.start - position});
		position = gap.end();
	}
	if (position < size)
		result.append({position, size - position});
	return result;
}

quint64 unusedSize(int image)
{
	const auto used = usedExtents(image);
	struct stat info;
	if (used.isEmpty() || fstat(image, &info) != 0)
		return 0;
	auto result = quint64(info.st_size);
	for (const auto &extent : used)
		result -= extent.size;
	return result;
}

} // namespace lifus
