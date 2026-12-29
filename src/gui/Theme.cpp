// SPDX-License-Identifier: GPL-3.0-or-later
#include "gui/Theme.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QStyleFactory>
#include <QSvgRenderer>

// Has to be outside of any namespace. Resources of a static library are not registered on their own.
static void initResources()
{
	Q_INIT_RESOURCE(resources);
}

namespace lifus {

namespace {

const char PortalService[] = "org.freedesktop.portal.Desktop";
const char PortalPath[] = "/org/freedesktop/portal/desktop";
const char PortalInterface[] = "org.freedesktop.portal.Settings";
const char AppearanceGroup[] = "org.freedesktop.appearance";
const char GnomeGroup[] = "org.gnome.desktop.interface";

Colors lightColors()
{
	Colors c;
	c.window = "#e9ebef";
	c.surface = "#ffffff";
	c.sunken = "#eff1f4";
	c.line = "#d4d9e0";
	c.control = "#7d8593";
	c.text = "#1a1e26";
	c.muted = "#565e6c";
	c.accent = "#1f4fd8";
	c.accentHover = "#1a43b9";
	c.accentText = "#ffffff";
	c.accentSoft = "#dfe7fc";
	c.accentMid = "#8ba6f0";
	c.danger = "#b3261e";
	c.dangerHover = "#951d17";
	c.dangerText = "#ffffff";
	c.success = "#1a7441";
	c.warning = "#8a5300";
	return c;
}

Colors darkColors()
{
	Colors c;
	c.window = "#1e2128";
	c.surface = "#262a32";
	c.sunken = "#1e2128";
	c.line = "#3b414d";
	c.control = "#8a93a3";
	c.text = "#eceef2";
	c.muted = "#a6aebb";
	c.accent = "#3e6bec";
	c.accentHover = "#3560db";
	c.accentText = "#ffffff";
	c.accentSoft = "#2e3c63";
	c.accentMid = "#93adf7";
	c.danger = "#d0403a";
	c.dangerHover = "#bd3630";
	c.dangerText = "#ffffff";
	c.success = "#63c98d";
	c.warning = "#e8b15a";
	return c;
}

const char StyleSheet[] = R"(
QWidget { color: @text; }
QMainWindow, QDialog, QWidget#page, QScrollArea { background: @window; border: none; }
QLabel, QCheckBox { background: transparent; }
QToolTip { background: @surface; color: @text; border: 1px solid @line; padding: 4px 6px; }

QFrame#card { background: @surface; border: 1px solid @line; border-radius: 12px; }
QFrame#dropArea { background: @sunken; border: 1px dashed @control; border-radius: 8px; }
QFrame#dropArea[active="true"] { background: @accentSoft; border: 1px solid @accent; }
QFrame#footer { background: @surface; border: none; border-top: 1px solid @line; }
QFrame#separator { background: @line; border: none; }
QFrame#track { background: @sunken; border: none; border-radius: 8px; }

QLabel#cardTitle { font-weight: 600; }
QLabel#cardNumber, QLabel#muted { color: @muted; }
QLabel#strong { font-weight: 600; }
QLabel#pageTitle { font-size: 17pt; font-weight: 600; }
QLabel#dangerLabel { color: @dangerLabel; }

QPushButton { background: @surface; border: 1px solid @control; border-radius: 7px; padding: 6px 14px; font-weight: 500; }
QPushButton:hover { background: @sunken; }
QPushButton:pressed { background: @line; }
QPushButton:focus { border: 2px solid @focus; padding: 5px 13px; }
QPushButton:disabled { color: @muted; border-color: @line; }

QPushButton#primary { background: @accent; color: @accentText; border: 1px solid @accent; padding: 9px 22px; font-weight: 600; }
QPushButton#primary:hover { background: @accentHover; }
QPushButton#primary:focus { border: 2px solid @focusOnFill; padding: 8px 21px; }
QPushButton#primary:disabled { background: @line; color: @muted; border-color: @line; }
QPushButton#danger { background: @danger; color: @dangerText; border: 1px solid @danger; padding: 9px 22px; font-weight: 600; }
QPushButton#danger:hover { background: @dangerHover; }
QPushButton#danger:focus { border: 2px solid @focusOnFill; padding: 8px 21px; }
QPushButton#danger:disabled { background: @line; color: @muted; border-color: @line; }
QPushButton#large { padding: 9px 18px; }
QPushButton#large:focus { padding: 8px 17px; }

QPushButton#segment { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 5px 10px; color: @muted; }
QPushButton#segment:hover { color: @text; }
QPushButton#segment:checked { background: @surface; border: 1px solid @control; color: @text; font-weight: 600; }
QPushButton#segment:focus { border: 2px solid @focus; padding: 4px 9px; }

QPushButton#link { background: transparent; border: 1px solid transparent; padding: 3px 6px; color: @accentLabel; }
QPushButton#link:hover { text-decoration: underline; }
QPushButton#link:focus { border: 2px solid @focus; border-radius: 6px; padding: 2px 5px; }

QPushButton#headerLink { background: transparent; border: none; padding: 0px; color: @accentLabel; }
QPushButton#headerLink:hover { text-decoration: underline; }
QPushButton#headerLink:focus { border: none; text-decoration: underline; }

QPushButton#disclosure { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px 0px; text-align: left; font-weight: 600; }
QPushButton#disclosure:focus { border: 2px solid @focus; padding: 3px 0px; }

QToolButton { background: transparent; border: 1px solid transparent; border-radius: 7px; padding: 6px; }
QToolButton:hover { background: @sunken; }
QToolButton:focus { border: 2px solid @focus; padding: 5px; }
QToolButton::menu-indicator { image: none; }

QLineEdit, QComboBox { background: @surface; border: 1px solid @control; border-radius: 7px; padding: 5px 10px; min-height: 20px;
	selection-background-color: @accent; selection-color: @accentText; }
QLineEdit:focus, QComboBox:focus { border: 2px solid @focus; padding: 4px 9px; }
QLineEdit:disabled, QComboBox:disabled { color: @muted; border-color: @line; background: @sunken; }
QComboBox::drop-down { border: none; width: 30px; }
QComboBox::down-arrow { image: url(@comboArrow); width: 18px; height: 18px; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @control; padding: 4px; outline: none;
	selection-background-color: @accentSoft; selection-color: @text; }

QPlainTextEdit { background: @surface; border: 1px solid @line; border-radius: 8px; padding: 6px; }

QProgressBar { background: @line; border: none; border-radius: 3px; min-height: 6px; max-height: 6px; }
QProgressBar::chunk { background: @accent; border-radius: 3px; }

QMenu { background: @surface; border: 1px solid @control; padding: 5px; }
QMenu::item { padding: 7px 28px 7px 12px; border-radius: 5px; }
QMenu::item:selected { background: @accentSoft; }
QMenu::item:disabled { color: @muted; }
QMenu::separator { height: 1px; background: @line; margin: 5px 6px; }

QSlider::groove:horizontal { height: 4px; background: @line; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { width: 16px; height: 16px; margin: -7px 0px; border-radius: 9px; background: @surface; border: 1px solid @control; }
QSlider::handle:horizontal:hover, QSlider::handle:horizontal:focus { border: 2px solid @focus; width: 14px; height: 14px; }

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @control; border-radius: 3px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; height: 0px; }
)";

} // namespace

