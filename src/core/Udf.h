// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFile>
#include <QString>
#include <QVector>

namespace lifus {

struct ImageEntry
{
	// Relative to the root and without a slash at the start.
	QString path;
	quint64 size = 0;
	bool isFolder = false;
	// Where the data starts in the image, or 0 if it is not stored in one piece.
	quint64 offset = 0;
};

// Lists the files of the UDF images that Microsoft publishes, without mounting them.
class Udf
{
public:
	explicit Udf(QFile &file) : mFile(file) {}
	// False if the image holds no UDF or uses a feature that is not supported.
	bool read();
	const QVector<ImageEntry> &entries() const { return mEntries; }
	QString label() const { return mLabel; }

private:
	struct Extent
	{
		quint64 offset;
		quint64 size;
	};
	struct Node
	{
		quint64 size = 0;
		bool isFolder = false;
		QVector<Extent> extents;
	};
	QByteArray block(quint64 number, quint64 count = 1);
	quint64 position(quint32 blockInPartition) const;
	bool readNode(quint32 blockInPartition, Node &node);
	QByteArray readData(const Node &node, quint64 maximum);
	void readFolder(const Node &node, const QString &path, int depth);

	QFile &mFile;
	quint64 mPartitionStart = 0;
	QString mLabel;
	QVector<ImageEntry> mEntries;
};

} // namespace lifus
