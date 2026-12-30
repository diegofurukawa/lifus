// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Runner.h"

#include "core/BootConfig.h"
#include "core/Devices.h"
#include "core/Format.h"
#include "core/Paths.h"
#include "helper/Boot.h"
#include "helper/MediaCheck.h"
#include "helper/Raw.h"
#include "helper/Stage.h"
#include "helper/Windows.h"

#include <QFile>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lifus {

namespace {

const quint64 Alignment = MiB;
// Where a drive starts for old BIOSes, like Rufus does. The start of 63 sectors is doubled, because GRUB does not fit otherwise.
const quint64 EarlyStart = 64 * 1024;
const quint64 EfiSize = 260 * MiB;
const quint64 ReservedSize = 16 * MiB;

class Runner
{
public:
	Runner(const Job &job, Reporter &reporter) : mJob(job), mReporter(reporter), mTool(reporter) {}
	void run()
	{
		QVector<dev_t> holding;
		if (!mJob.image.path.isEmpty()) {
			dev_t device = 0;
			mImage.reset(UserFiles::open(mJob.image.path, O_RDONLY, 0, device));
			if (!mImage.isValid())
				throw makeError("image-open", QStringLiteral("%1: %2").arg(mJob.image.path, QString::fromLocal8Bit(strerror(errno))));
			holding.append(device);
		}
		const auto program = qEnvironmentVariable("APPIMAGE");
		struct stat info;
		if (!program.isEmpty() && stat(program.toLocal8Bit().constData(), &info) == 0)
			holding.append(info.st_dev);
		if (mJob.action == Job::Action::Save)
			save(holding);
		else
			write(holding);
	}

private:
	void save(QVector<dev_t> holding)
	{
		mReporter.setSteps({{QStringLiteral("save"), 1}});
		dev_t device = 0;
		Descriptor output(UserFiles::open(mJob.saveTo, O_WRONLY | O_CREAT | O_TRUNC, 0644, device));
		if (!output.isValid())
			throw makeError("output", QString::fromLocal8Bit(strerror(errno)));
		holding.append(device);
		try {
			Target target(mJob, mReporter, holding);
			saveDrive(target, output.get(), mJob.saveTo.endsWith(QLatin1String(".zst")), mReporter);
		} catch (const JobError &) {
			// Half an image is of no use to anybody.
			output.reset();
			UserFiles::remove(mJob.saveTo);
			throw;
		}
	}

	void write(const QVector<dev_t> &holding)
	{
		const auto kind = mJob.image.kind;
		const auto raw = kind == SourceKind::Raw || mJob.options.mode == WriteMode::Raw;
		const auto toGo = kind == SourceKind::Windows && mJob.options.mode == WriteMode::WindowsToGo;
		const auto passes = qBound(0, mJob.options.badBlockPasses, 4);
		const auto imageSize = double(qMax<quint64>(mJob.image.size, 1));
		const auto verify = mJob.options.verify && !toGo && kind != SourceKind::Format;

		QVector<JobStep> steps = {{QStringLiteral("prepare"), imageSize * 0.01}};
		if (passes > 0)
			steps.append({QStringLiteral("badblocks"), double(mJob.device.size) * 2 * passes});
		if (raw)
			steps.append({QStringLiteral("write"), imageSize});
		else if (toGo)
			steps += {{QStringLiteral("collect"), imageSize * 0.3}, {QStringLiteral("boot"), imageSize * 0.02}, {QStringLiteral("copy"), imageSize * 2}};
		else if (kind == SourceKind::Format)
			steps.append({QStringLiteral("format"), imageSize});
		else if (kind != SourceKind::FreeDos)
			steps.append({QStringLiteral("collect"), imageSize * 0.1});
		if (kind == SourceKind::Windows && !toGo && (mJob.options.windows.bypassRequirements || !mJob.unattend.isEmpty()))
			steps.append({QStringLiteral("customize"), imageSize * 0.05});
		if (kind == SourceKind::Linux && !raw)
			steps.append({QStringLiteral("boot"), imageSize * 0.03});
		if (!raw && !toGo && kind != SourceKind::Format)
			steps.append({QStringLiteral("copy"), imageSize});
		if (verify)
			steps.append({QStringLiteral("verify"), imageSize * 0.4});
		mReporter.setSteps(steps);
		mSteps = steps;
		mReporter.begin(QStringLiteral("prepare"));

		Target target(mJob, mReporter, holding);
		if (!raw && kind != SourceKind::Format && kind != SourceKind::FreeDos && mJob.image.size >= target.size())
			throw makeError("too-large");
		if (passes > 0)
			searchBadBlocks(target, passes, mReporter);
		if (raw)
			writeRaw(target, mImage.get(), mJob.options.skipUnused, verify, mReporter);
		else if (toGo)
			writeWindowsToGo(target);
		else
			writeFiles(target, verify);
	}

