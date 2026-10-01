#pragma once

#include "theme/Theme.h"

#include <QEasingCurve>
#include <QHash>
#include <QIcon>
#include <QObject>
#include <QPixmap>

class ThemeManager : public QObject
{
	Q_OBJECT

public:
	static ThemeManager &instance();

	const Theme &theme() const { return m_theme; }       // with settings overrides applied
	const Theme &baseTheme() const { return m_base; }    // as chosen / edited in the Theme Studio
	QList<Theme> availableThemes() const;

	// Applies a theme to the whole application and remembers it.
	void setTheme(const Theme &theme, bool persist = true);
	void loadInitialTheme();

	bool saveUserTheme(const Theme &theme, QString *errorMessage = nullptr);
	bool deleteUserTheme(const QString &id);
	bool exportTheme(const Theme &theme, const QString &filePath, QString *errorMessage = nullptr);
	bool importTheme(const QString &filePath, Theme *out, QString *errorMessage = nullptr);
	static QString userThemesDir();

	// Icons are single-color SVGs recolored at runtime; themes can replace any of them.
	QIcon icon(const QString &name, const QColor &color = QColor()) const;
	QIcon stateIcon(const QString &name) const; // normal = icon, active/selected = iconActive
	QPixmap pixmap(const QString &name, int size, const QColor &color = QColor()) const;
	static QStringList iconNames();

	QEasingCurve easing() const;
	int duration(int base = -1) const; // 0 when animations are disabled
	bool animationsEnabled() const { return m_theme.animations; }

	QString styleSheet() const;
	QFont editorFont() const;

Q_SIGNALS:
	void themeChanged();

private:
	ThemeManager();
	Theme withOverrides(Theme theme) const;
	void scheduleReapply();

	Theme m_base;
	Theme m_theme;
	bool m_reapplyPending = false;
	mutable QHash<QString, QIcon> m_iconCache;
};

#define RYTE_THEME (ThemeManager::instance())
