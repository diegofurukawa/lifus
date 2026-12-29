// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/OptionsCard.h"

#include "core/Format.h"
#include "core/LayoutPlan.h"
#include "core/Unattend.h"
#include "gui/Theme.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSlider>

namespace lifus {

namespace {

// The slider works in steps of 100 MB.
const quint64 PersistenceStep = 100 * MB;
// Windows needs room for its page file and updates.
const quint64 ToGoReserve = 8 * GB;

} // namespace

OptionsCard::OptionsCard(QWidget *parent) :
	Card(3, parent),
	mWindowsView(createWindowsView()),
	mLinuxView(createLinuxView()),
	mAdvancedView(createAdvancedView())
{
	mSeparator = new QFrame;
	mSeparator->setObjectName(QStringLiteral("separator"));
	mSeparator->setFixedHeight(1);

	mAdvancedButton = makeButton(tr("Advanced"), "disclosure");
	mAdvancedButton->setCheckable(true);
	mAdvancedSummary = makeLabel({}, "muted");
	auto advancedHeader = new QHBoxLayout;
	advancedHeader->addWidget(mAdvancedButton);
	advancedHeader->addStretch();
	advancedHeader->addWidget(mAdvancedSummary);

	content()->addWidget(mWindowsView);
	content()->addWidget(mLinuxView);
	content()->addWidget(mSeparator);
	content()->addLayout(advancedHeader);
	content()->addWidget(mAdvancedView);

	connect(mWindowsMode, &SegmentedControl::changed, this, &OptionsCard::refresh);
	connect(mLinuxMode, &SegmentedControl::changed, this, &OptionsCard::refresh);
	connect(mPersistence, &QSlider::valueChanged, this, &OptionsCard::refresh);
	for (auto combo : {mScheme, mFileSystem, mEdition})
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OptionsCard::refresh);
	for (auto toggle : {mLocalAccount, mVerify, mNoDataCollection, mRegion, mSilentInstall})
		connect(toggle, &QCheckBox::toggled, this, &OptionsCard::refresh);
	connect(mAccountName, &QLineEdit::textChanged, this, &OptionsCard::refresh);
	connect(mLocalAccount, &QCheckBox::clicked, this, [this](bool checked) {
		if (checked)
			mAccountName->setFocus();
	});
	connect(mAdvancedButton, &QPushButton::toggled, this, [this](bool expanded) {
		refresh();
		if (expanded)
			emit advancedOpened();
	});
	connect(&Theme::instance(), &Theme::changed, this, &OptionsCard::refresh);
}

QWidget *OptionsCard::createWindowsView()
{
	auto view = new QWidget;
	auto layout = new QVBoxLayout(view);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	mWindowsMode = new SegmentedControl;
	mWindowsMode->addSegment(tr("Install on a PC"), int(WriteMode::Extract), tr("Starts the Windows setup"));
	mWindowsMode->addSegment(tr("Windows To Go"), int(WriteMode::WindowsToGo), tr("Windows runs from the drive itself"));
	mEditionView = new QWidget;
	auto edition = new QHBoxLayout(mEditionView);
	edition->setContentsMargins(0, 4, 0, 0);
	edition->setSpacing(12);
	mEdition = new QComboBox;
	mEdition->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	auto editionLabel = makeLabel(tr("Edition"));
	editionLabel->setBuddy(mEdition);
	edition->addWidget(editionLabel);
	edition->addWidget(mEdition, 1);
	mBypassRequirements = new ToggleRow(tr("Skip the TPM, Secure Boot and RAM requirements"));
	mNoOnlineAccount = new ToggleRow(tr("Skip the Microsoft account"));
	mNoDataCollection = new ToggleRow(tr("Turn off data collection"));
	mLocalAccount = new ToggleRow(tr("Create a local account"));
	mAccountName = new QLineEdit;
	mAccountName->setPlaceholderText(tr("Account name"));
	mAccountName->setAccessibleName(tr("Account name"));
	mAccountName->setMaxLength(20);
	mRegion = new ToggleRow(tr("Use the language and time zone of this PC"));
	mNoBitLocker = new ToggleRow(tr("Turn off BitLocker encryption"));
	mRemoveExtras = new ToggleRow(tr("Remove Copilot, Teams and OneDrive"));
	mSilentInstall = new ToggleRow(tr("Erase the PC and install without any question"));
	for (auto toggle : {mBypassRequirements, mNoOnlineAccount, mNoDataCollection})
		toggle->setChecked(true);

	layout->addWidget(mWindowsMode);
	layout->addSpacing(6);
	layout->addWidget(mEditionView);
	layout->addWidget(mBypassRequirements);
	layout->addWidget(mNoOnlineAccount);
	layout->addWidget(mNoDataCollection);
	layout->addWidget(mLocalAccount);
	layout->addWidget(mAccountName);
	layout->addWidget(mRegion);
	layout->addWidget(mNoBitLocker);
	layout->addWidget(mRemoveExtras);
	layout->addWidget(mSilentInstall);
	return view;
}