	quint64 usableEnd(const Target &target) const
	{
		// GPT keeps a copy of its table at the end.
		const auto end = mJob.options.scheme == PartitionScheme::Gpt ? target.size() - Alignment : target.size();
		return end / Alignment * Alignment;
	}

	Mount mountImage(WorkFolder &folder, std::unique_ptr<LoopDevice> &device, bool udfFirst)
	{
		device = std::make_unique<LoopDevice>(mImage.get());
		if (!device->isDirect())
			mReporter.log(QStringLiteral("The image goes through the cache"));
		const auto path = folder.create(QStringLiteral("image"));
		const QByteArray first = udfFirst ? "udf" : "iso9660";
		const QByteArray second = udfFirst ? "iso9660" : "udf";
		try {
			return Mount(device->path(), path, first, MS_RDONLY, {});
		} catch (const JobError &) {
			return Mount(device->path(), path, second, MS_RDONLY, {});
		}
	}

	Mount mountTarget(const QString &partition, FileSystem fileSystem, const QString &folder, bool readOnly)
	{
		if (fileSystem == FileSystem::Ntfs)
			return Mount::ntfs(mReporter, partition, folder, readOnly);
		return Mount(partition, folder, "vfat", MS_NOATIME | (readOnly ? MS_RDONLY : 0), "utf8=1,shortname=mixed,umask=022");
	}

	void format(const QString &partition, FileSystem fileSystem, const QString &label, quint32 clusterSize, quint32 sectorSize, quint64 start,
		quint64 size = 0)
	{
		const auto name = volumeLabel(label, fileSystem);
		QStringList arguments;
		QString tool;
		switch (fileSystem) {
		case FileSystem::Fat32:
			tool = QStringLiteral("mkfs.fat");
			arguments = QStringList {QStringLiteral("-F"), QStringLiteral("32"), QStringLiteral("-h"), QString::number(start / sectorSize)};
			if (clusterSize > 0)
				arguments << QStringLiteral("-s") << QString::number(qMax<quint32>(clusterSize / sectorSize, 1));
			if (!name.isEmpty())
				arguments << QStringLiteral("-n") << name;
			break;
		case FileSystem::Ntfs:
			tool = QStringLiteral("mkntfs");
			// The boot sector has to know its place on the drive.
			arguments = QStringList {QStringLiteral("-Q"), QStringLiteral("-F"), QStringLiteral("-H"), QStringLiteral("255"),
				QStringLiteral("-S"), QStringLiteral("63"), QStringLiteral("-p"), QString::number(start / sectorSize)};
			if (clusterSize > 0)
				arguments << QStringLiteral("-c") << QString::number(clusterSize);
			if (!name.isEmpty())
				arguments << QStringLiteral("-L") << name;
			break;
		case FileSystem::ExFat:
			tool = QStringLiteral("mkfs.exfat");
			if (clusterSize > 0)
				arguments << QStringLiteral("-c") << QString::number(clusterSize);
			if (!name.isEmpty())
				arguments << QStringLiteral("-L") << name;
			break;
		case FileSystem::Ext4: {
			tool = QStringLiteral("mkfs.ext4");
			// The drive belongs to the user, not to root.
			const auto owner = UserFiles::owner();
			arguments = QStringList {QStringLiteral("-F"), QStringLiteral("-q"), QStringLiteral("-E"),
				QStringLiteral("root_owner=%1:%2").arg(owner.first).arg(owner.second)};
			if (clusterSize > 0)
				arguments << QStringLiteral("-b") << QString::number(clusterSize);
			if (!name.isEmpty())
				arguments << QStringLiteral("-L") << name;
			break;
		}
		}
		arguments << partition;
		if (size > 0 && fileSystem == FileSystem::Ntfs)
			arguments << QString::number(size / sectorSize);
		mTool.run(tool, arguments);
	}

