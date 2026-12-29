// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/PartitionMap.h"

#include "core/Format.h"
#include "gui/Theme.h"

#include <QPainter>
#include <QPainterPath>

namespace lifus {

namespace {

const int BarHeight = 26;
const int BarGap = 2;
const int MinSegment = 10;
const int LegendTop = 10;
const int LegendSpacing = 20;
const int SwatchSize = 10;
const int SwatchGap = 7;
const int NameGap = 6;

void fillHatched(QPainter &painter, const QRectF &rect, const QColor &background, const QColor &line)
{
	painter.fillRect(rect, background);
	painter.save();
	painter.setClipRect(rect, Qt::IntersectClip);
	painter.setPen(QPen(line, 1.5));
	for (auto x = rect.left() - rect.height(); x < rect.right(); x += 6)
		painter.drawLine(QPointF(x, rect.bottom()), QPointF(x + rect.height(), rect.top()));
	painter.restore();
}

} // namespace

PartitionMap::PartitionMap(QWidget *parent) :
	QWidget(parent)
{
	auto policy = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
	connect(&Theme::instance(), &Theme::changed, this, QOverload<>::of(&QWidget::update));
}

void PartitionMap::setPlan(const QVector<PlannedPartition> &plan, SourceKind kind)
{
	mEntries.clear();
	for (const auto &partition : plan) {
		if (partition.size == 0)
			continue;
		QString name;
		switch (partition.role) {
		case PartitionRole::Main:
			name = kind == SourceKind::Windows ? tr("Windows") :
				kind == SourceKind::Format ? tr("Your files") :
				kind == SourceKind::FreeDos ? tr("FreeDOS") :
				partition.fileSystem.isEmpty() ? tr("Image copy") : tr("Linux");
			break;
		case PartitionRole::Boot: name = tr("UEFI boot"); break;
		case PartitionRole::Persistence: name = tr("Persistence"); break;
		case PartitionRole::Unused: name = tr("Unused"); break;
		}
		const auto size = humanSize(partition.size);
		mEntries.append({partition.role, name,
			partition.fileSystem.isEmpty() ? size : tr("%1, %2", "size, file system").arg(size, partition.fileSystem), partition.size});
	}
	updateAccessibleText();
	updateGeometry();
	update();
}

void PartitionMap::setProgress(qreal progress)
{
	mProgress = progress;
	update();
}

void PartitionMap::setFailed(bool failed)
{
	mFailed = failed;
	update();
}

void PartitionMap::updateAccessibleText()
{
	QStringList parts;
	for (const auto &entry : qAsConst(mEntries))
		parts.append(entry.name + QLatin1Char(' ') + entry.details);
	setAccessibleName(tr("Drive layout"));
	setAccessibleDescription(parts.join(QStringLiteral("; ")));
}

int PartitionMap::entryWidth(const Entry &entry) const
{
	auto bold = font();
	bold.setWeight(QFont::DemiBold);
	return SwatchSize + SwatchGap + QFontMetrics(bold).horizontalAdvance(entry.name) + NameGap +
		fontMetrics().horizontalAdvance(entry.details);
}

int PartitionMap::legendRows(int width) const
{
	auto rows = 1;
	auto x = 0;
	for (const auto &entry : mEntries) {
		const auto needed = entryWidth(entry);
		if (x > 0 && x + needed > width) {
			++rows;
			x = 0;
		}
		x += needed + LegendSpacing;
	}
	return rows;
}

int PartitionMap::heightForWidth(int width) const
{
	return BarHeight + LegendTop + legendRows(width) * (fontMetrics().height() + 2);
}

QSize PartitionMap::sizeHint() const
{
	return {400, heightForWidth(400)};
}

QSize PartitionMap::minimumSizeHint() const
{
	return {200, BarHeight + LegendTop + fontMetrics().height()};
}

void PartitionMap::paintEvent(QPaintEvent *)
{
	if (mEntries.isEmpty())
		return;

	const auto &theme = Theme::instance();
	const auto &c = theme.colors();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	quint64 total = 0;
	for (const auto &entry : qAsConst(mEntries))
		total += entry.size;

	// Tiny partitions get a minimum width, taken from the largest one.
	const auto available = width() - BarGap * (mEntries.size() - 1);
	QVector<qreal> widths;
	auto largest = 0;
	qreal sum = 0;
	for (auto i = 0; i < mEntries.size(); ++i) {
		widths.append(qMax<qreal>(MinSegment, available * (double(mEntries[i].size) / double(total))));
		sum += widths[i];
		if (mEntries[i].size > mEntries[largest].size)
			largest = i;
	}
	widths[largest] -= sum - available;

	const auto background = [&](PartitionRole role) {
		switch (role) {
		case PartitionRole::Main: return c.accent;
		case PartitionRole::Boot: return theme.isDark() ? c.text : QColor("#16296b");
		case PartitionRole::Persistence: return c.accentMid;
		case PartitionRole::Unused: return c.sunken;
		}
		return c.accent;
	};
	const auto paintPart = [&](const QRectF &rect, PartitionRole role) {
		if (role == PartitionRole::Unused)
			fillHatched(painter, rect, c.sunken, c.line);
		else if (role == PartitionRole::Persistence)
			fillHatched(painter, rect, c.accentSoft, c.accentMid);
		else
			painter.fillRect(rect, background(role));
	};

	QPainterPath outline;
	outline.addRoundedRect(QRectF(0, 0, width(), BarHeight), 6, 6);
	painter.save();
	painter.setClipPath(outline);
	const auto showProgress = mProgress >= 0;
	const auto written = width() * qBound<qreal>(0, mProgress, 1);
	qreal x = 0;
	for (auto i = 0; i < mEntries.size(); ++i) {
		const QRectF rect(x, 0, widths[i], BarHeight);
		if (!showProgress) {
			paintPart(rect, mEntries[i].role);
		} else {
			painter.fillRect(rect, c.line);
			auto done = rect;
			done.setRight(qMin(rect.right(), written));
			if (done.width() > 0) {
				if (mFailed)
					painter.fillRect(done, c.danger);
				else
					paintPart(done, mEntries[i].role);
			}
		}
		x += widths[i] + BarGap;
	}
	painter.restore();

	auto bold = font();
	bold.setWeight(QFont::DemiBold);
	const auto rowHeight = fontMetrics().height() + 2;
	auto left = 0;
	auto top = BarHeight + LegendTop;
	for (const auto &entry : qAsConst(mEntries)) {
		const auto needed = entryWidth(entry);
		if (left > 0 && left + needed > width()) {
			left = 0;
			top += rowHeight;
		}
		const QRectF swatch(left, top + (fontMetrics().height() - SwatchSize) / 2.0, SwatchSize, SwatchSize);
		QPainterPath swatchPath;
		swatchPath.addRoundedRect(swatch, 2.5, 2.5);
		painter.save();
		painter.setClipPath(swatchPath);
		paintPart(swatch, entry.role);
		painter.restore();

		const auto baseline = top + fontMetrics().ascent();
		auto textLeft = left + SwatchSize + SwatchGap;
		painter.setFont(bold);
		painter.setPen(c.text);
		painter.drawText(textLeft, baseline, entry.name);
		textLeft += QFontMetrics(bold).horizontalAdvance(entry.name) + NameGap;
		painter.setFont(font());
		painter.setPen(c.muted);
		painter.drawText(textLeft, baseline, entry.details);
		left += needed + LegendSpacing;
	}
}

} // namespace lifus