QWidget *OptionsCard::createLinuxView()
{
	auto view = new QWidget;
	auto layout = new QVBoxLayout(view);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(10);

	mLinuxMode = new SegmentedControl;
	mLinuxMode->addSegment(tr("Copy files (ISO)"), int(WriteMode::Extract));
	mLinuxMode->addSegment(tr("Exact copy (DD)"), int(WriteMode::Raw));
	mLinuxModeHint = makeLabel({}, "muted");
	mLinuxModeHint->setWordWrap(true);

	mPersistenceView = new QWidget;
	auto persistence = new QVBoxLayout(mPersistenceView);
	persistence->setContentsMargins(0, 4, 0, 0);
	persistence->setSpacing(6);
	auto header = new QHBoxLayout;
	mPersistenceValue = makeLabel({}, "strong");
	header->addWidget(makeLabel(tr("Persistence")));
	header->addStretch();
	header->addWidget(mPersistenceValue);
	mPersistence = new QSlider(Qt::Horizontal);
	mPersistence->setAccessibleName(tr("Persistence"));
	mPersistence->setMinimumHeight(24);
	auto hint = makeLabel(tr("Space that keeps files and settings between restarts"), "muted");
	hint->setWordWrap(true);
	persistence->addLayout(header);
	persistence->addWidget(mPersistence);
	persistence->addWidget(hint);

	layout->addWidget(mLinuxMode);
	layout->addWidget(mLinuxModeHint);
	layout->addWidget(mPersistenceView);
	return view;
}

void OptionsCard::addField(QGridLayout *layout, int row, int column, const QString &title, QWidget *field)
{
	auto cell = new QVBoxLayout;
	cell->setSpacing(4);
	auto label = makeLabel(title, "muted");
	label->setBuddy(field);
	cell->addWidget(label);
	cell->addWidget(field);
	layout->addLayout(cell, row, column);
}

QWidget *OptionsCard::createAdvancedView()
{
	auto view = new QWidget;
	auto outer = new QVBoxLayout(view);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(10);

	mScheme = new QComboBox;
	mTarget = new QComboBox;
	mFileSystem = new QComboBox;
	mCluster = new QComboBox;
	mBadBlocks = new QComboBox;
	mLabel = new QLineEdit;
	mLabel->setMaxLength(32);

	mScheme->addItem(QStringLiteral("GPT"), int(PartitionScheme::Gpt));
	mScheme->addItem(QStringLiteral("MBR"), int(PartitionScheme::Mbr));
	mTarget->setToolTip(tr("Follows the partition scheme. With MBR, a Windows drive can be limited to BIOS for old PCs."));
	// Only the user causes this signal, not the code that fills in the choices.
	connect(mTarget, QOverload<int>::of(&QComboBox::activated), this, [this] {
		mBiosOnly = mTarget->currentData().toBool();
		refresh();
	});
	mCluster->addItem(tr("Automatic"), 0);
	for (const auto size : {4, 8, 16, 32, 64})
		mCluster->addItem(tr("%1 KB").arg(size), size * 1024);
	mBadBlocks->addItem(tr("Do not search"), 0);
	mBadBlocks->addItem(tr("1 pass"), 1);
	for (auto passes = 2; passes <= 4; ++passes)
		mBadBlocks->addItem(tr("%1 passes").arg(passes), passes);

	mLayoutFields = new QWidget;
	auto fields = new QGridLayout(mLayoutFields);
	fields->setContentsMargins(0, 0, 0, 0);
	fields->setHorizontalSpacing(12);
	fields->setVerticalSpacing(10);
	fields->setColumnStretch(0, 1);
	fields->setColumnStretch(1, 1);
	addField(fields, 0, 0, tr("Partition scheme"), mScheme);
	addField(fields, 0, 1, tr("Starts on"), mTarget);
	addField(fields, 1, 0, tr("Drive name"), mLabel);
	addField(fields, 1, 1, tr("File system"), mFileSystem);
	addField(fields, 2, 0, tr("Cluster size"), mCluster);
	addField(fields, 2, 1, tr("Search for bad blocks"), mBadBlocks);
	mVerify = new ToggleRow(tr("Check the drive after writing"));
	mVerify->setChecked(true);

	mDriveView = new QWidget;
	auto drive = new QVBoxLayout(mDriveView);
	drive->setContentsMargins(0, 0, 0, 0);
	drive->setSpacing(0);
	mOldBiosFixes = new ToggleRow(tr("Fixes for old BIOSes"));
	drive->addWidget(makeLabel(tr("Advanced drive properties"), "strong"));
	drive->addWidget(mOldBiosFixes);
	mValidateUefi = new ToggleRow(tr("Check the files at each start (UEFI)"));
	drive->addWidget(mValidateUefi);

	outer->addWidget(mLayoutFields);
	outer->addWidget(mDriveView);
	outer->addWidget(mVerify);
	mSkipUnused = new ToggleRow(tr("Skip the free space of the image"));
	mSkipUnused->setChecked(true);
	mSkipUnused->setToolTip(tr("Faster. Old data of the drive may remain in the places that the image does not use."));
	outer->addWidget(mSkipUnused);
	return view;
}