Theme &Theme::instance()
{
	static Theme theme;
	return theme;
}

void Theme::install(QApplication &app)
{
	initResources();
	for (const auto weight : {"Regular", "Medium", "SemiBold"})
		QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/Inter-%1.otf").arg(QLatin1String(weight)));

	QFont font(QStringLiteral("Inter"));
	font.setPointSizeF(10.5);
	app.setFont(font);
	app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
	app.setWindowIcon(QIcon(QStringLiteral(":/lifus.svg")));

	mSystemDark = app.palette().color(QPalette::Window).lightness() < 128;
	readPortal();
	QDBusConnection::sessionBus().connect(PortalService, PortalPath, PortalInterface, QStringLiteral("SettingChanged"),
		this, SLOT(portalSettingChanged(QString,QString,QDBusVariant)));
	apply();
}

void Theme::readPortal()
{
	QDBusInterface portal(PortalService, PortalPath, PortalInterface);
	if (!portal.isValid())
		return;
	// The desktop answers right away. A stuck one must not keep the window from opening.
	portal.setTimeout(500);
	const auto read = [&](const char *group, const char *key) -> QVariant {
		const QDBusReply<QDBusVariant> reply = portal.call(QStringLiteral("Read"), QLatin1String(group), QLatin1String(key));
		if (!reply.isValid())
			return {};
		// Read wraps the value in a second variant.
		const auto value = reply.value().variant();
		return value.canConvert<QDBusVariant>() ? value.value<QDBusVariant>().variant() : value;
	};
	const auto scheme = read(AppearanceGroup, "color-scheme");
	if (scheme.isValid() && scheme.toUInt() != 0)
		mSystemDark = scheme.toUInt() == 1;
	const auto animations = read(GnomeGroup, "enable-animations");
	if (animations.isValid())
		mAnimate = animations.toBool();
}

