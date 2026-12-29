// SPDX-License-Identifier: GPL-3.0-or-later
// The rules follow check_iso_props() in iso.c of Rufus, Copyright (C) 2011-2026 Pete Batard.
#include "core/ImageAnalyzer.h"

#include "core/Format.h"
#include "core/ImageStream.h"
#include "core/UsedBlocks.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QtEndian>

#include <archive.h>
#include <archive_entry.h>
#include <memory>
#include <sys/stat.h>

namespace lifus {

namespace {

const quint64 FatFileLimit = 4096 * MiB;
const qint64 TextLimit = 1024 * 1024;

bool isInteresting(const QString &path)
{
	return path == QLatin1String(".disk/info") || path.endsWith(QLatin1String(".cfg")) || path.endsWith(QLatin1String(".conf"));
}

bool hasEfiPartitionInGpt(QIODevice &file, const QByteArray &header)
{
	// C12A7328-F81F-11D2-BA4B-00A0C93EC93B, as it is stored on the drive.
	const auto efiSystem = QByteArray::fromHex("28732ac11ff8d211ba4b00a0c93ec93b");
	const auto place = qFromLittleEndian<quint64>(header.constData() + 72);
	const auto count = qMin<quint32>(qFromLittleEndian<quint32>(header.constData() + 80), 128);
	const auto size = qFromLittleEndian<quint32>(header.constData() + 84);
	if (size < 128 || size > 4096 || place >= quint64(file.size()) / 512 || !file.seek(qint64(place * 512)))
		return false;
	const auto entries = file.read(qint64(count) * size);
	for (auto offset = 0; offset + 16 <= entries.size(); offset += int(size)) {
		if (entries.mid(offset, 16) == efiSystem)
			return true;
	}
	return false;
}

// Reads ISO 9660 with the Rock Ridge and Joliet extensions.
bool readIso9660(const QString &path, ImageContents &contents)
{
	const std::unique_ptr<archive, int (*)(archive *)> reader(archive_read_new(), archive_read_free);
	archive_read_support_format_iso9660(reader.get());
	if (archive_read_open_filename(reader.get(), QFile::encodeName(path).constData(), 65536) != ARCHIVE_OK)
		return false;
	archive_entry *entry = nullptr;
	int status;
	while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
		const auto utf8 = archive_entry_pathname_utf8(entry);
		const auto name = utf8 ? QString::fromUtf8(utf8) : QString::fromLocal8Bit(archive_entry_pathname(entry));
		if (name == QLatin1String("."))
			continue;
		const auto type = archive_entry_filetype(entry);
		contents.entries.append({name, quint64(qMax<qint64>(archive_entry_size(entry), 0)), type == AE_IFDIR, 0});
		if (type == AE_IFREG && isInteresting(name.toLower()) && archive_entry_size(entry) <= TextLimit) {
			QByteArray text(archive_entry_size(entry), '\0');
			const auto count = archive_read_data(reader.get(), text.data(), size_t(text.size()));
			contents.texts.insert(name.toLower(), text.left(qMax<qint64>(count, 0)));
		}
	}
	return status == ARCHIVE_EOF && !contents.entries.isEmpty();
}

QString linuxName(const ImageContents &contents)
{
	// For example: Ubuntu 24.04.1 LTS "Noble Numbat" - Release amd64 (20240827.1)
	auto name = QString::fromUtf8(contents.texts.value(QStringLiteral(".disk/info"))).section(QLatin1Char('\n'), 0, 0);
	name = name.section(QStringLiteral(" \""), 0, 0).section(QStringLiteral(" - "), 0, 0).section(QStringLiteral(" ("), 0, 0).trimmed();
	// Some images carry a file that does not describe them.
	if (name.isEmpty() || name.contains(QLatin1Char('=')) || name.endsWith(QLatin1String(" none")))
		name = contents.label;
	if (!name.isEmpty() && !name[0].isLetter())
		name.clear();
	return name.replace(QLatin1Char('_'), QLatin1Char(' ')).simplified();
}

} // namespace