void OptionsCard::setSource(const ImageInfo &image, const DeviceInfo &device)
{
	const auto isNew = image.kind != mImage.kind || image.fileName != mImage.fileName;
	mImage = image;
	mDeviceSize = device.size;
	mMaxPersistence = maxPersistence(device, image);
	{
		const QSignalBlocker blocker(mPersistence);
		mPersistence->setRange(0, int(mMaxPersistence / PersistenceStep));
	}
	if (isNew)
		fillChoices();
	refresh();
}

void OptionsCard::fillChoices()
{
	const QSignalBlocker fileSystemBlocker(mFileSystem);
	const QSignalBlocker schemeBlocker(mScheme);
	const QSignalBlocker persistenceBlocker(mPersistence);

	QVector<FileSystem> fileSystems;
	switch (mImage.kind) {
	case SourceKind::Windows: fileSystems = {FileSystem::Ntfs}; break;
	case SourceKind::Linux: fileSystems = mImage.needsNtfs ? QVector<FileSystem> {FileSystem::Ntfs} :
		mImage.canUseNtfs ? QVector<FileSystem> {FileSystem::Fat32, FileSystem::Ntfs} : QVector<FileSystem> {FileSystem::Fat32}; break;
	case SourceKind::FreeDos: fileSystems = {FileSystem::Fat32}; break;
	case SourceKind::Format: fileSystems = {FileSystem::ExFat, FileSystem::Fat32, FileSystem::Ntfs, FileSystem::Ext4}; break;
	case SourceKind::None:
	case SourceKind::Raw: break;
	}
	mFileSystem->clear();
	for (const auto fileSystem : qAsConst(fileSystems))
		mFileSystem->addItem(fileSystemName(fileSystem), int(fileSystem));

	const auto useGpt = mImage.bootsUefi && (mImage.kind == SourceKind::Windows || !mImage.bootsBios);
	mScheme->setCurrentIndex(mScheme->findData(int(useGpt ? PartitionScheme::Gpt : PartitionScheme::Mbr)));
	mBiosOnly = false;
	mOldBiosFixes->setChecked(false);
	mValidateUefi->setChecked(false);
	mSilentInstall->setChecked(false);
	mPersistence->setValue(0);
	mWindowsMode->setCurrent(int(WriteMode::Extract));
	mLinuxMode->setCurrent(int(mImage.canBootAsIso && !mImage.prefersRaw ? WriteMode::Extract : WriteMode::Raw));
	mEdition->clear();
	for (const auto &edition : qAsConst(mImage.windowsEditions))
		mEdition->addItem(edition.name, edition.index);
	mLabel->setText(mImage.kind == SourceKind::Format ? QString() :
		mImage.kind == SourceKind::FreeDos ? QStringLiteral("FREEDOS") : mImage.system);
}

