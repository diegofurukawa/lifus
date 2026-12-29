// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Messages.h"

#include "core/Format.h"

#include <QCoreApplication>
#include <QDir>

namespace lifus {

namespace {

struct Messages
{
	Q_DECLARE_TR_FUNCTIONS(Messages)

public:
	static QString step(const QString &id, const Job &job);
	static ResultInfo success(const Job &job);
	static ResultInfo error(const Job &job, const HelperError &error, int percent);
	static QString drive(const Job &job, const QString &drive, const HelperError &error, int percent);
	static ResultInfo several(const Job &job, const QHash<QString, HelperError> &outcomes, const QHash<QString, int> &percents);
};

QString Messages::step(const QString &id, const Job &job)
{
	if (id == QLatin1String("prepare"))
		return tr("Prepare the drive");
	if (id == QLatin1String("badblocks"))
		return tr("Search for bad blocks");
	if (id == QLatin1String("write"))
		return tr("Write the image");
	if (id == QLatin1String("collect"))
		return job.options.mode == WriteMode::WindowsToGo ? tr("Unpack Windows on this PC") : tr("Collect the files on this PC");
	if (id == QLatin1String("copy"))
		return job.options.mode == WriteMode::WindowsToGo ? tr("Write Windows to the drive") : tr("Write the files to the drive");
	if (id == QLatin1String("format"))
		return tr("Format the drive");
	if (id == QLatin1String("customize"))
		return tr("Customize Windows");
	if (id == QLatin1String("boot"))
		return tr("Add the start files");
	if (id == QLatin1String("verify"))
		return tr("Check the drive");
	if (id == QLatin1String("save"))
		return tr("Read the drive");
	return id;
}

ResultInfo Messages::success(const Job &job)
{
	const auto &image = job.image;
	const auto &options = job.options;
	ResultInfo result;
	if (job.action == Job::Action::Save) {
		result.title = tr("The drive was saved");
		result.message = tr("The file is %1. To restore it, choose it as the image.").arg(QDir::toNativeSeparators(job.saveTo));
		return result;
	}
	if (image.kind == SourceKind::Format) {
		result.title = tr("The drive is formatted");
		result.message = tr("It is empty and ready for your files.");
		return result;
	}

	const auto name = image.kind == SourceKind::FreeDos ? QStringLiteral("FreeDOS") : image.system;
	const auto isToGo = options.mode == WriteMode::WindowsToGo;
	const auto isRaw = options.mode == WriteMode::Raw;
	result.title = tr("The drive is ready");
	result.message = options.verify && !isToGo ? tr("%1 was written and checked.").arg(name) : tr("%1 was written.").arg(name);
	result.listTitle = image.kind == SourceKind::Windows && !isToGo ? tr("To install it") : tr("To start it");
	if (options.validateUefi && !isRaw && !isToGo)
		result.message += QLatin1Char(' ') + tr("On a PC with UEFI it checks its files first, so the start takes longer.");
	if (options.windows.silentInstall)
		result.message += QLatin1Char(' ') + tr("Careful: it erases the disk of the PC without asking. Disconnect the other disks first.");
	result.ordered = true;
	result.list = QStringList {tr("Eject the drive and plug it into the other PC."),
		tr("Turn the PC on and press the boot menu key, usually F12, F11, F8 or Esc.")};
	const auto biosOnly = image.kind == SourceKind::FreeDos || (isRaw ? image.rawBootsBios && !image.rawBootsUefi :
		!image.bootsUefi || options.biosOnly);
	const auto uefiOnly = isRaw ? image.rawBootsUefi && !image.rawBootsBios :
		!image.bootsBios || options.scheme == PartitionScheme::Gpt;
	if (biosOnly)
		result.list.append(tr("Choose the USB drive in the list. It only starts on PCs with BIOS or with CSM turned on."));
	else if (uefiOnly)
		result.list.append(tr("Choose the USB drive in the list. If it appears twice, use the UEFI entry."));
	else
		result.list.append(tr("Choose the USB drive in the list."));
	if (isToGo)
		result.list.append(tr("The first start prepares Windows and takes several minutes. The disks of the PC stay offline."));
	return result;
}

ResultInfo Messages::error(const Job &job, const HelperError &error, int percent)
{
	const auto &code = error.code;
	const auto isSave = job.action == Job::Action::Save;
	const auto incomplete = isSave ? QString() : QLatin1Char(' ') + tr("The drive is incomplete and cannot start a PC.");
	const QStringList otherPort = {tr("Plug the drive directly into the PC, without a hub or extension."), tr("Use another USB port.")};
	ResultInfo result;
	result.success = false;
	result.title = isSave ? tr("Saving stopped at %1%").arg(percent) :
		job.image.kind == SourceKind::Format ? tr("Formatting stopped at %1%").arg(percent) : tr("Writing stopped at %1%").arg(percent);
	result.listTitle = tr("What to try");

	if (code == QLatin1String("cancelled")) {
		result.title = isSave ? tr("Saving was cancelled") : tr("Writing was cancelled");
		result.message = isSave ? tr("The unfinished file was removed. The drive did not change.") :
			tr("The drive is incomplete. Write or format it again before you use it.");
	} else if (code == QLatin1String("unplugged")) {
		result.message = tr("The drive was unplugged or stopped responding.") + incomplete;
		result.list = otherPort;
	} else if (code == QLatin1String("drive")) {
		result.message = tr("The drive reported an error.") + incomplete;
		result.list = otherPort;
		result.list.append(tr("If it fails again, search the drive for bad blocks under Advanced."));
	} else if (code == QLatin1String("verify")) {
		result.message = tr("The drive does not hold what was written. It is probably worn out.");
		result.list = otherPort;
		result.list.append(tr("Use another drive."));
	} else if (code == QLatin1String("bad-blocks")) {
		result.message = tr("The drive has %1 damaged blocks. Do not use it for anything important.")
			.arg(error.values.value(QLatin1String("count")).toVariant().toULongLong());
		result.list = QStringList {tr("Use another drive.")};
	} else if (code == QLatin1String("fake-size")) {
		result.message = tr("The drive is a fake. It claims to hold %1 but only holds about %2. Files beyond that are lost.")
			.arg(humanSize(job.device.size), humanSize(error.values.value(QLatin1String("size")).toVariant().toULongLong()));
		result.list = QStringList {tr("Use another drive, and ask the seller for your money back.")};
	} else if (code == QLatin1String("changed")) {
		result.title = tr("The drive changed");
		result.message = tr("It is no longer the drive you chose, so nothing was written.");
		result.list = QStringList {tr("Choose the drive again and check its name.")};
	} else if (code == QLatin1String("protected")) {
		result.title = tr("This drive is protected");
		result.message = tr("It is in use by the system or holds the chosen image, so nothing was written.");
		result.list = QStringList {tr("Choose another drive."), tr("Or copy the image to the disk of this PC first.")};
	} else if (code == QLatin1String("busy")) {
		result.title = tr("The drive is in use");
		result.message = tr("Another program has files open on it. Nothing was written.");
		result.list = QStringList {tr("Close the programs and folders that use the drive, then try again.")};
	} else if (code == QLatin1String("read-only")) {
		result.title = tr("The drive is write-protected");
		result.message = tr("Nothing was written.");
		result.list = QStringList {tr("Look for a small lock switch on the drive or on the card adapter."), tr("Use another drive.")};
	} else if (code == QLatin1String("too-large") || code == QLatin1String("space")) {
		result.title = tr("The image does not fit");
		result.message = tr("%1 needs more space than this drive has.").arg(job.image.system) + incomplete;
		result.list = QStringList {tr("Use a larger drive.")};
		if (job.options.persistence > 0)
			result.list.prepend(tr("Choose less space for persistence."));
	} else if (code == QLatin1String("image-open")) {
		result.title = tr("The image could not be opened");
		result.message = tr("Nothing was written.");
		result.list = QStringList {tr("Check that the file still exists and that you may read it.")};
	} else if (code == QLatin1String("image") || code == QLatin1String("wim")) {
		result.message = tr("The image is damaged or could not be read.") + incomplete;
		result.list = QStringList {tr("Compare the checksum of the image with the one on the download page. It is in the menu."), tr("Download the image again.")};
	} else if (code == QLatin1String("output")) {
		result.title = tr("The file could not be saved");
		result.message = tr("You may not write to this folder.");
		result.list = QStringList {tr("Choose another folder.")};
	} else if (code == QLatin1String("output-space")) {
		result.message = tr("The disk with the file is full. The unfinished file was removed.");
		result.list = QStringList {tr("Choose another disk, or save as .img.zst to use less space.")};
	} else if (code == QLatin1String("tool-missing")) {
		result.message = tr("The program %1 is missing.").arg(error.values.value(QLatin1String("tool")).toString());
		result.list = QStringList {tr("Install it with the package manager of your system, then try again.")};
	} else if (code == QLatin1String("needs-gpt")) {
		result.title = tr("The drive is too large for MBR");
		result.message = tr("Nothing was written.");
		result.list = QStringList {tr("Choose GPT under Advanced.")};
	} else if (code == QLatin1String("no-agent")) {
		result.title = tr("The password could not be asked for");
		result.message = tr("Your desktop has no program that asks for the administrator password. Nothing was written.");
		result.list = QStringList {tr("Install and start a polkit agent, such as polkit-gnome or lxpolkit.")};
	} else if (code == QLatin1String("no-pkexec")) {
		result.title = tr("The program pkexec is missing");
		result.message = tr("LiFus needs it to ask for the administrator password. Nothing was written.");
		result.list = QStringList {tr("Install the package pkexec or polkit.")};
	} else {
		result.message = tr("Something unexpected happened. The log has the details.") + incomplete;
		result.list = QStringList {tr("Try again."), tr("If it fails again, save the log and report it on the project page.")};
	}
	return result;
}

QString Messages::drive(const Job &job, const QString &drive, const HelperError &error, int percent)
{
	if (error.code.isEmpty())
		return tr("Ready");
	auto single = job;
	for (const auto &device : job.devices) {
		if (device.path == drive)
			single.device = device;
	}
	const auto result = Messages::error(single, error, percent);
	return result.title + QStringLiteral(". ") + result.message;
}

ResultInfo Messages::several(const Job &job, const QHash<QString, HelperError> &outcomes, const QHash<QString, int> &percents)
{
	auto ready = 0;
	auto cancelled = 0;
	for (const auto &outcome : outcomes) {
		ready += outcome.code.isEmpty();
		cancelled += outcome.code == QLatin1String("cancelled");
	}
	ResultInfo result;
	if (ready == job.devices.size()) {
		result = success(job);
		result.title = tr("%1 drives are ready").arg(ready);
		return result;
	}
	if (cancelled == job.devices.size()) {
		result = error(job, {QStringLiteral("cancelled"), {}, {}}, 0);
		result.message = tr("The drives are incomplete. Write or format them again before you use them.");
		return result;
	}
	result.success = false;
	result.partial = ready > 0;
	result.title = ready > 0 ? tr("%1 of %2 drives are ready").arg(ready).arg(job.devices.size()) : tr("No drive is ready");
	result.message = ready > 0 ? tr("You can use the ones that are ready. Write or format the others again.") : QString();
	result.listTitle = tr("Drives");
	for (const auto &device : job.devices)
		result.list.append(tr("%1 (%2): %3", "name (path): result").arg(device.name, device.path,
			drive(job, device.path, outcomes.value(device.path), percents.value(device.path))));
	return result;
}

} // namespace

QString stepName(const QString &id, const Job &job)
{
	return Messages::step(id, job);
}

ResultInfo successMessage(const Job &job)
{
	return Messages::success(job);
}

ResultInfo errorMessage(const Job &job, const HelperError &error, int percent)
{
	return Messages::error(job, error, percent);
}

QString driveResult(const Job &job, const QString &drive, const HelperError &error, int percent)
{
	return Messages::drive(job, drive, error, percent);
}

ResultInfo severalMessage(const Job &job, const QHash<QString, HelperError> &outcomes, const QHash<QString, int> &percents)
{
	return Messages::several(job, outcomes, percents);
}

} // namespace lifus