QString ImageAnalyzer::windowsName(int build)
{
	const QVector<QPair<int, QString>> releases = {
		{28000, QStringLiteral("11 26H1")}, {26300, QStringLiteral("11 26H2")}, {26200, QStringLiteral("11 25H2")},
		{26100, QStringLiteral("11 24H2")}, {22631, QStringLiteral("11 23H2")}, {22621, QStringLiteral("11 22H2")},
		{22000, QStringLiteral("11 21H2")}, {19045, QStringLiteral("10 22H2")}, {19044, QStringLiteral("10 21H2")},
		{10240, QStringLiteral("10")}, {9600, QStringLiteral("8.1")}, {9200, QStringLiteral("8")}, {7600, QStringLiteral("7")}};
	for (const auto &release : releases) {
		if (build >= release.first)
			return QStringLiteral("Windows ") + release.second;
	}
	return QStringLiteral("Windows");
}

WimInfo WimInfo::fromXml(const QByteArray &utf16)
{
	QString text;
	for (auto i = 0; i + 1 < utf16.size(); i += 2)
		text.append(QChar(qFromLittleEndian<quint16>(utf16.constData() + i)));
	if (text.startsWith(QChar(0xfeff)))
		text.remove(0, 1);

	WimInfo info;
	QStringList path;
	WindowsEdition edition;
	QString displayName;
	QXmlStreamReader xml(text);
	while (!xml.atEnd()) {
		const auto token = xml.readNext();
		if (token == QXmlStreamReader::StartElement) {
			path.append(xml.name().toString());
			if (path.join(QLatin1Char('/')) == QLatin1String("WIM/IMAGE")) {
				edition = {xml.attributes().value(QLatin1String("INDEX")).toInt(), {}, 0};
				displayName.clear();
			}
		} else if (token == QXmlStreamReader::EndElement) {
			if (path.join(QLatin1Char('/')) == QLatin1String("WIM/IMAGE")) {
				if (!displayName.isEmpty())
					edition.name = displayName;
				info.editions.append(edition);
			}
			path.removeLast();
		} else if (token == QXmlStreamReader::Characters && !xml.isWhitespace()) {
			const auto where = path.mid(2).join(QLatin1Char('/'));
			const auto value = xml.text().toString().trimmed();
			if (where == QLatin1String("NAME"))
				edition.name = value;
			else if (where == QLatin1String("DISPLAYNAME"))
				displayName = value;
			else if (where == QLatin1String("TOTALBYTES"))
				edition.size += value.toULongLong();
			// Files with several names only take their space once.
			else if (where == QLatin1String("HARDLINKBYTES"))
				edition.size -= qMin(edition.size, value.toULongLong());
			else if (where == QLatin1String("WINDOWS/VERSION/BUILD"))
				info.build = qMax(info.build, value.toInt());
			else if (where == QLatin1String("WINDOWS/LANGUAGES/DEFAULT") && info.language.isEmpty())
				info.language = value;
			else if (where == QLatin1String("WINDOWS/ARCH") && info.architecture.isEmpty())
				info.architecture = value == QLatin1String("9") ? QStringLiteral("amd64") : value == QLatin1String("0") ? QStringLiteral("x86") :
					value == QLatin1String("12") ? QStringLiteral("arm64") : value;
		}
	}
	return info;
}

void ImageAnalyzer::readStart(QIODevice &file, ImageContents &contents)
{
	file.seek(0);
	const auto start = file.read(1024);
	if (start.size() < 1024)
		return;
	const auto hasGpt = start.mid(512, 8) == "EFI PART";
	const auto hasMbr = uchar(start[510]) == 0x55 && uchar(start[511]) == 0xaa;
	contents.isHybrid = hasGpt;
	if (hasMbr) {
		contents.hasBootCode = start.left(440).count('\0') < 440;
		for (auto i = 0; i < 4; ++i) {
			const auto type = uchar(start[446 + i * 16 + 4]);
			contents.isHybrid = contents.isHybrid || type != 0;
			contents.hasEfiPartition = contents.hasEfiPartition || type == 0xef;
		}
	}
	if (hasGpt && !contents.hasEfiPartition)
		contents.hasEfiPartition = hasEfiPartitionInGpt(file, start.mid(512));
}