void OptionsCard::refresh()
{
	const auto kind = mImage.kind;
	const auto current = options();
	const auto raw = current.mode == WriteMode::Raw;
	// It never comes back on its own after one of its conditions was missing for a moment.
	if (mSilentInstall->isChecked() && !canBeSilent(current)) {
		mSilentInstall->setChecked(false);
		return;
	}
	setTitle(kind == SourceKind::Windows ? tr("Options for Windows") :
		kind == SourceKind::Linux ? tr("Options for Linux") : tr("Options"));

	// A Windows PE has no setup to customize, and older versions know none of the answers.
	const auto customizes = kind == SourceKind::Windows && !mImage.windowsInstallFile.isEmpty() && mImage.windowsBuild >= 10240;
	mWindowsView->setVisible(customizes);
	mEditionView->setVisible((current.mode == WriteMode::WindowsToGo || current.windows.silentInstall) && mEdition->count() > 1);
	mNoOnlineAccount->setVisible(isWindows11());
	mRemoveExtras->setVisible(isWindows11());
	mSilentInstall->setVisible(isWindows11() && current.mode == WriteMode::Extract);
	mSilentInstall->setEnabled(canBeSilent(current));
	mSilentInstall->setToolTip(canBeSilent(current) ? tr("The PC that starts from this drive loses everything on its disk, without a warning.") :
		tr("Needs a local account with a name, the language of this PC, no data collection, and GPT under Advanced"));
	mWindowsMode->setVisible(mImage.canRunFromDrive);
	// The setup checks the requirements. Windows To Go does not use the setup.
	mBypassRequirements->setVisible(current.mode != WriteMode::WindowsToGo && isWindows11());
	mAccountName->setVisible(mLocalAccount->isChecked());

	mLinuxView->setVisible(kind == SourceKind::Linux);
	mLinuxMode->setVisible(mImage.canBootAsIso && mImage.canBootAsRaw);
	const auto rawTarget = mImage.rawBootsBios && mImage.rawBootsUefi ? tr("BIOS and UEFI") :
		mImage.rawBootsBios ? tr("BIOS") : mImage.rawBootsUefi ? tr("UEFI") : QString();
	auto hint = !mImage.canBootAsIso ? tr("The drive becomes identical to the image. This system does not start in any other way.") :
		mImage.prefersRaw && raw && !mImage.needsNtfs ? tr("Recommended. The drive becomes identical to the image. The other mode lets you choose MBR or GPT under Advanced.") :
		mImage.prefersRaw && raw ? tr("Recommended. This image holds files that are too large for the other mode on some PCs.") :
		!mImage.canBootAsRaw || mImage.prefersRaw ? tr("The remaining space stays free for your files.") :
		raw ? tr("The drive becomes identical to the image. Use this if the other mode does not start.") :
		tr("Recommended. The remaining space stays free for your files.");
	if (raw && !rawTarget.isEmpty())
		hint += QLatin1Char(' ') + tr("Starts on PCs with %1.").arg(rawTarget);
	mLinuxModeHint->setText(hint);
	mPersistenceView->setVisible(!raw && mMaxPersistence > 0);
	mPersistenceValue->setText(current.persistence == 0 ? tr("Off") : humanSize(current.persistence));

	const auto isMbr = current.scheme == PartitionScheme::Mbr;
	const auto target = kind == SourceKind::Format ? tr("Nothing, files only") :
		kind == SourceKind::FreeDos || !mImage.bootsUefi || current.biosOnly ? tr("BIOS") : isMbr && mImage.bootsBios ? tr("BIOS and UEFI") : tr("UEFI");
	mTarget->clear();
	if (canLimitToBios()) {
		mTarget->addItem(tr("BIOS and UEFI"), false);
		mTarget->addItem(tr("Only BIOS (old PC)"), true);
		mTarget->setCurrentIndex(mBiosOnly ? 1 : 0);
	} else {
		mTarget->addItem(target);
	}
	mTarget->setEnabled(canLimitToBios());
	mDriveView->setVisible(kind != SourceKind::Format && !raw && current.mode != WriteMode::WindowsToGo);
	mOldBiosFixes->setEnabled(canFixOldBios());
	mOldBiosFixes->setToolTip(canFixOldBios() ? tr("Starts the partition earlier and adds a hidden one. Try this if an old PC does not find the drive.") :
		tr("Needs the partition scheme MBR and an image that starts on BIOS"));
	mValidateUefi->setEnabled(canValidateUefi(current));
	mValidateUefi->setToolTip(canValidateUefi(current) ? tr("Finds damaged files before the system starts. The start takes longer.") :
		tr("Needs a drive that starts on UEFI"));
	// MBR cannot address more than 2 TiB.
	const auto needsGpt = mDeviceSize > 2048ull * 1024 * MiB;
	const auto boots = kind == SourceKind::Windows || kind == SourceKind::Linux;
	if (needsGpt && isMbr && kind == SourceKind::Format) {
		mScheme->setCurrentIndex(mScheme->findData(int(PartitionScheme::Gpt)));
		return;
	}
	mScheme->setEnabled(kind != SourceKind::FreeDos && current.mode != WriteMode::WindowsToGo && !needsGpt
		&& (!boots || (mImage.bootsBios && mImage.bootsUefi)));
	mCluster->setEnabled(current.fileSystem != FileSystem::Ext4);
	mFileSystem->setEnabled(mFileSystem->count() > 1);
	mLayoutFields->setVisible(!raw);

	QStringList summary;
	if (raw) {
		if (!rawTarget.isEmpty())
			summary.append(rawTarget);
		summary.append(mVerify->isChecked() ? tr("Checked after writing") : tr("Not checked after writing"));
	} else {
		summary.append(isMbr ? QStringLiteral("MBR") : QStringLiteral("GPT"));
		if (kind != SourceKind::Format)
			summary.append(target);
		summary.append(mFileSystem->currentText());
	}
	mAdvancedSummary->setText(summary.join(QStringLiteral(", ")));
	// These fields are all there is to choose for a plain format, so nothing is hidden then.
	const auto isFormat = kind == SourceKind::Format;
	const auto expanded = mAdvancedButton->isChecked();
	mSeparator->setVisible(kind == SourceKind::Windows || kind == SourceKind::Linux);
	mAdvancedButton->setVisible(!isFormat);
	mAdvancedView->setVisible(expanded || isFormat);
	mAdvancedSummary->setVisible(!expanded && !isFormat);
	mSkipUnused->setVisible(raw && mImage.unusedSize > 0);
	mVerify->setVisible(!isFormat && current.mode != WriteMode::WindowsToGo);
	mAdvancedButton->setIcon(Theme::instance().icon(expanded ? QStringLiteral("disclosure-open") : QStringLiteral("disclosure-closed"),
		Theme::instance().colors().muted));
	emit changed();
}

