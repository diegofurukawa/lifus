// SPDX-License-Identifier: GPL-3.0-or-later
// The rules follow fix_config() in iso.c of Rufus, Copyright (C) 2011-2026 Pete Batard.
#include "core/BootConfig.h"

#include <QRegularExpression>

namespace lifus {

namespace {

const char *const KernelLines[] = {"linux", "linuxefi", "$linux", "kernel", "append", "options"};

bool isKernelLine(const QByteArray &command)
{
	for (const auto name : KernelLines) {
		if (command == name)
			return true;
	}
	return false;
}

void addPersistence(QByteArray &line, const QByteArray &command, PersistenceKind kind)
{
	if (line.contains(" persistent") || line.contains(" persistence"))
		return;
	if (kind == PersistenceKind::DebianLive) {
		line.replace("boot=live", "boot=live persistence");
		return;
	}
	if (line.contains("file=/cdrom/preseed")) {
		line.replace("file=/cdrom/preseed", "persistent file=/cdrom/preseed");
		line.replace("maybe-ubiquity", "");
	} else if (line.contains("boot=casper")) {
		line.replace("boot=casper", "boot=casper persistent");
	} else if (command != "append" && command != "options") {
		static const QRegularExpression kernel(QStringLiteral("(\\s)(\\S*/casper/\\S*vmlinuz\\S*)"));
		line = QString::fromUtf8(line).replace(kernel, QStringLiteral("\\1\\2 persistent")).toUtf8();
	}
}

void changeLabel(QByteArray &line, const QByteArray &command, const BootConfigChanges &changes)
{
	const auto oldName = changes.oldLabel.toUtf8();
	const auto newName = changes.newLabel.toUtf8();
	if (isKernelLine(command)) {
		// Kernel parameters use an escape for spaces.
		auto oldEscaped = oldName;
		oldEscaped.replace(" ", "\\x20");
		auto newEscaped = newName;
		newEscaped.replace(" ", "\\x20");
		for (const QByteArray key : {"LABEL=", "label=", "by-label/"}) {
			line.replace(key + oldEscaped, key + newEscaped);
			line.replace(key + oldName, key + newEscaped);
		}
	} else if (command == "search" || command == "for" || command == "set") {
		line.replace(oldName, newName);
	}
}

} // namespace

QByteArray changeBootConfig(const QByteArray &text, const BootConfigChanges &changes)
{
	const auto newLabel = !changes.oldLabel.isEmpty() && !changes.newLabel.isEmpty() && changes.oldLabel != changes.newLabel;
	auto lines = text.split('\n');
	for (auto &line : lines) {
		const auto start = line.trimmed();
		auto end = 0;
		while (end < start.size() && start[end] != ' ' && start[end] != '\t')
			++end;
		const auto command = start.left(end).toLower();
		if (newLabel)
			changeLabel(line, command, changes);
		if (changes.persistence != PersistenceKind::None && isKernelLine(command))
			addPersistence(line, command, changes.persistence);
	}
	return lines.join('\n');
}

QString volumeLabel(const QString &text, FileSystem fileSystem, bool forLinux)
{
	if (forLinux)
		return volumeLabel(text, fileSystem).replace(QLatin1Char(' '), QLatin1Char('_'));
	const auto limit = fileSystem == FileSystem::Fat32 ? 11 : fileSystem == FileSystem::Ntfs ? 32 : fileSystem == FileSystem::ExFat ? 15 : 16;
	auto result = text.simplified();
	if (fileSystem == FileSystem::Fat32) {
		result = result.normalized(QString::NormalizationForm_D).toUpper();
		QString plain;
		for (const auto character : qAsConst(result)) {
			if (character.category() == QChar::Mark_NonSpacing)
				continue;
			plain.append(character.unicode() < 128 && (character.isLetterOrNumber() || QStringLiteral(" -_").contains(character)) ?
				character : QLatin1Char('_'));
		}
		return plain.left(limit).trimmed();
	}
	result.remove(QRegularExpression(QStringLiteral("[\\x00-\\x1f*?<>:|\"/\\\\]")));
	while (fileSystem != FileSystem::Ntfs && result.toUtf8().size() > limit)
		result.chop(1);
	return result.left(limit).trimmed();
}

} // namespace lifus