WimInfo ImageAnalyzer::readWim(QFile &file, const ImageEntry &entry)
{
	if (entry.offset == 0 || !file.seek(qint64(entry.offset)))
		return {};
	const auto header = file.read(208);
	if (header.size() < 208 || !header.startsWith(QByteArray("MSWIM\0\0\0", 8)))
		return {};
	const auto size = qFromLittleEndian<quint64>(header.constData() + 0x48) & 0xffffffffffffffull;
	const auto offset = qFromLittleEndian<quint64>(header.constData() + 0x50);
	if (size > 64 * MiB || offset > entry.size || size > entry.size - offset || !file.seek(qint64(entry.offset + offset)))
		return {};
	return WimInfo::fromXml(file.read(qint64(size)));
}

ImageInfo ImageAnalyzer::classify(const ImageContents &contents)
{
	ImageInfo info;
	QHash<QString, const ImageEntry *> files;
	auto hasEfi = false;
	auto hasEfiImage = false;
	auto dataOnlyAsCopy = false;
	auto isPopOs = false;
	auto hasGrub = false;
	auto hasSyslinux = false;
	for (const auto &entry : contents.entries) {
		const auto path = entry.path.toLower();
		files.insert(path, &entry);
		info.needsNtfs = info.needsNtfs || (!entry.isFolder && entry.size >= FatFileLimit);
		if (!entry.isFolder) {
			const auto name = path.section(QLatin1Char('/'), -1);
			hasEfi = hasEfi || (path.startsWith(QLatin1String("efi/boot/boot")) && path.endsWith(QLatin1String(".efi")));
			hasEfiImage = hasEfiImage || (name.startsWith(QLatin1String("efi")) && name.endsWith(QLatin1String(".img")));
			hasGrub = hasGrub || name == QLatin1String("grub.cfg");
			hasSyslinux = hasSyslinux || name == QLatin1String("isolinux.cfg") || name == QLatin1String("syslinux.cfg");
			dataOnlyAsCopy = dataOnlyAsCopy || name == QLatin1String(".miso") || path.startsWith(QLatin1String("proxmox/"));
		} else {
			// These systems look for the original ISO file system while they start.
			dataOnlyAsCopy = dataOnlyAsCopy || path == QLatin1String("proxmox");
			isPopOs = isPopOs || (path.startsWith(QLatin1String("casper")) && path.contains(QLatin1String("pop-os")));
		}
	}
	info.volumeLabel = contents.label;
	info.canBootAsRaw = contents.isHybrid;

	if (files.contains(QStringLiteral("sources/boot.wim")) || (files.contains(QStringLiteral("bootmgr")) && hasEfi)) {
		info.kind = SourceKind::Windows;
		info.system = QStringLiteral("Windows");
		info.bootsBios = files.contains(QStringLiteral("bootmgr"));
		info.bootsUefi = hasEfi;
		info.needsNtfs = true;
		for (const auto &name : {QStringLiteral("sources/install.wim"), QStringLiteral("sources/install.esd")}) {
			if (files.contains(name))
				info.windowsInstallFile = files.value(name)->path;
		}
		return info;
	}

	info.bootsBios = hasGrub || hasSyslinux;
	info.bootsUefi = hasEfi || hasEfiImage;
	info.rawBootsBios = contents.isHybrid && contents.hasBootCode && info.bootsBios;
	info.rawBootsUefi = contents.isHybrid && contents.hasEfiPartition && info.bootsUefi;
	if (!info.bootsBios && !info.bootsUefi) {
		info.kind = contents.isHybrid ? SourceKind::Raw : SourceKind::None;
		info.system = linuxName(contents);
		return info;
	}
	info.kind = SourceKind::Linux;
	info.system = linuxName(contents);
	// Pop!_OS is made for an exact copy. It also starts from FAT32, but not from NTFS.
	info.canUseNtfs = !isPopOs;
	info.canBootAsIso = !contents.isHybrid || (!dataOnlyAsCopy && (info.canUseNtfs || !info.needsNtfs));
	info.prefersRaw = contents.isHybrid && (info.needsNtfs || isPopOs);
	if (hasGrub || hasSyslinux) {
		if (files.contains(QStringLiteral("casper")))
			info.persistence = PersistenceKind::Casper;
		else if (files.contains(QStringLiteral("live")))
			info.persistence = PersistenceKind::DebianLive;
	}
	info.canPersist = info.persistence != PersistenceKind::None && !info.needsNtfs && !dataOnlyAsCopy && !isPopOs;
	return info;
}

