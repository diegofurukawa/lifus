// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ConfirmDialog.h"

#include "core/Format.h"
#include "gui/DeviceCard.h"
#include "gui/Widgets.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace lifus {

ConfirmDialog::ConfirmDialog(const QVector<DeviceInfo> &devices, const QString &action, bool silentInstall, QWidget *parent) :
	QDialog(parent)
{
	const auto device = devices.value(0);
	const auto several = devices.size() > 1;
	setWindowTitle(several ? tr("Erase the drives") : tr("Erase the drive"));
	setModal(true);
	setMinimumWidth(460);

	auto title = makeLabel(several ? tr("Erase everything on %1 drives?").arg(devices.size()) : tr("Erase everything on %1?").arg(device.name), "pageTitle");
	title->setTextFormat(Qt::PlainText);
	title->setWordWrap(true);
	auto text = makeLabel(!several && device.partitions.isEmpty() ? tr("The drive is empty.") :
		tr("Everything stored here will be lost for good:"));
	text->setWordWrap(true);

	auto card = new QFrame;
	card->setObjectName(QStringLiteral("card"));
	auto list = new QVBoxLayout(card);
	list->setContentsMargins(16, 12, 16, 12);
	list->setSpacing(8);
	const auto addRow = [list](const QString &name, const QString &detail) {
		auto row = new QHBoxLayout;
		auto label = makeLabel(name, "strong");
		label->setTextFormat(Qt::PlainText);
		row->addWidget(label, 1);
		row->addWidget(makeLabel(detail, "muted"));
		list->addLayout(row);
	};
	if (several) {
		for (const auto &one : devices) {
			addRow(one.name, tr("%1, %2", "path, size").arg(one.path, humanSize(one.size, 0)));
			auto contents = new ElidedLabel;
			contents->setObjectName(QStringLiteral("muted"));
			contents->setTextFormat(Qt::PlainText);
			contents->setText(one.partitions.isEmpty() ? tr("The drive is empty.") : DeviceCard::contents(one));
			list->addWidget(contents);
		}
	} else {
		for (const auto &partition : device.partitions)
			addRow(partition.label.isEmpty() ? tr("Unnamed") : partition.label,
				tr("%1, %2", "size, file system").arg(humanSize(partition.size), partition.fileSystem));
	}
	card->setVisible(several || !device.partitions.isEmpty());

	auto cancel = makeButton(tr("Cancel"), "large");
	auto confirm = makeButton(action, "danger");
	auto buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addStretch();
	buttons->addWidget(cancel);
	buttons->addWidget(confirm);
	confirm->setAutoDefault(false);
	cancel->setDefault(true);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(confirm, &QPushButton::clicked, this, &QDialog::accept);

	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(24, 22, 24, 20);
	layout->setSpacing(12);
	layout->addWidget(title);
	layout->addWidget(text);
	if (several) {
		// A hub may hold more drives than fit on the screen.
		auto scroll = new QScrollArea;
		scroll->setWidgetResizable(true);
		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		scroll->setWidget(card);
		scroll->setMinimumHeight(qMin(320, card->sizeHint().height() + 2));
		layout->addWidget(scroll, 1);
	} else {
		layout->addWidget(card);
		layout->addWidget(makeLabel(tr("Drive: %1, %2", "path, size").arg(device.path, humanSize(device.size, 0)), "muted"));
	}

	QVector<ToggleRow *> promises;
	if (silentInstall) {
		auto warning = makeLabel(tr("This drive installs Windows without any question. It erases the disk of every PC that starts from it."), "dangerLabel");
		warning->setWordWrap(true);
		layout->addWidget(warning);
		auto rows = new QVBoxLayout;
		rows->setSpacing(6);
		for (const auto &promise : {tr("I will disconnect every disk that must not be erased from the PC first"),
				tr("I will not leave this drive plugged into a PC or lend it without a warning"),
				tr("I know that the data on the PC cannot be recovered, and I take the responsibility")}) {
			auto row = new ToggleRow(promise);
			// A dialog does not ask its rows how high they get at this width.
			row->setMinimumHeight(row->heightForWidth(minimumWidth() - 48));
			rows->addWidget(row);
			promises.append(row);
		}
		layout->addLayout(rows);
	}
	QLineEdit *input = nullptr;
	const auto required = requiredText(device);
	if (!several && !device.removable) {
		auto question = makeLabel(tr("This is a hard drive, not a USB stick. To go on, type its name: %1").arg(required));
		question->setTextFormat(Qt::PlainText);
		question->setWordWrap(true);
		input = new QLineEdit;
		input->setAccessibleName(tr("Name of the drive"));
		layout->addWidget(question);
		layout->addWidget(input);
		input->setFocus();
	} else {
		cancel->setFocus();
	}
	const auto check = [confirm, promises, input, required] {
		auto agreed = !input || input->text().trimmed() == required;
		for (const auto promise : promises)
			agreed = agreed && promise->isChecked();
		confirm->setEnabled(agreed);
	};
	for (const auto promise : qAsConst(promises))
		connect(promise, &QCheckBox::toggled, this, check);
	if (input)
		connect(input, &QLineEdit::textChanged, this, check);
	check();
	layout->addSpacing(6);
	layout->addLayout(buttons);
}

QString ConfirmDialog::requiredText(const DeviceInfo &device)
{
	QString name;
	quint64 largest = 0;
	for (const auto &partition : device.partitions) {
		if (!partition.label.trimmed().isEmpty() && partition.size > largest) {
			largest = partition.size;
			name = partition.label.trimmed();
		}
	}
	return name.isEmpty() ? device.name.trimmed() : name;
}

} // namespace lifus