	// ntfs-3g leaves gaps between the files as long as there is room. In a file system that has just the size of the data
	// they stay close together, so the drive is written in one go. It grows to the whole partition later.
	// Returns 0 if the file system gets its full size right away.
	static quint64 compactSize(quint64 dataSize, quint64 partitionSize)
	{
		const auto size = dataSize / Alignment * Alignment;
		if (size > partitionSize / 10 * 9 || findTool(QStringLiteral("ntfsresize")).isEmpty() || findTool(QStringLiteral("ntfsfix")).isEmpty())
			return 0;
		return size;
	}

	void growNtfs(const QString &partition)
	{
		// Named twice, it does not ask.
		mTool.run(QStringLiteral("ntfsresize"), {QStringLiteral("--force"), QStringLiteral("--force"), QStringLiteral("--no-progress-bar"), partition});
		// Windows would check the drive at the first start otherwise.
		mTool.run(QStringLiteral("ntfsfix"), {QStringLiteral("--clear-dirty"), partition});
	}

	// Prepares a place for the files on this PC. Without one, collecting and copying are the same step.
	std::unique_ptr<Stage> createStage(const Target &target, quint64 partitionSize, quint64 dataSize)
	{
		auto stage = Stage::create(mReporter, partitionSize, dataSize, target.sectorSize(), mJob.simultaneous);
		if (stage)
			return stage;
		double weight = 0;
		QVector<JobStep> steps;
		for (const auto &step : qAsConst(mSteps)) {
			if (step.id == QLatin1String("copy"))
				weight = step.weight;
			else
				steps.append(step);
		}
		for (auto &step : steps) {
			if (step.id == QLatin1String("collect"))
				step = {QStringLiteral("copy"), weight};
		}
		mReporter.setSteps(steps);
		return nullptr;
	}

