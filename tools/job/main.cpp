// SPDX-License-Identifier: GPL-3.0-or-later
// Creates jobs for the helper on the command line, for the tests in a virtual machine.
// Usage: lifus-job inspect <image>...
//        lifus-job <image|format|freedos|save> <device>[,<device>...] [name=value]...
#include "core/Devices.h"
#include "core/ImageAnalyzer.h"
#include "core/Job.h"
#include "core/Unattend.h"

#include <QCoreApplication>
#include <QHash>

#include <cstdio>

using namespace lifus;

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	auto arguments = app.arguments().mid(1);
	QString error;
	if (arguments.value(0) == QLatin1String("inspect")) {
		for (const auto &path : arguments.mid(1)) {
			const auto image = ImageAnalyzer::analyze(path, error);
			QStringList editions;
			for (const auto &edition : image.windowsEditions)
				editions.append(QStringLiteral("%1=%2").arg(edition.index).arg(edition.name));
			printf("%s\n  kind=%d system='%s' label='%s' iso=%d raw=%d ntfs=%d bios=%d uefi=%d rawbios=%d rawuefi=%d persistence=%d build=%d arch=%s language=%s togo=%d %s\n",
				qPrintable(image.fileName.isEmpty() ? path + ": " + error : image.fileName), int(image.kind), qPrintable(image.system),
				qPrintable(image.volumeLabel), image.canBootAsIso, image.canBootAsRaw, image.needsNtfs, image.bootsBios, image.bootsUefi,
				image.rawBootsBios, image.rawBootsUefi,
				int(image.persistence), image.windowsBuild, qPrintable(image.windowsArchitecture), qPrintable(image.windowsLanguage),
				image.canRunFromDrive, qPrintable(editions.join("; ")));
		}
		return 0;
	}

	const auto what = arguments.value(0);
	Job job;
	const auto disks = Devices::read();
	for (const auto &path : arguments.value(1).split(',')) {
		for (const auto &disk : disks) {
			if (disk.info.path == path)
				job.devices.append(disk.info);
		}
	}
	job.device = job.devices.value(0);
	if (job.devices.size() < 2)
		job.devices.clear();
	if (what == QLatin1String("format")) {
		job.image.kind = SourceKind::Format;
	} else if (what == QLatin1String("freedos")) {
		job.image.kind = SourceKind::FreeDos;
		job.options.scheme = PartitionScheme::Mbr;
	} else if (what == QLatin1String("save")) {
		job.action = Job::Action::Save;
	} else {
		job.image = ImageAnalyzer::analyze(what, error);
		if (job.image.kind == SourceKind::None) {
			fprintf(stderr, "%s\n", qPrintable(error));
			return 1;
		}
		job.options.label = job.image.system;
		if (job.image.needsNtfs)
			job.options.fileSystem = FileSystem::Ntfs;
		if (job.image.kind == SourceKind::Linux)
			job.options.scheme = PartitionScheme::Mbr;
	}
	auto &options = job.options;
	auto region = Region::ofThisPc();
	for (const auto &argument : arguments.mid(2)) {
		const auto name = argument.section('=', 0, 0);
		const auto value = argument.section('=', 1);
		const auto on = value == QLatin1String("1");
		if (name == "mode")
			options.mode = value == "raw" ? WriteMode::Raw : value == "togo" ? WriteMode::WindowsToGo : WriteMode::Extract;
		else if (name == "scheme")
			options.scheme = value == "mbr" ? PartitionScheme::Mbr : PartitionScheme::Gpt;
		else if (name == "fs")
			options.fileSystem = value == "ntfs" ? FileSystem::Ntfs : value == "exfat" ? FileSystem::ExFat : value == "ext4" ? FileSystem::Ext4 : FileSystem::Fat32;
		else if (name == "label")
			options.label = value;
		else if (name == "persistence")
			options.persistence = value.toULongLong();
		else if (name == "cluster")
			options.clusterSize = value.toUInt();
		else if (name == "badblocks")
			options.badBlockPasses = value.toInt();
		else if (name == "verify")
			options.verify = on;
		else if (name == "skip")
			options.skipUnused = on;
		else if (name == "validate")
			options.validateUefi = on;
		else if (name == "silent")
			options.windows.silentInstall = on;
		else if (name == "biosonly")
			options.biosOnly = on;
		else if (name == "oldbios")
			options.oldBiosFixes = on;
		else if (name == "bypass")
			options.windows.bypassRequirements = on;
		else if (name == "noaccount")
			options.windows.noOnlineAccount = on;
		else if (name == "nodata")
			options.windows.noDataCollection = on;
		else if (name == "account")
			options.windows.accountName = value;
		else if (name == "locale")
			options.windows.useRegion = true, region.locale = value;
		else if (name == "timezone")
			region.timeZone = value;
		else if (name == "nobitlocker")
			options.windows.noBitLocker = on;
		else if (name == "extras")
			options.windows.removeExtras = on;
		else if (name == "edition")
			options.windows.editionIndex = value.toInt();
		else if (name == "keyboard")
			job.dosKeyboard = value;
		else if (name == "harddrive")
			job.allowHardDrive = on;
		else if (name == "sequence")
			job.device.sequence = value.toULongLong();
		else if (name == "to")
			job.saveTo = value;
	}
	if (job.image.kind == SourceKind::Windows)
		job.unattend = createUnattend(options.windows, job.image, region);
	if (options.windows.silentInstall)
		job.diskCheck = createDiskCheck();
	puts(job.toJson().constData());
	return 0;
}
