// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/Types.h"
#include "core/Udf.h"

#include <QCoreApplication>
#include <QHash>
#include <QIODevice>

namespace lifus {

// Everything the analysis decides on, collected from the image.
struct ImageContents
{
	QVector<ImageEntry> entries;
	// The text of small files that matter, by path in lower case.
	QHash<QString, QByteArray> texts;
	QString label;
	bool isHybrid = false;
	// What a PC finds at the start of an exact copy.
	bool hasBootCode = false;
	bool hasEfiPartition = false;
};

struct WimInfo
{
	int build = 0;
	QString architecture;
	QString language;
	QVector<WindowsEdition> editions;
	static WimInfo fromXml(const QByteArray &utf16);
};

class ImageAnalyzer
{
	Q_DECLARE_TR_FUNCTIONS(ImageAnalyzer)
public:
	// Returns the kind None and sets the error if the image cannot be used.
	static ImageInfo analyze(const QString &path, QString &error);
	// Decides by the contents alone. Windows details are filled in elsewhere.
	static ImageInfo classify(const ImageContents &contents);
	// Reads the boot code and the partition tables at the start of the image.
	static void readStart(QIODevice &file, ImageContents &contents);
	static QString windowsName(int build);

private:
	static WimInfo readWim(QFile &file, const ImageEntry &entry);
};

} // namespace lifus
