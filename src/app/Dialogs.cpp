// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Dialogs.h"

#include "core/Checksums.h"
#include "core/Format.h"
#include "gui/Widgets.h"

#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QStorageInfo>
#include <QVBoxLayout>

namespace lifus {

namespace {

QVBoxLayout *setUpDialog(QDialog *dialog, const QString &title)
{
	dialog->setWindowTitle(title);
	auto layout = new QVBoxLayout(dialog);
	layout->setContentsMargins(24, 22, 24, 20);
	layout->setSpacing(12);
	layout->addWidget(makeLabel(title, "pageTitle"));
	return layout;
}

QProgressBar *makeProgressBar()
{
	auto bar = new QProgressBar;
	bar->setTextVisible(false);
	bar->setRange(0, 1000);
	return bar;
}

} // namespace

LogDialog::LogDialog(const QStringList &lines, QWidget *parent) :
	QDialog(parent),
	mText(new QPlainTextEdit)
{
	auto layout = setUpDialog(this, tr("Log"));
	resize(720, 480);
	mText->setReadOnly(true);
	mText->setPlainText(lines.join(QLatin1Char('\n')));
	mText->setAccessibleName(tr("Log"));
	auto copy = makeButton(tr("Copy"));
	auto save = makeButton(tr("Save…"));
	auto close = makeButton(tr("Close"));
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addWidget(copy);
	buttons->addWidget(save);
	buttons->addStretch();
	buttons->addWidget(close);
	layout->addWidget(mText, 1);
	layout->addLayout(buttons);
	connect(copy, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(mText->toPlainText()); });
	connect(save, &QPushButton::clicked, this, &LogDialog::save);
	connect(close, &QPushButton::clicked, this, &QDialog::accept);
	mText->moveCursor(QTextCursor::End);
}

void LogDialog::append(const QString &text)
{
	mText->appendPlainText(text);
}

void LogDialog::save()
{
	const auto path = QFileDialog::getSaveFileName(this, tr("Save the log"), QDir::homePath() + QStringLiteral("/lifus.log"));
	if (path.isEmpty())
		return;
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(mText->toPlainText().toUtf8() + '\n') < 0 || !file.commit())
		tellUser(this, tr("The log was not saved"), file.errorString());
}

AboutDialog::AboutDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("About LiFus"));
	auto icon = new QLabel;
	icon->setPixmap(QIcon(QStringLiteral(":/lifus.svg")).pixmap(64, 64));
	auto title = makeLabel(QStringLiteral("LiFus"), "pageTitle");
	auto version = makeLabel(tr("Version %1").arg(QStringLiteral(LIFUS_VERSION)), "muted");
	const auto link = [](const QString &name, const QString &address) {
		return QStringLiteral("<a href=\"%1\">%2</a>").arg(address, name);
	};
	auto text = makeLabel(QStringLiteral("<p>%1</p><p>%2</p><p>%3</p>").arg(
		tr("Writes images to USB drives: Windows and Linux installers, FreeDOS and exact copies."),
		tr("LiFus follows the methods of %1 by Pete Batard and uses files and code from it. It is an independent project "
			"and not an official version of Rufus.").arg(link(QStringLiteral("Rufus"), QStringLiteral("https://rufus.ie"))),
		tr("It also builds on %1. LiFus is free software under the %2 and comes without any warranty.").arg(
			QStringList {link(QStringLiteral("UEFI:NTFS"), QStringLiteral("https://github.com/pbatard/uefi-ntfs")),
				link(QStringLiteral("Fido"), QStringLiteral("https://github.com/pbatard/Fido")),
				link(QStringLiteral("BCD-SYS"), QStringLiteral("https://github.com/jpz4085/BCD-SYS")),
				link(QStringLiteral("GRUB"), QStringLiteral("https://www.gnu.org/software/grub/")),
				link(QStringLiteral("FreeDOS"), QStringLiteral("https://www.freedos.org")),
				link(QStringLiteral("wimlib"), QStringLiteral("https://wimlib.net")),
				link(QStringLiteral("hivex"), QStringLiteral("https://libguestfs.org/hivex.3.html")),
				link(QStringLiteral("Inter"), QStringLiteral("https://rsms.me/inter/"))}.join(QStringLiteral(", ")),
			link(QStringLiteral("GPL 3"), QStringLiteral("https://www.gnu.org/licenses/gpl-3.0.html")))));
	text->setWordWrap(true);
	text->setOpenExternalLinks(true);
	text->setTextInteractionFlags(Qt::TextBrowserInteraction);
	auto project = makeButton(tr("Project page"));
	auto close = makeButton(tr("Close"));
	connect(project, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/diegofurukawa/lifus"))); });
	connect(close, &QPushButton::clicked, this, &QDialog::accept);

	auto names = new QVBoxLayout;
	names->setSpacing(2);
	names->addStretch();
	names->addWidget(title);
	names->addWidget(version);
	names->addStretch();
	auto header = new QHBoxLayout;
	header->setSpacing(16);
	header->addWidget(icon);
	header->addLayout(names, 1);
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addWidget(project);
	buttons->addStretch();
	buttons->addWidget(close);
	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(24, 22, 24, 20);
	layout->setSpacing(12);
	layout->addLayout(header);
	layout->addWidget(text);
	layout->addSpacing(6);
	layout->addLayout(buttons);
	setFixedWidth(480);
	close->setDefault(true);
}

