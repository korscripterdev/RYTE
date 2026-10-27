#pragma once

#include "theme/Theme.h"

#include <QEasingCurve>
#include <QHash>
#include <QIcon>
#include <QObject>
#include <QPixmap>
#include <QTimer>

// A color theme contributed by an extension (RYTE or VS Code format).
struct ExtensionTheme {
	QString id;
	QString label;
	QString path;
	QString uiTheme; // vs, vs-dark, hc-black, hc-light
	QString author;
};

class ThemeManager : public QObject
{
	Q_OBJECT

public:
	static ThemeManager &instance();

	const Theme &theme() const { return m_theme; }       // with settings overrides applied
	const Theme &baseTheme() const { return m_base; }    // as chosen / edited in the Theme Studio
	QList<Theme> availableThemes() const;

	// Applies a theme to the whole application and remembers it. `live` is for previews that
	// change many times a second: the application style sheet follows once the changes pause.
	void setTheme(const Theme &theme, bool persist = true, bool live = false);
	void loadInitialTheme();

	bool saveUserTheme(const Theme &theme, QString *errorMessage = nullptr);
	bool deleteUserTheme(const QString &id);
	bool exportTheme(const Theme &theme, const QString &filePath, QString *errorMessage = nullptr);
	bool importTheme(const QString &filePath, Theme *out, QString *errorMessage = nullptr);
	static QString userThemesDir();
	// Themes from extensions; re-applies the current one if it came from an extension.
	void setExtensionThemes(const QList<ExtensionTheme> &themes);
	// Icons contributed by extensions ("name" -> svg/png file), usable wherever RYTE takes an icon name.
	void setExtensionIcons(const QHash<QString, QString> &icons);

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
	void applyStyleSheet();

	Theme m_base;
	Theme m_theme;
	QList<ExtensionTheme> m_extensionThemes;
	QHash<QString, QString> m_extensionIcons;
	bool m_reapplyPending = false;
	QString m_pendingStyleSheet;
	QTimer m_styleSheetTimer;
	mutable QHash<QString, QIcon> m_iconCache;
};

#define RYTE_THEME (ThemeManager::instance())
