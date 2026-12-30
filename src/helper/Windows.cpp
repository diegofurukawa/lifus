// SPDX-License-Identifier: GPL-3.0-or-later
// Follows ApplyWindowsCustomization() and SetupWinToGo() in wue.c of Rufus, Copyright (C) 2022-2026 Pete Batard.
// The device entries of the boot configuration follow BCD-SYS, Copyright (C) 2024 Joseph P. Zeller.
#include "helper/Windows.h"

#include "helper/Registry.h"

#include <QDir>
#include <QFile>
#include <QUuid>
#include <QtEndian>

#include <fcntl.h>
#include <memory>
#include <unistd.h>
#include <wimlib.h>

namespace lifus {

namespace {

const QString BootManager = QStringLiteral("{9dea862c-5cdd-4e70-acc1-f32b344d4795}");
const QString LoaderSettings = QStringLiteral("{6efb52bf-1766-41db-a6b3-0ee5eff72bd7}");
const QString ResumeSettings = QStringLiteral("{1afa9c49-16ab-4a5c-901b-212802da9460}");

using Wim = std::unique_ptr<WIMStruct, void (*)(WIMStruct *)>;

struct WimProgress
{
	Reporter &reporter;
	int partition = -1;
	// The file that is unpacked.
	int source = -1;
	quint64 done = 0;
	quint64 flushed = 0;
};

JobError wimError(const QString &operation, int code)
{
	const auto detail = QStringLiteral("%1: %2").arg(operation, QString::fromUtf8(wimlib_get_error_string(wimlib_error_code(code))));
	if (code == WIMLIB_ERR_ABORTED_BY_PROGRESS)
		return makeError("cancelled");
	if (code == WIMLIB_ERR_WRITE)
		return driveError(detail);
	return makeError(code == WIMLIB_ERR_READ || code == WIMLIB_ERR_INVALID_RESOURCE_HASH ? "image" : "wim", detail);
}

wimlib_progress_status onProgress(wimlib_progress_msg message, wimlib_progress_info *info, void *context)
{
	auto &progress = *static_cast<WimProgress *>(context);
	quint64 done = 0;
	quint64 total = 0;
	if (message == WIMLIB_PROGRESS_MSG_EXTRACT_STREAMS) {
		done = info->extract.completed_bytes;
		total = info->extract.total_bytes;
	} else if (message == WIMLIB_PROGRESS_MSG_WRITE_STREAMS) {
		done = info->write_streams.completed_bytes;
		total = info->write_streams.total_bytes;
	}
	if (total > 0) {
		progress.reporter.addBytes(done - qMin(done, progress.done));
		progress.done = done;
		progress.reporter.progress(double(done) / double(total) * 0.97, {}, done, total);
		// Keeps the progress honest, because the data first goes to the memory of the PC.
		if (progress.partition >= 0 && done - progress.flushed > 64 * 1024 * 1024) {
			progress.flushed = done;
			fdatasync(progress.partition);
			dropCache(progress.partition);
			dropCache(progress.source);
		}
	}
	return progress.reporter.isCancelled() ? WIMLIB_PROGRESS_STATUS_ABORT : WIMLIB_PROGRESS_STATUS_CONTINUE;
}

Wim openWim(const QString &path, int flags, WimProgress &progress)
{
	WIMStruct *wim = nullptr;
	const auto code = wimlib_open_wim_with_progress(QFile::encodeName(path).constData(), flags, &wim, onProgress, &progress);
	if (code != 0)
		throw wimError(QStringLiteral("Open ") + path, code);
	return Wim(wim, wimlib_free);
}

void copyFolder(const QString &from, const QString &to, Reporter &reporter)
{
	QDir().mkpath(to);
	const auto entries = QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
	for (const auto &entry : entries) {
		reporter.checkCancelled();
		const auto target = to + QLatin1Char('/') + entry.fileName();
		if (entry.isDir()) {
			copyFolder(entry.filePath(), target, reporter);
		} else {
			QFile::remove(target);
			if (!QFile::copy(entry.filePath(), target))
				throw makeError("drive", QStringLiteral("Copy %1").arg(target));
		}
	}
}

// Describes a GPT partition the way the boot manager expects it.
QByteArray deviceElement(Target &target, int partition)
{
	const auto sector = target.sectorSize();
	const auto header = target.read(sector, sector);
	const auto tableStart = qFromLittleEndian<quint64>(header.constData() + 72);
	const auto entrySize = qFromLittleEndian<quint32>(header.constData() + 84);
	if (!header.startsWith("EFI PART") || entrySize < 128 || entrySize > 4096)
		throw makeError("internal", QStringLiteral("The drive has no GPT"));
	const auto disk = header.mid(56, 16);
	const auto table = target.read(tableStart * sector, qint64(entrySize) * partition);
	const auto unique = table.mid(qint64(entrySize) * (partition - 1) + 16, 16);
	return QByteArray(16, '\0') + QByteArray::fromHex("06000000000000004800000000000000") + unique + QByteArray(8, '\0') + disk
		+ QByteArray(16, '\0');
}

class BootStore
{
public:
	explicit BootStore(const QString &path) : mRegistry(path) {}
	Registry &registry() { return mRegistry; }
	void create(const QString &object, quint32 type)
	{
		mRegistry.setNumber(mRegistry.key({QStringLiteral("Objects"), object, QStringLiteral("Description")}), QStringLiteral("Type"), type);
	}
	hive_node_h element(const QString &object, const char *type)
	{
		return mRegistry.key({QStringLiteral("Objects"), object, QStringLiteral("Elements"), QString::fromLatin1(type)});
	}
	void text(const QString &object, const char *type, const QString &value) { mRegistry.setText(element(object, type), Element, value); }
	void texts(const QString &object, const char *type, const QStringList &value) { mRegistry.setTexts(element(object, type), Element, value); }
	void bytes(const QString &object, const char *type, const QByteArray &value) { mRegistry.setBytes(element(object, type), Element, value); }

private:
	const QString Element = QStringLiteral("Element");
	Registry mRegistry;
};

// The template is part of every Windows. It holds the shared settings and models for the entries, which are replaced here.
void createBootStore(const QString &path, const QByteArray &windowsDevice, const QByteArray &efiDevice, const QString &name, const QString &language)
{
	BootStore store(path);
	auto &registry = store.registry();
	const QStringList models = {
		QStringLiteral("{0c334284-9a41-4de1-99b3-a7e87e8ff07e}"), QStringLiteral("{466f5a88-0af2-4f76-9038-095b170dc21c}"),
		QStringLiteral("{7254a080-1510-4e85-ac0f-e7fb3d444736}"), QStringLiteral("{98b02a23-0674-4ce7-bdad-e0a15a8ff97b}"),
		QStringLiteral("{a1943bbc-ea85-487c-97c7-c9ede908a38a}"), QStringLiteral("{b012b84d-c47c-4ed5-b722-c0c42163e569}"),
		QStringLiteral("{b2721d73-1db4-4c62-bf78-c548a880142d}"), QStringLiteral("{cbd971bf-b7b8-4885-951a-fa03044f5d71}")};
	for (const auto &model : models)
		registry.remove(registry.find({QStringLiteral("Objects"), model}));
	const auto objects = registry.children(registry.key({QStringLiteral("Objects")}));
	for (const auto &object : objects) {
		// Elements that start with 4 only tell how to use the template.
		const auto elements = registry.children(registry.key({QStringLiteral("Objects"), object, QStringLiteral("Elements")}));
		for (const auto &element : elements) {
			if (element.startsWith(QLatin1Char('4')))
				registry.remove(registry.find({QStringLiteral("Objects"), object, QStringLiteral("Elements"), element}));
		}
	}
	const auto description = registry.key({QStringLiteral("Description")});
	registry.setText(description, QStringLiteral("KeyName"), QStringLiteral("BCD00000000"));
	registry.setNumber(description, QStringLiteral("System"), 1);
	registry.setNumber(description, QStringLiteral("TreatAsSystem"), 1);

	const auto loader = QUuid::createUuid().toString();
	const auto resume = QUuid::createUuid().toString();
	const auto yes = QByteArray("\1", 1);
	const auto no = QByteArray("\0", 1);
	const auto allowedSettings = QByteArray::fromHex("7500001500000000");

	store.create(resume, 0x10200004);
	store.bytes(resume, "11000001", windowsDevice);
	store.text(resume, "12000002", QStringLiteral("\\Windows\\system32\\winresume.efi"));
	store.text(resume, "12000004", QStringLiteral("Windows Resume Application"));
	store.text(resume, "12000005", language);
	store.texts(resume, "14000006", {ResumeSettings});
	store.bytes(resume, "16000060", yes);
	store.bytes(resume, "17000077", allowedSettings);
	store.bytes(resume, "21000001", windowsDevice);
	store.text(resume, "22000002", QStringLiteral("\\hiberfil.sys"));
	store.bytes(resume, "25000008", QByteArray::fromHex("0100000000000000"));

	store.create(loader, 0x10200003);
	store.bytes(loader, "11000001", windowsDevice);
	store.text(loader, "12000002", QStringLiteral("\\Windows\\system32\\winload.efi"));
	store.text(loader, "12000004", name);
	store.text(loader, "12000005", language);
	store.texts(loader, "14000006", {LoaderSettings});
	// The recovery environment expects an internal disk.
	store.bytes(loader, "16000009", no);
	store.bytes(loader, "16000060", yes);
	store.bytes(loader, "17000077", allowedSettings);
	store.bytes(loader, "21000001", windowsDevice);
	store.text(loader, "22000002", QStringLiteral("\\Windows"));
	store.text(loader, "23000003", resume);
	store.bytes(loader, "25000020", QByteArray(8, '\0'));
	store.bytes(loader, "250000c2", QByteArray::fromHex("0100000000000000"));

	store.bytes(BootManager, "11000001", efiDevice);
	store.text(BootManager, "12000002", QStringLiteral("\\EFI\\Microsoft\\Boot\\bootmgfw.efi"));
	store.text(BootManager, "12000005", language);
	store.text(BootManager, "23000003", loader);
	store.text(BootManager, "23000006", resume);
	store.texts(BootManager, "24000001", {loader});
	store.bytes(BootManager, "25000004", QByteArray::fromHex("1e00000000000000"));
	registry.save();
}

} // namespace

void customizeSetup(const Job &job, const QString &root, const QString &workFolder, FileCopier &files, Reporter &reporter)
{
	const auto bypass = job.options.windows.bypassRequirements;
	const auto silent = job.options.windows.silentInstall;
	if (bypass || silent) {
		const auto wimPath = QStringLiteral("sources/boot.wim");
		const auto hive = workFolder + QStringLiteral("/SYSTEM");
		const auto answers = workFolder + QStringLiteral("/Autounattend.xml");
		const auto check = workFolder + QStringLiteral("/lifus-disks.cmd");
		WimProgress progress {reporter};
		const auto wim = openWim(root + QLatin1Char('/') + wimPath, WIMLIB_OPEN_FLAG_WRITE_ACCESS, progress);
		wimlib_wim_info info;
		wimlib_get_wim_info(wim.get(), &info);
		// The setup is the second image. Unofficial ones may only have one.
		const auto index = info.image_count >= 2 ? 2 : 1;
		auto code = 0;
		if (bypass) {
			const char *hivePath = "/Windows/System32/config/SYSTEM";
			code = wimlib_extract_paths(wim.get(), index, QFile::encodeName(workFolder).constData(), &hivePath, 1,
				WIMLIB_EXTRACT_FLAG_NO_ACLS | WIMLIB_EXTRACT_FLAG_NO_PRESERVE_DIR_STRUCTURE);
			if (code != 0)
				throw wimError(QStringLiteral("Read the registry of the setup"), code);
			{
				Registry registry(hive);
				const auto key = registry.key({QStringLiteral("Setup"), QStringLiteral("LabConfig")});
				for (const auto &name : {QStringLiteral("BypassTPMCheck"), QStringLiteral("BypassSecureBootCheck"), QStringLiteral("BypassRAMCheck")})
					registry.setNumber(key, name, 1);
				registry.save();
			}
			code = wimlib_add_tree(wim.get(), index, QFile::encodeName(hive).constData(), hivePath, WIMLIB_ADD_FLAG_NO_ACLS);
		}
		if (code == 0 && silent) {
			// Only answers that are here from the start can choose the disk. The setup keeps them for the later steps.
			writeFile(answers, job.unattend.toUtf8());
			code = wimlib_add_tree(wim.get(), index, QFile::encodeName(answers).constData(), "/Autounattend.xml", WIMLIB_ADD_FLAG_NO_ACLS);
			writeFile(check, job.diskCheck.toUtf8());
			if (code == 0)
				code = wimlib_add_tree(wim.get(), index, QFile::encodeName(check).constData(), "/lifus-disks.cmd", WIMLIB_ADD_FLAG_NO_ACLS);
		}
		// Compacting keeps the file in one piece, which the NTFS driver of some firmware needs.
		if (code == 0)
			code = wimlib_overwrite(wim.get(), WIMLIB_WRITE_FLAG_UNSAFE_COMPACT, 0);
		if (code != 0)
			throw wimError(QStringLiteral("Change the setup"), code);
		QFile::remove(hive);
		QFile::remove(answers);
		QFile::remove(check);
		files.record(root, wimPath.toUtf8());
		if (bypass)
			reporter.log(QStringLiteral("The setup skips the checks for TPM, Secure Boot and RAM"));
		if (silent)
			reporter.log(QStringLiteral("The setup erases the first disk and installs Windows without questions"));
	}
	if (!job.unattend.isEmpty() && !silent) {
		// The setup copies this folder to C:\Windows.
		const auto folder = QStringLiteral("sources/$OEM$/$$/Panther");
		QDir(root).mkpath(folder);
		writeFile(root + QLatin1Char('/') + folder + QStringLiteral("/unattend.xml"), job.unattend.toUtf8());
		files.record(root, folder.toUtf8() + "/unattend.xml");
		reporter.log(QStringLiteral("Added the answer file for the setup"));
	}
}

void applyWindows(const QString &wimPath, int edition, const QString &partition, Reporter &reporter)
{
	const Descriptor device(::open(partition.toLatin1().constData(), O_RDONLY | O_CLOEXEC));
	const Descriptor source(::open(QFile::encodeName(wimPath).constData(), O_RDONLY | O_CLOEXEC));
	WimProgress progress {reporter, device.get(), source.get()};
	const auto wim = openWim(wimPath, 0, progress);
	const auto code = wimlib_extract_image(wim.get(), edition, partition.toLatin1().constData(), WIMLIB_EXTRACT_FLAG_NTFS);
	if (code != 0)
		throw wimError(QStringLiteral("Unpack Windows"), code);
	if (fsync(device.get()) != 0)
		throw driveError(QStringLiteral("Write the last data"));
}

void makeBootable(const Job &job, Target &target, const QString &windows, const QString &efi, Reporter &reporter)
{
	const auto boot = efi + QStringLiteral("/EFI/Microsoft/Boot");
	copyFolder(windows + QStringLiteral("/Windows/Boot/EFI"), boot, reporter);
	copyFolder(windows + QStringLiteral("/Windows/Boot/Fonts"), boot + QStringLiteral("/Fonts"), reporter);
	copyFolder(windows + QStringLiteral("/Windows/Boot/Resources"), boot + QStringLiteral("/Resources"), reporter);
	QDir().mkpath(efi + QStringLiteral("/EFI/Boot"));
	if (!QFile::copy(boot + QStringLiteral("/bootmgfw.efi"), efi + QStringLiteral("/EFI/Boot/bootx64.efi")))
		throw makeError("drive", QStringLiteral("Copy the boot manager"));

	const auto language = job.image.windowsLanguage.isEmpty() ? QStringLiteral("en-US") : job.image.windowsLanguage;
	const auto store = boot + QStringLiteral("/BCD");
	if (!QFile::copy(windows + QStringLiteral("/Windows/System32/config/BCD-Template"), store))
		throw makeError("image", QStringLiteral("This Windows has no BCD-Template"));
	QFile::setPermissions(store, QFile::ReadOwner | QFile::WriteOwner);
	createBootStore(store, deviceElement(target, 3), deviceElement(target, 1), job.image.system.section(QLatin1Char(' '), 0, 1), language);
	reporter.log(QStringLiteral("Created the boot configuration"));

	// Windows leaves the internal disks of the PC alone unless they are turned on by hand.
	Registry registry(windows + QStringLiteral("/Windows/System32/config/SYSTEM"));
	registry.setNumber(registry.key({QStringLiteral("ControlSet001"), QStringLiteral("Services"), QStringLiteral("partmgr"),
		QStringLiteral("Parameters")}), QStringLiteral("SanPolicy"), 4);
	registry.save();

	if (!job.unattend.isEmpty()) {
		const auto folder = windows + QStringLiteral("/Windows/Panther");
		QDir().mkpath(folder);
		writeFile(folder + QStringLiteral("/unattend.xml"), job.unattend.toUtf8());
	}
}

} // namespace lifus