bool OptionsCard::isWindows11() const
{
	return mImage.windowsBuild >= 22000;
}

bool OptionsCard::canLimitToBios() const
{
	return mImage.kind == SourceKind::Windows && WriteMode(mWindowsMode->current()) == WriteMode::Extract
		&& PartitionScheme(mScheme->currentData().toInt()) == PartitionScheme::Mbr && mImage.bootsBios && mImage.bootsUefi;
}

bool OptionsCard::canFixOldBios() const
{
	const auto extracts = mImage.kind == SourceKind::FreeDos || (mImage.kind == SourceKind::Windows && WriteMode(mWindowsMode->current()) == WriteMode::Extract)
		|| (mImage.kind == SourceKind::Linux && WriteMode(mLinuxMode->current()) == WriteMode::Extract);
	return extracts && mImage.bootsBios && PartitionScheme(mScheme->currentData().toInt()) == PartitionScheme::Mbr;
}

bool OptionsCard::canValidateUefi(const WriteOptions &options) const
{
	return (mImage.kind == SourceKind::Windows || mImage.kind == SourceKind::Linux) && options.mode == WriteMode::Extract
		&& mImage.bootsUefi && !options.biosOnly;
}

bool OptionsCard::canBeSilent(const WriteOptions &options) const
{
	return mImage.kind == SourceKind::Windows && options.mode == WriteMode::Extract && options.scheme == PartitionScheme::Gpt
		&& options.fileSystem == FileSystem::Ntfs && mImage.bootsUefi && canInstallSilently(options.windows, mImage);
}

QString OptionsCard::problem() const
{
	const auto edition = mEdition->currentIndex();
	if (options().mode == WriteMode::WindowsToGo && edition >= 0 && mDeviceSize > 0) {
		const auto needed = mImage.windowsEditions[edition].size + ToGoReserve;
		if (mDeviceSize < needed)
			return tr("Windows To Go needs a drive with at least %1").arg(humanSize(needed, 0));
	}
	const auto needsName = !mWindowsView->isHidden() && mLocalAccount->isChecked();
	return needsName ? accountNameProblem(mAccountName->text()) : QString();
}

