// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QDBusVariant>
#include <QIcon>
#include <QObject>
#include <QPixmap>

class QApplication;

namespace lifus {

struct Colors
{
	QColor window;
	QColor surface;
	QColor sunken;
	QColor line;
	QColor control;
	QColor text;
	QColor muted;
	QColor accent;
	QColor accentHover;
	QColor accentText;
	QColor accentSoft;
	QColor accentMid;
	QColor danger;
	QColor dangerHover;
	QColor dangerText;
	QColor success;
	QColor warning;
};

// The single place for colors, fonts and the style sheet.
class Theme : public QObject
{
	Q_OBJECT
public:
	enum class Mode { System, Light, Dark };

	static Theme &instance();

	void install(QApplication &app);
	void setMode(Mode mode);
	Mode mode() const { return mMode; }
	bool isDark() const { return mDark; }
	const Colors &colors() const { return mColors; }

	// False if the desktop asks for less motion.
	bool animate() const { return mAnimate; }
	void setAnimate(bool animate) { mAnimate = animate; }

	QPixmap pixmap(const QString &icon, const QColor &color, int size, qreal ratio) const;
	QIcon icon(const QString &icon, const QColor &color) const;

signals:
	void changed();

private slots:
	void portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
	Theme() = default;
	void readPortal();
	void apply();

	Mode mMode = Mode::System;
	bool mSystemDark = false;
	bool mDark = false;
	bool mAnimate = true;
	Colors mColors;
};

} // namespace lifus
