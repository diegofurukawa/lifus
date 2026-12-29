// SPDX-License-Identifier: GPL-3.0-or-later
#include "helper/Runner.h"

#include "core/BootConfig.h"
#include "core/Devices.h"
#include "core/Format.h"
#include "helper/Boot.h"
#include "helper/Raw.h"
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
			steps += {{QStringLiteral("copy"), imageSize * 2}, {QStringLiteral("boot"), imageSize * 0.02}};
		else if (kind == SourceKind::Format)
			steps.append({QStringLiteral("format"), imageSize});
		else
			steps.append({QStringLiteral("copy"), imageSize});
		if (kind == SourceKind::Windows && !toGo && (mJob.options.windows.bypassRequirements || !mJob.unattend.isEmpty()))
			steps.append({QStringLiteral("customize"), imageSize * 0.1});
		if (kind == SourceKind::Linux && !raw)
			steps.append({QStringLiteral("boot"), imageSize * 0.03});
		if (verify)
			steps.append({QStringLiteral("verify"), imageSize * 0.4});
		mReporter.setSteps(steps);
		mReporter.begin(QStringLiteral("prepare"));

		Target target(mJob, mReporter, holding);
		if (!raw && kind != SourceKind::Format && kind != SourceKind::FreeDos && mJob.image.size >= target.size())
			throw makeError("too-large");
		if (passes > 0)
			searchBadBlocks(target, passes, mReporter);
		if (raw)
			writeRaw(target, mImage.get(), verify, mReporter);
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

	void format(const QString &partition, FileSystem fileSystem, const QString &label, quint32 clusterSize, quint32 sectorSize, quint64 start)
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
		mTool.run(tool, arguments << partition);
	}

	void writeFiles(Target &target, bool verify)
	{
		const auto kind = mJob.image.kind;
		const auto &options = mJob.options;
		const auto isMbr = options.scheme == PartitionScheme::Mbr;
		const auto isFormat = kind == SourceKind::Format;
		const auto needsUefiNtfs = !isFormat && options.fileSystem == FileSystem::Ntfs;
		const auto persistence = kind == SourceKind::Linux ? options.persistence / Alignment * Alignment : 0;
		if (isFormat)
			mReporter.begin(QStringLiteral("format"));

		target.wipe();
		const auto start = Alignment;
		const auto end = usableEnd(target);
		const auto reserved = (needsUefiNtfs ? Alignment : 0) + persistence;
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
		target.createPartitions(options.scheme, partitions);
		mReporter.checkCancelled();
		const auto partition = target.partition(1);
		format(partition, options.fileSystem, options.label, options.clusterSize, target.sectorSize(), start);
		if (needsUefiNtfs)
			writeUefiNtfs(target, start + mainSize);
		if (isMbr && !isFormat)
			installBiosLoader(target);
		if (isFormat) {
			target.sync();
			return;
		}

		WorkFolder folder;
		FileCopier files(mReporter, partition);
		const auto targetFolder = folder.create(QStringLiteral("drive"));
		auto drive = mountTarget(partition, options.fileSystem, targetFolder, false);
		mReporter.begin(QStringLiteral("copy"));
		if (kind == SourceKind::FreeDos) {
			writeFreeDos(mJob, drive.path(), files);
		} else {
			std::unique_ptr<LoopDevice> device;
			auto image = mountImage(folder, device, kind == SourceKind::Windows);
			files.scan(image.path());
			if (files.size() > mainSize)
				throw makeError("too-large", QStringLiteral("The files need more space than the partition has"));
			files.copy(drive.path());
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
		drive.unmount();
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
		format(target.partition(3), FileSystem::Ntfs, mJob.options.label, mJob.options.clusterSize, target.sectorSize(), windowsStart);

		WorkFolder folder;
		{
			std::unique_ptr<LoopDevice> device;
			auto image = mountImage(folder, device, true);
			mReporter.begin(QStringLiteral("copy"));
			applyWindows(image.path() + QLatin1Char('/') + mJob.image.windowsInstallFile, mJob.options.windows.editionIndex,
				target.partition(3), mReporter);
			image.unmount();
		}
		mReporter.begin(QStringLiteral("boot"));
		auto windows = Mount::ntfs(mReporter, target.partition(3), folder.create(QStringLiteral("drive")), false);
		auto efi = mountTarget(target.partition(1), FileSystem::Fat32, folder.create(QStringLiteral("efi")), false);
		makeBootable(mJob, target, windows.path(), efi.path(), mReporter);
		efi.unmount();
		windows.unmount();
		target.sync();
	}

	const Job &mJob;
	Reporter &mReporter;
	Tool mTool;
	Descriptor mImage;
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