ChecksumDialog::ChecksumDialog(const QString &path, QWidget *parent) :
	QDialog(parent),
	mRows(new QGridLayout),
	mProgress(makeProgressBar()),
	mResult(makeLabel({}, "muted")),
	mExpected(new QLineEdit)
{
	auto layout = setUpDialog(this, tr("Checksums"));
	setMinimumWidth(560);
	auto name = new ElidedLabel;
	name->setObjectName(QStringLiteral("muted"));
	name->setText(QFileInfo(path).fileName());
	auto label = makeLabel(tr("Checksum from the download page"));
	label->setBuddy(mExpected);
	mExpected->setPlaceholderText(tr("Paste it here to compare"));
	mResult->setText(tr("Reading the image…"));
	mRows->setHorizontalSpacing(12);
	mRows->setVerticalSpacing(8);
	mRows->setColumnStretch(1, 1);
	auto close = makeButton(tr("Close"));
	auto buttons = new QHBoxLayout;
	buttons->addWidget(mResult, 1);
	buttons->addWidget(close);
	layout->addWidget(name);
	layout->addWidget(mProgress);
	layout->addLayout(mRows);
	layout->addSpacing(4);
	layout->addWidget(label);
	layout->addWidget(mExpected);
	layout->addSpacing(4);
	layout->addLayout(buttons);
	connect(close, &QPushButton::clicked, this, &QDialog::accept);
	connect(mExpected, &QLineEdit::textChanged, this, &ChecksumDialog::compare);

	mThread = QThread::create([this, path] {
		const auto sums = calculateChecksums(path, [this](qreal value) {
			QMetaObject::invokeMethod(this, [this, value] { mProgress->setValue(int(value * 1000)); }, Qt::QueuedConnection);
		}, mCancelled);
		QMetaObject::invokeMethod(this, [this, sums] {
			mProgress->hide();
			for (const auto &sum : sums) {
				auto value = new QLineEdit(sum.value);
				value->setReadOnly(true);
				value->setCursorPosition(0);
				value->setAccessibleName(sum.name);
				auto copy = makeButton(tr("Copy"));
				copy->setAccessibleName(tr("Copy %1").arg(sum.name));
				connect(copy, &QPushButton::clicked, this, [sum] { QGuiApplication::clipboard()->setText(sum.value); });
				mRows->addWidget(makeLabel(sum.name, "strong"), mSums.size(), 0);
				mRows->addWidget(value, mSums.size(), 1);
				mRows->addWidget(copy, mSums.size(), 2);
				mSums.append({sum.name, sum.value});
			}
			mResult->setText(sums.isEmpty() ? tr("The image could not be read.") : QString());
			compare();
		}, Qt::QueuedConnection);
	});
	mThread->start();
}

