// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/ConfirmDialog.h"

#include "core/Format.h"
#include "gui/Widgets.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace lifus {

ConfirmDialog::ConfirmDialog(const DeviceInfo &device, const QString &action, QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Erase the drive"));
	setModal(true);
	setMinimumWidth(460);

	auto title = makeLabel(tr("Erase everything on %1?").arg(device.name), "pageTitle");
	title->setTextFormat(Qt::PlainText);
	title->setWordWrap(true);
	auto text = makeLabel(device.partitions.isEmpty() ? tr("The drive is empty.") :
		tr("Everything stored here will be lost for good:"));
	text->setWordWrap(true);

	auto card = new QFrame;
	card->setObjectName(QStringLiteral("card"));
	auto list = new QVBoxLayout(card);
	list->setContentsMargins(16, 12, 16, 12);
	list->setSpacing(8);
	for (const auto &partition : device.partitions) {
		auto row = new QHBoxLayout;
		auto name = makeLabel(partition.label.isEmpty() ? tr("Unnamed") : partition.label, "strong");
		name->setTextFormat(Qt::PlainText);
		row->addWidget(name, 1);
		row->addWidget(makeLabel(tr("%1, %2", "size, file system").arg(humanSize(partition.size), partition.fileSystem), "muted"));
		list->addLayout(row);
	}
	card->setVisible(!device.partitions.isEmpty());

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
	layout->addWidget(card);
	layout->addWidget(makeLabel(tr("Drive: %1, %2", "path, size").arg(device.path, humanSize(device.size, 0)), "muted"));

	if (!device.removable) {
		const auto required = requiredText(device);
		auto question = makeLabel(tr("This is a hard drive, not a USB stick. To go on, type its name: %1").arg(required));
		question->setTextFormat(Qt::PlainText);
		question->setWordWrap(true);
		auto input = new QLineEdit;
		input->setAccessibleName(tr("Name of the drive"));
		layout->addWidget(question);
		layout->addWidget(input);
		confirm->setEnabled(false);
		connect(input, &QLineEdit::textChanged, this, [confirm, required](const QString &typed) {
			confirm->setEnabled(typed.trimmed() == required);
		});
		input->setFocus();
	} else {
		cancel->setFocus();
	}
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