	void writeFiles(Target &target, bool verify)
	{
		const auto kind = mJob.image.kind;
		const auto &options = mJob.options;
		const auto isMbr = options.scheme == PartitionScheme::Mbr;
		const auto isFormat = kind == SourceKind::Format;
		const auto needsUefiNtfs = !isFormat && options.fileSystem == FileSystem::Ntfs && !(isMbr && options.biosOnly);
		const auto fixesBios = isMbr && !isFormat && options.oldBiosFixes && target.sectorSize() == 512;
		// The menus of Linux need the large loader.
		const auto smallLoader = fixesBios && (kind == SourceKind::Windows || kind == SourceKind::FreeDos);
		if (options.oldBiosFixes && !fixesBios)
			mReporter.log(QStringLiteral("The fixes for old BIOSes do not apply to this drive"));
		const auto persistence = kind == SourceKind::Linux ? options.persistence / Alignment * Alignment : 0;
		if (isFormat)
			mReporter.begin(QStringLiteral("format"));

		// The answer file recognizes the drive by its second partition, and the check stops on PCs with several disks.
		if (kind == SourceKind::Windows && options.windows.silentInstall && (isMbr || !needsUefiNtfs || mJob.diskCheck.isEmpty()))
			throw makeError("internal", QStringLiteral("A silent installation needs GPT, the UEFI:NTFS partition and the check of the disks"));

		target.wipe();
		const auto start = smallLoader ? EarlyStart : Alignment;
		const auto end = usableEnd(target);
		const auto reserved = (needsUefiNtfs ? Alignment : 0) + persistence + (fixesBios ? Alignment : 0);
		if (end < start + reserved + 40 * MiB)
			throw makeError("too-large", QStringLiteral("The drive is too small"));
		const auto mainSize = end - start - reserved;
		using Type = PartitionSpec::Type;
		QVector<PartitionSpec> partitions = {{options.fileSystem == FileSystem::Fat32 ? Type::FatData :
			options.fileSystem == FileSystem::Ext4 ? Type::Linux : Type::Data, start, mainSize, QStringLiteral("Main Data Partition"), !isFormat}};
		if (needsUefiNtfs)
			partitions.append({Type::UefiNtfs, start + mainSize, Alignment, QStringLiteral("UEFI:NTFS")});
		else if (persistence > 0)
			partitions.append({Type::Linux, start + mainSize, persistence, QStringLiteral("Persistence")});
		if (fixesBios)
			partitions.append({Type::Compatibility, end - Alignment, Alignment, QStringLiteral("BIOS Compatibility")});
		target.createPartitions(options.scheme, partitions);
		mReporter.checkCancelled();
		// FreeDOS is small enough to go straight to the drive.
		const auto stage = isFormat || kind == SourceKind::FreeDos ? nullptr : createStage(target, mainSize, mJob.image.size);
		const auto partition = stage ? stage->path() : target.partition(1);
		const auto compact = stage && options.fileSystem == FileSystem::Ntfs ? compactSize(mJob.image.size + mJob.image.size / 50 + 512 * MiB, mainSize) : 0;
		const auto label = kind == SourceKind::Linux ? volumeLabel(options.label, options.fileSystem, true) : options.label;
		format(partition, options.fileSystem, label, options.clusterSize, target.sectorSize(), start, compact);
		if (needsUefiNtfs)
			writeUefiNtfs(target, start + mainSize);
		if (isMbr && !isFormat)
			installBiosLoader(target, smallLoader);
		if (isFormat) {
			target.sync();
			return;
		}

		WorkFolder folder;
		FileCopier files(mReporter, partition, bool(stage));
		if (options.validateUefi)
			files.collectMd5();
		const auto targetFolder = folder.create(QStringLiteral("drive"));
		auto drive = mountTarget(partition, options.fileSystem, targetFolder, false);
		mReporter.begin(stage ? QStringLiteral("collect") : QStringLiteral("copy"));
		if (kind == SourceKind::FreeDos) {
			writeFreeDos(mJob, drive.path(), files);
		} else {
			std::unique_ptr<LoopDevice> device;
			auto image = mountImage(folder, device, kind == SourceKind::Windows);
			files.scan(image.path());
			if (files.size() > mainSize)
				throw makeError("too-large", QStringLiteral("The files need more space than the partition has"));
			files.copy(drive.path(), compact > 0);
			image.unmount();
		}
		if (kind == SourceKind::Windows && (options.windows.bypassRequirements || !mJob.unattend.isEmpty())) {
			mReporter.begin(QStringLiteral("customize"));
			customizeSetup(mJob, drive.path(), folder.create(QStringLiteral("work")), files, mReporter);
		}
		if (kind == SourceKind::Linux) {
			mReporter.begin(QStringLiteral("boot"));
			prepareLinux(mJob, drive.path(), folder, files, mReporter);
			if (persistence > 0)
				createPersistence(mJob, target.partition(2), folder, mReporter);
		}
		if (options.validateUefi && kind != SourceKind::FreeDos)
			addMediaCheck(drive.path(), files, mReporter);
		drive.unmount();
		if (stage) {
			if (compact > 0)
				growNtfs(partition);
			mReporter.begin(QStringLiteral("copy"));
			stage->write(target, start, verify, mReporter);
			target.dropCache(target.partition(1));
			return;
		}
		target.dropCache(partition);
		if (!verify)
			return;
		mReporter.begin(QStringLiteral("verify"));
		auto check = mountTarget(partition, options.fileSystem, targetFolder, true);
		files.verify(check.path());
		check.unmount();
	}