ChecksumDialog::~ChecksumDialog()
{
	mCancelled = true;
	mThread->wait();
	delete mThread;
}

void ChecksumDialog::compare()
{
	const auto expected = mExpected->text().simplified().section(QLatin1Char(' '), 0, 0).toLower();
	if (mSums.isEmpty())
		return;
	mResult->setText({});
	if (expected.isEmpty())
		return;
	for (const auto &sum : qAsConst(mSums)) {
		if (sum.second == expected) {
			mResult->setText(tr("✓ Matches the %1. The image is complete.").arg(sum.first));
			return;
		}
	}
	mResult->setText(tr("✗ Matches none of them. Download the image again."));
}

DownloadDialog::DownloadDialog(const QString &folder, QWidget *parent) :
	QDialog(parent),
	mFolder(folder),
	mRelease(new QComboBox),
	mLanguage(new QComboBox),
	mFolderLabel(new ElidedLabel),
	mChooseFolder(makeButton(tr("Change"))),
	mProgress(makeProgressBar()),
	mStatus(makeLabel({}, "muted")),
	mBrowser(makeButton(tr("Open the page of Microsoft"))),
	mCancel(makeButton(tr("Cancel"), "large")),
	mStart(makeButton(tr("Download"), "primary"))
{
	auto layout = setUpDialog(this, tr("Download Windows"));
	setMinimumWidth(500);
	auto intro = makeLabel(tr("The image comes directly from Microsoft. It has about 9 GB."), "muted");
	intro->setWordWrap(true);
	for (const auto &release : WindowsDownload::releases())
		mRelease->addItem(release.name);
	mFolderLabel->setText(folder);
	mStatus->setWordWrap(true);
	mProgress->hide();
	mBrowser->hide();

	auto fields = new QGridLayout;
	fields->setHorizontalSpacing(12);
	fields->setVerticalSpacing(10);
	fields->setColumnStretch(1, 1);
	const auto addField = [&](const QString &title, QWidget *field, QWidget *extra = nullptr) {
		const auto row = fields->rowCount();
		auto label = makeLabel(title);
		label->setBuddy(field);
		fields->addWidget(label, row, 0);
		fields->addWidget(field, row, 1, 1, extra ? 1 : 2);
		if (extra)
			fields->addWidget(extra, row, 2);
	};
	addField(tr("Version"), mRelease);
	addField(tr("Language"), mLanguage);
	addField(tr("Folder"), mFolderLabel, mChooseFolder);
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addWidget(mBrowser);
	buttons->addStretch();
	buttons->addWidget(mCancel);
	buttons->addWidget(mStart);
	layout->addWidget(intro);
	layout->addLayout(fields);
	layout->addWidget(mProgress);
	layout->addWidget(mStatus);
	layout->addSpacing(4);
	layout->addLayout(buttons);

	connect(mRelease, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DownloadDialog::loadLanguages);
	connect(mChooseFolder, &QPushButton::clicked, this, [this] {
		const auto chosen = QFileDialog::getExistingDirectory(this, tr("Choose a folder"), mFolder);
		if (!chosen.isEmpty()) {
			mFolder = chosen;
			mFolderLabel->setText(chosen);
		}
	});
	connect(mBrowser, &QPushButton::clicked, this, [this] {
		QDesktopServices::openUrl(WindowsDownload::releases().at(mRelease->currentIndex()).page);
	});
	connect(mStart, &QPushButton::clicked, this, &DownloadDialog::start);
	connect(mCancel, &QPushButton::clicked, this, &DownloadDialog::reject);

	connect(&mService, &WindowsDownload::languagesReady, this, [this](const QVector<WindowsDownload::Language> &languages) {
		mLanguages = languages;
		mLanguage->clear();
		const auto wanted = QLocale().name();
		auto selected = 0;
		for (auto i = 0; i < languages.size(); ++i) {
			mLanguage->addItem(languages[i].name);
			const auto &id = languages[i].id;
			if (wanted == QLatin1String("pt_BR") ? id == QLatin1String("Brazilian Portuguese") : selected == 0 && id == QLatin1String("English International"))
				selected = i;
			if (wanted == QLatin1String("en_US") && id == QLatin1String("English"))
				selected = i;
		}
		mLanguage->setCurrentIndex(selected);
		setBusy(false, {});
	});
	connect(&mService, &WindowsDownload::progress, this, [this](qint64 done, qint64 total) {
		if (mSpeedClock.elapsed() >= 1000) {
			mSpeed = (done - mSpeedBytes) * 1000 / mSpeedClock.restart();
			mSpeedBytes = done;
		}
		mProgress->setRange(0, total > 0 ? 1000 : 0);
		if (total > 0)
			mProgress->setValue(int(done * 1000 / total));
		mStatus->setText(tr("%1 of %2, %3 per second").arg(humanSize(quint64(done)), humanSize(quint64(total)), humanSize(quint64(mSpeed))));
	});
	connect(&mService, &WindowsDownload::finished, this, [this](const QString &path) {
		mPath = path;
		accept();
	});
	connect(&mService, &WindowsDownload::failed, this, [this](const QString &message, bool blocked) {
		setBusy(false, blocked ? tr("Microsoft refused the request: %1 Download the ISO in the browser and open it here.").arg(message) : message);
		mBrowser->setVisible(blocked);
	});
	loadLanguages();
}