ImageInfo ImageAnalyzer::analyze(const QString &path, QString &error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() == 0) {
		error = file.size() == 0 ? tr("The file is empty.") : tr("The file could not be opened: %1").arg(file.errorString());
		return {};
	}
	ImageInfo info;
	const auto name = QFileInfo(path).fileName();
	if (ImageStream::isCompressed(file.handle())) {
		const ImageStream stream(file.handle());
		if (!stream.isOpen()) {
			error = tr("The file is damaged or not supported: %1").arg(stream.error());
			return {};
		}
		info.kind = SourceKind::Raw;
		info.compressed = true;
		info.system = name;
	} else {
		ImageContents contents;
		file.seek(16 * 2048);
		const auto descriptor = file.read(2048);
		const auto isIso = descriptor.mid(1, 5) == "CD001";
		if (isIso)
			contents.label = QString::fromLatin1(descriptor.mid(40, 32)).trimmed();
		// The image knows its own size, so a download that stopped halfway is easy to tell.
		const auto declared = isIso ? qint64(qFromLittleEndian<quint32>(descriptor.constData() + 80)) * 2048 : 0;
		if (declared > file.size()) {
			error = tr("The file is incomplete: %1 of %2. Download it again.").arg(humanSize(quint64(file.size())), humanSize(quint64(declared)));
			return {};
		}
		readStart(file, contents);
		Udf udf(file);
		if (udf.read()) {
			contents.entries = udf.entries();
			contents.label = udf.label().isEmpty() ? contents.label : udf.label();
		}
		if (contents.entries.isEmpty() && isIso)
			readIso9660(path, contents);
		if (contents.entries.isEmpty() && !contents.isHybrid) {
			error = tr("This file is not an image that can start a PC.");
			return {};
		}
		info = classify(contents);
		if (info.kind == SourceKind::None) {
			error = tr("This image has no files to start a PC.");
			return {};
		}
		if (info.kind == SourceKind::Windows) {
			for (const auto &entry : contents.entries) {
				const auto entryPath = entry.path.toLower();
				if (entry.path != info.windowsInstallFile && (!info.windowsInstallFile.isEmpty() || entryPath != QLatin1String("sources/boot.wim")))
					continue;
				const auto wim = readWim(file, entry);
				info.windowsBuild = wim.build;
				info.windowsArchitecture = wim.architecture;
				info.windowsLanguage = wim.language;
				if (!info.windowsInstallFile.isEmpty())
					info.windowsEditions = wim.editions;
			}
			info.system = info.windowsInstallFile.isEmpty() ? QStringLiteral("Windows PE ") + contents.label : windowsName(info.windowsBuild);
			if (info.windowsBuild != 0 && info.windowsBuild < 9200) {
				error = tr("%1 is too old. LiFus supports Windows 8 and later.").arg(info.system);
				return {};
			}
			info.canRunFromDrive = !info.windowsEditions.isEmpty() && info.bootsUefi && info.windowsBuild >= 10240
				&& info.windowsArchitecture == QLatin1String("amd64");
		}
		if (info.system.isEmpty())
			info.system = QFileInfo(path).completeBaseName();
	}
	info.path = path;
	info.fileName = name;
	info.size = quint64(file.size());
	if (info.canBootAsRaw && !info.compressed)
		info.unusedSize = unusedSize(file.handle());
	return info;
}

} // namespace lifus