QVector<QPair<QString, ToggleRow *>> OptionsCard::windowsToggles() const
{
	return {{QStringLiteral("bypassRequirements"), mBypassRequirements}, {QStringLiteral("noOnlineAccount"), mNoOnlineAccount},
		{QStringLiteral("noDataCollection"), mNoDataCollection}, {QStringLiteral("localAccount"), mLocalAccount},
		{QStringLiteral("region"), mRegion}, {QStringLiteral("noBitLocker"), mNoBitLocker}, {QStringLiteral("removeExtras"), mRemoveExtras}};
}

void OptionsCard::readSettings(const QSettings &settings)
{
	for (const auto &toggle : windowsToggles())
		toggle.second->setChecked(settings.value(QStringLiteral("windows/") + toggle.first, toggle.second->isChecked()).toBool());
	mAccountName->setText(settings.value(QStringLiteral("windows/accountName")).toString());
}

void OptionsCard::writeSettings(QSettings &settings) const
{
	for (const auto &toggle : windowsToggles())
		settings.setValue(QStringLiteral("windows/") + toggle.first, toggle.second->isChecked());
	settings.setValue(QStringLiteral("windows/accountName"), mAccountName->text().trimmed());
}

WriteOptions OptionsCard::options() const
{
	WriteOptions result;
	if (mImage.kind == SourceKind::Windows)
		result.mode = WriteMode(mWindowsMode->current());
	else if (mImage.kind == SourceKind::Linux)
		result.mode = WriteMode(mLinuxMode->current());
	else if (mImage.kind == SourceKind::Raw)
		result.mode = WriteMode::Raw;
	result.scheme = result.mode == WriteMode::WindowsToGo ? PartitionScheme::Gpt : PartitionScheme(mScheme->currentData().toInt());
	result.fileSystem = FileSystem(mFileSystem->currentData().toInt());
	result.label = mLabel->text();
	if (mImage.kind == SourceKind::Linux && result.mode == WriteMode::Extract)
		result.persistence = quint64(mPersistence->value()) * PersistenceStep;
	if (result.fileSystem != FileSystem::Ext4)
		result.clusterSize = mCluster->currentData().toUInt();
	result.badBlockPasses = mBadBlocks->currentData().toInt();
	result.verify = mVerify->isChecked();
	result.skipUnused = mSkipUnused->isChecked();
	result.biosOnly = canLimitToBios() && mBiosOnly;
	result.oldBiosFixes = canFixOldBios() && mOldBiosFixes->isChecked();
	result.validateUefi = canValidateUefi(result) && mValidateUefi->isChecked();
	if (mImage.kind == SourceKind::Windows && !mImage.windowsInstallFile.isEmpty() && mImage.windowsBuild >= 10240) {
		auto &windows = result.windows;
		const auto toGo = result.mode == WriteMode::WindowsToGo;
		windows.bypassRequirements = isWindows11() && !toGo && mBypassRequirements->isChecked();
		windows.noOnlineAccount = isWindows11() && mNoOnlineAccount->isChecked();
		windows.noDataCollection = mNoDataCollection->isChecked();
		windows.accountName = mLocalAccount->isChecked() ? mAccountName->text().trimmed() : QString();
		windows.useRegion = mRegion->isChecked();
		windows.noBitLocker = mNoBitLocker->isChecked();
		windows.removeExtras = isWindows11() && mRemoveExtras->isChecked();
		windows.editionIndex = mEdition->currentData().toInt();
		windows.silentInstall = mSilentInstall->isChecked() && canBeSilent(result);
		// So that the drive is not mistaken for a harmless one later.
		if (windows.silentInstall)
			result.label = result.label.left(23).trimmed() + QStringLiteral(" (SILENT)");
	}
	return result;
}

void OptionsCard::setPersistence(quint64 size)
{
	mPersistence->setValue(int(size / PersistenceStep));
}

void OptionsCard::setAdvancedVisible(bool visible)
{
	mAdvancedButton->setChecked(visible);
}

void OptionsCard::setWindowsToGo()
{
	mWindowsMode->setCurrent(int(WriteMode::WindowsToGo));
	refresh();
}

} // namespace lifus
