// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Boot.h"

#include "core/BootConfig.h"
#include "core/Format.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <fcntl.h>
#include <sys/mount.h>

namespace lifus {

namespace {

struct DosKeyboard
{
	const char *layout;
	const char *name;
	const char *file;
	int codePage;
	const char *font;
};

// Follows dos_locale.c of Rufus, Copyright (C) 2011-2024 Pete Batard.
const DosKeyboard DosKeyboards[] = {
	{"br", "Brazilian", "keyboard.sys", 858, "ega.cpx"},
	{"po", "Portuguese", "keyboard.sys", 858, "ega.cpx"},
	{"la", "Latin-American", "keyboard.sys", 858, "ega.cpx"},
	{"sp", "Spanish", "keyboard.sys", 858, "ega.cpx"},
	{"fr", "French", "keyboard.sys", 858, "ega.cpx"},
	{"gr", "German", "keyboard.sys", 858, "ega.cpx"},
	{"it", "Italian", "keyboard.sys", 858, "ega.cpx"},
	{"uk", "UK-English", "keyboard.sys", 858, "ega.cpx"}};

// Finds a file without regard to upper and lower case.
QByteArray findFile(const QList<QByteArray> &paths, const std::function<bool(const QByteArray &)> &matches)
{
	for (const auto &path : paths) {
		if (matches(path.toLower()))
			return path;
	}
	return {};
}

bool isLoader(const QByteArray &path)
{
	return path.startsWith("efi/boot/boot") && path.endsWith(".efi");
}

} // namespace

QByteArray bootResource(const QString &name)
{
	QFile file(QStringLiteral(":/boot/") + name);
	if (!file.open(QIODevice::ReadOnly))
		throw makeError("internal", QStringLiteral("Missing resource ") + name);
	return file.readAll();
}

void installBiosLoader(Target &target, bool isSmall)
{
	auto sector = target.read(0, 512);
	const auto loader = bootResource(QStringLiteral("boot.img"));
	const auto core = bootResource(isSmall ? QStringLiteral("core-small.img") : QStringLiteral("core.img"));
	// The rest of the sector is the partition table.
	sector.replace(0, 440, loader.left(440));
	// Some BIOS report the wrong drive number. This makes the loader correct it, like grub-install does.
	sector[0x66] = char(0x90);
	sector[0x67] = char(0x90);
	target.write(512, core);
	target.write(0, sector);
	target.sync();
}

void writeUefiNtfs(Target &target, quint64 offset)
{
	target.write(offset, bootResource(QStringLiteral("uefi-ntfs.img")));
	target.sync();
}

void prepareLinux(const Job &job, const QString &root, WorkFolder &folder, FileCopier &files, Reporter &reporter)
{
	auto paths = files.files();
	std::sort(paths.begin(), paths.end());
	const auto loader = findFile(paths, [](const QByteArray &path) { return isLoader(path); });
	const auto hasLoader = !loader.isEmpty() && QFileInfo(root + QLatin1Char('/') + QString::fromLocal8Bit(loader)).size() >= 256;
	if (!hasLoader) {
		const auto image = findFile(paths, [](const QByteArray &path) {
			const auto name = path.mid(path.lastIndexOf('/') + 1);
			return name.startsWith("efi") && name.endsWith(".img");
		});
		if (!image.isEmpty()) {
			reporter.log(QStringLiteral("UEFI files are taken from ") + QString::fromLocal8Bit(image));
			const Descriptor file(::open((root.toLocal8Bit() + '/' + image).constData(), O_RDONLY | O_CLOEXEC));
			const LoopDevice device(file.get());
			Mount mount(device.path(), folder.create(QStringLiteral("efi")), "vfat", MS_RDONLY, "utf8=1");
			files.copyTree(mount.path(), root);
			mount.unmount();
		}
	}

	const BootConfigChanges changes {job.image.volumeLabel, volumeLabel(job.options.label, job.options.fileSystem, true),
		job.options.persistence > 0 ? job.image.persistence : PersistenceKind::None};
	const auto all = files.files();
	for (const auto &path : all) {
		const auto lower = path.toLower();
		if ((!lower.endsWith(".cfg") && !lower.endsWith(".conf")) || lower.startsWith("pool/") || lower.startsWith("dists/"))
			continue;
		const auto full = root + QLatin1Char('/') + QString::fromLocal8Bit(path);
		if (QFileInfo(full).size() > qint64(MiB))
			continue;
		const auto text = readFile(full);
		const auto changed = changeBootConfig(text, changes);
		if (changed == text)
			continue;
		writeFile(full, changed);
		files.record(root, path);
		reporter.log(QStringLiteral("Changed ") + QString::fromLocal8Bit(path));
	}
}

void createPersistence(const Job &job, const QString &partition, WorkFolder &folder, Reporter &reporter)
{
	const auto isDebian = job.image.persistence == PersistenceKind::DebianLive;
	const auto label = isDebian ? QStringLiteral("persistence") : QStringLiteral("casper-rw");
	Tool(reporter).run(QStringLiteral("mkfs.ext4"), {QStringLiteral("-F"), QStringLiteral("-q"), QStringLiteral("-L"), label, partition});
	if (!isDebian)
		return;
	Mount mount(partition, folder.create(QStringLiteral("persistence")), "ext4", MS_NOATIME, {});
	writeFile(mount.path() + QStringLiteral("/persistence.conf"), "/ union\n");
	mount.unmount();
}

void writeFreeDos(const Job &job, const QString &root, FileCopier &files)
{
	const auto write = [&](const QString &path, const QByteArray &data) {
		writeFile(root + QLatin1Char('/') + path, data);
		files.record(root, path.toLatin1());
	};
	write(QStringLiteral("KERNEL.SYS"), bootResource(QStringLiteral("freedos/KERNEL.SYS")));
	write(QStringLiteral("COMMAND.COM"), bootResource(QStringLiteral("freedos/COMMAND.COM")));
	QDir(root).mkdir(QStringLiteral("LOCALE"));
	const auto names = QDir(QStringLiteral(":/boot/freedos")).entryList(QDir::Files);
	for (const auto &name : names) {
		if (name != QLatin1String("KERNEL.SYS") && name != QLatin1String("COMMAND.COM"))
			write(QStringLiteral("LOCALE/") + name, bootResource(QStringLiteral("freedos/") + name));
	}

	const DosKeyboard *keyboard = nullptr;
	for (const auto &candidate : DosKeyboards) {
		if (job.dosKeyboard == QLatin1String(candidate.layout))
			keyboard = &candidate;
	}
	if (!keyboard) {
		write(QStringLiteral("AUTOEXEC.BAT"), "@echo off\r\nset PATH=.;\\;\\LOCALE\r\n");
		return;
	}
	const auto page = QByteArray::number(keyboard->codePage);
	write(QStringLiteral("CONFIG.SYS"), QByteArray("!MENUCOLOR=7,0\r\nMENU\r\nMENU   FreeDOS keyboard\r\nMENU\r\nMENUDEFAULT=1,5\r\n"
		"MENU 1) ") + keyboard->name + " (" + page + ")\r\nMENU 2) US-English (437)\r\nMENU\r\n12?\r\n");
	write(QStringLiteral("AUTOEXEC.BAT"), QByteArray("@echo off\r\nset PATH=.;\\;\\LOCALE\r\ndisplay con=(ega,,1)\r\nGOTO %CONFIG%\r\n:1\r\n"
		"mode con codepage prepare=((") + page + ") \\locale\\" + keyboard->font + ") > NUL\r\nmode con codepage select=" + page
		+ " > NUL\r\nkeyb " + keyboard->layout + ",,\\locale\\" + keyboard->file + "\r\n:2\r\n");
}

} // namespace lifus