void DownloadDialog::loadLanguages()
{
	mLanguage->clear();
	mLanguages.clear();
	mBrowser->hide();
	setBusy(true, tr("Asking Microsoft for the languages…"));
	mRelease->setEnabled(true);
	mService.fetchLanguages(WindowsDownload::releases().at(mRelease->currentIndex()));
}

void DownloadDialog::setBusy(bool busy, const QString &status)
{
	mStatus->setText(status);
	mStatus->setVisible(!status.isEmpty());
	mRelease->setEnabled(!busy);
	mLanguage->setEnabled(!busy && !mLanguages.isEmpty());
	mChooseFolder->setEnabled(!busy);
	mStart->setEnabled(!busy && !mLanguages.isEmpty());
	mProgress->setVisible(busy);
	mProgress->setRange(0, busy ? 0 : 1000);
}

void DownloadDialog::start()
{
	const QStorageInfo storage(mFolder);
	if (storage.isValid() && quint64(storage.bytesAvailable()) < 10 * GB) {
		setBusy(false, tr("The folder has only %1 left. Choose another one.").arg(humanSize(quint64(storage.bytesAvailable()))));
		return;
	}
	mSpeedBytes = 0;
	mSpeedClock.start();
	setBusy(true, tr("Starting the download…"));
	mService.download(mLanguages.at(mLanguage->currentIndex()), mFolder);
}

void DownloadDialog::reject()
{
	mService.cancel();
	QDialog::reject();
}

MessageDialog::MessageDialog(const QString &title, const QString &text, const QString &action, QWidget *parent) :
	QDialog(parent)
{
	auto layout = setUpDialog(this, title);
	auto label = makeLabel(text);
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	auto close = makeButton(action.isEmpty() ? tr("Close") : tr("Go back"), "large");
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addStretch();
	buttons->addWidget(close);
	connect(close, &QPushButton::clicked, this, &QDialog::reject);
	if (!action.isEmpty()) {
		auto confirm = makeButton(action, "danger");
		confirm->setAutoDefault(false);
		buttons->addWidget(confirm);
		connect(confirm, &QPushButton::clicked, this, &QDialog::accept);
	}
	close->setDefault(true);
	close->setFocus();
	layout->addWidget(label);
	layout->addSpacing(6);
	layout->addLayout(buttons);
	setFixedWidth(440);
}

void tellUser(QWidget *parent, const QString &title, const QString &text)
{
	MessageDialog(title, text, {}, parent).exec();
}

} // namespace lifus