void Theme::portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value)
{
	if (group == QLatin1String(AppearanceGroup) && key == QLatin1String("color-scheme")) {
		mSystemDark = value.variant().toUInt() == 1;
		apply();
	} else if (group == QLatin1String(GnomeGroup) && key == QLatin1String("enable-animations")) {
		mAnimate = value.variant().toBool();
	}
}

void Theme::setMode(Mode mode)
{
	mMode = mode;
	apply();
}

void Theme::apply()
{
	mDark = mMode == Mode::Dark || (mMode == Mode::System && mSystemDark);
	mColors = mDark ? darkColors() : lightColors();
	const auto &c = mColors;

	QPalette palette;
	palette.setColor(QPalette::Window, c.window);
	palette.setColor(QPalette::WindowText, c.text);
	palette.setColor(QPalette::Base, c.surface);
	palette.setColor(QPalette::AlternateBase, c.sunken);
	palette.setColor(QPalette::Text, c.text);
	palette.setColor(QPalette::Button, c.surface);
	palette.setColor(QPalette::ButtonText, c.text);
	palette.setColor(QPalette::Highlight, c.accent);
	palette.setColor(QPalette::HighlightedText, c.accentText);
	palette.setColor(QPalette::PlaceholderText, c.muted);
	palette.setColor(QPalette::ToolTipBase, c.surface);
	palette.setColor(QPalette::ToolTipText, c.text);
	palette.setColor(QPalette::Link, mDark ? c.accentMid : c.accent);
	for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
		palette.setColor(QPalette::Disabled, role, c.muted);
	qApp->setPalette(palette);

	// Longer names first, so that @accent does not replace the start of @accentSoft.
	const QVector<QPair<const char *, QString>> values = {
		{"@accentHover", c.accentHover.name()},
		{"@accentLabel", (mDark ? c.accentMid : c.accent).name()},
		{"@accentSoft", c.accentSoft.name()},
		{"@accentText", c.accentText.name()},
		{"@accent", c.accent.name()},
		{"@comboArrow", mDark ? QStringLiteral(":/icons/combo-arrow-dark.svg") : QStringLiteral(":/icons/combo-arrow-light.svg")},
		{"@control", c.control.name()},
		{"@dangerHover", c.dangerHover.name()},
		{"@dangerLabel", mDark ? QStringLiteral("#ff9a93") : c.danger.name()},
		{"@dangerText", c.dangerText.name()},
		{"@danger", c.danger.name()},
		{"@focusOnFill", c.text.name()},
		{"@focus", (mDark ? c.accentMid : c.accent).name()},
		{"@line", c.line.name()},
		{"@muted", c.muted.name()},
		{"@sunken", c.sunken.name()},
		{"@surface", c.surface.name()},
		{"@text", c.text.name()},
		{"@window", c.window.name()},
	};
	auto styleSheet = QString::fromLatin1(StyleSheet);
	for (const auto &value : values)
		styleSheet.replace(QLatin1String(value.first), value.second);
	qApp->setStyleSheet(styleSheet);

	emit changed();
}

QPixmap Theme::pixmap(const QString &icon, const QColor &color, int size, qreal ratio) const
{
	QFile file(QStringLiteral(":/icons/%1.svg").arg(icon));
	if (!file.open(QIODevice::ReadOnly))
		return {};
	QSvgRenderer renderer(file.readAll().replace("#000000", color.name().toLatin1()));
	QPixmap pixmap(QSize(size, size) * ratio);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	renderer.render(&painter);
	painter.end();
	pixmap.setDevicePixelRatio(ratio);
	return pixmap;
}

QIcon Theme::icon(const QString &icon, const QColor &color) const
{
	QIcon result;
	for (const auto ratio : {1, 2, 3})
		result.addPixmap(pixmap(icon, color, 20, ratio));
	return result;
}

} // namespace lifus
