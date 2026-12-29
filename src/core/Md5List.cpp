// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Md5List.h"

namespace lifus {

QByteArray updateMd5List(const QByteArray &list, const QHash<QByteArray, QByteArray> &sums, const QHash<QByteArray, QByteArray> &newNames)
{
	auto lines = list.split('\n');
	for (auto &line : lines) {
		const auto start = line.startsWith('#') ? -1 : line.indexOf("./");
		// 32 digits, a space, and another space or a star.
		if (start != 34)
			continue;
		const auto end = line.endsWith('\r') ? line.size() - 1 : line.size();
		const auto path = line.mid(start + 2, end - start - 2);
		const auto key = path.toLower();
		if (sums.contains(key))
			line.replace(0, 32, sums.value(key).toHex());
		if (newNames.contains(key))
			line.replace(start + 2, path.size(), newNames.value(key));
	}
	return lines.join('\n');
}

QByteArray createMd5List(const QMap<QByteArray, QByteArray> &sums, quint64 totalSize)
{
	auto result = "# md5sum_totalbytes = 0x" + QByteArray::number(totalSize, 16) + '\n';
	for (auto sum = sums.cbegin(); sum != sums.cend(); ++sum)
		result += sum.value().toHex() + "  ./" + sum.key() + '\n';
	return result;
}

} // namespace lifus