	void writeWindowsToGo(Target &target)
	{
		target.wipe();
		const auto start = Alignment;
		const auto windowsStart = start + EfiSize + ReservedSize;
		const auto end = (target.size() - Alignment) / Alignment * Alignment;
		using Type = PartitionSpec::Type;
		target.createPartitions(PartitionScheme::Gpt, {
			{Type::Efi, start, EfiSize, QStringLiteral("EFI System Partition")},
			{Type::Reserved, start + EfiSize, ReservedSize, QStringLiteral("Microsoft Reserved Partition")},
			{Type::Data, windowsStart, end - windowsStart, QStringLiteral("Windows")}});
		format(target.partition(1), FileSystem::Fat32, {}, 0, target.sectorSize(), start);
		quint64 unpacked = 0;
		for (const auto &edition : mJob.image.windowsEditions) {
			if (edition.index == mJob.options.windows.editionIndex)
				unpacked = edition.size;
		}
		// The size is only missing in a damaged list of editions.
		const auto stage = createStage(target, end - windowsStart, unpacked > 0 ? unpacked : mJob.image.size * 4);
		const auto partition = stage ? stage->path() : target.partition(3);
		// Windows has many small files, which need more room than their size.
		const auto compact = stage && unpacked > 0 ? compactSize(unpacked + unpacked / 5 + 1024 * MiB, end - windowsStart) : 0;
		format(partition, FileSystem::Ntfs, mJob.options.label, mJob.options.clusterSize, target.sectorSize(), windowsStart, compact);

		WorkFolder folder;
		{
			std::unique_ptr<LoopDevice> device;
			auto image = mountImage(folder, device, true);
			mReporter.begin(stage ? QStringLiteral("collect") : QStringLiteral("copy"));
			applyWindows(image.path() + QLatin1Char('/') + mJob.image.windowsInstallFile, mJob.options.windows.editionIndex,
				partition, mReporter);
			image.unmount();
		}
		mReporter.begin(QStringLiteral("boot"));
		auto windows = Mount::ntfs(mReporter, partition, folder.create(QStringLiteral("drive")), false);
		auto efi = mountTarget(target.partition(1), FileSystem::Fat32, folder.create(QStringLiteral("efi")), false);
		makeBootable(mJob, target, windows.path(), efi.path(), mReporter);
		efi.unmount();
		windows.unmount();
		if (stage) {
			if (compact > 0)
				growNtfs(partition);
			mReporter.begin(QStringLiteral("copy"));
			stage->write(target, windowsStart, false, mReporter);
			target.dropCache(target.partition(3));
		}
		target.sync();
	}

	const Job &mJob;
	Reporter &mReporter;
	Tool mTool;
	Descriptor mImage;
	QVector<JobStep> mSteps;
};

} // namespace

void runJob(const Job &job, Reporter &reporter)
{
	try {
		Runner(job, reporter).run();
	} catch (JobError &error) {
		// Depending on the moment, the kernel reports a pulled out drive as an ordinary failure.
		const QStringList own = {QStringLiteral("cancelled"), QStringLiteral("changed"), QStringLiteral("protected"), QStringLiteral("image-open")};
		if (!own.contains(error.code) && !QFile::exists(job.device.path))
			error.code = QStringLiteral("unplugged");
		throw;
	}
}

} // namespace lifus
