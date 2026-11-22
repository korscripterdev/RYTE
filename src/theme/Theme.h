#pragma once

#include <QColor>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QList>

struct ThemeColorKey {
	QString key;
	QString label;
	QString group;
};

// A complete, user-editable description of RYTE's look: colors, shape,
// transparency, background, icons, fonts and motion.
struct Theme {
	QString id;
	QString name;
	QString author;
	bool dark = true;
	bool builtIn = false;

	QMap<QString, QColor> colors;

	// Shape
	int radiusSmall = 6;    // buttons, inputs, list items
	int radiusMedium = 10;  // tabs, cards
	int radiusLarge = 14;   // panels, popups, dialogs
	int borderWidth = 1;
	int panelGap = 6;       // gap between the rounded panels

	// Transparency
	double windowOpacity = 1.0;
	double panelOpacity = 1.0;

	// Background
	QString backgroundImage;
	double backgroundOpacity = 0.35;
	QString backgroundMode = QStringLiteral("cover"); // cover | contain | tile | center | stretch

	// Icons
	int iconSize = 22;
	QMap<QString, QString> iconOverrides; // icon name -> file path (svg/png)

	// Syntax colors for one language over the general ones: language id -> (syntax* key -> color).
	QMap<QString, QMap<QString, QColor>> languageColors;
	QColor syntaxColor(const QString &key, const QString &languageId) const;

	// Fonts
	QString uiFontFamily;
	int uiFontSize = 12;
	QString editorFontFamily;
	int editorFontSize = 12;

	// Motion
	bool animations = true;
	int animationMs = 200;
	QString easing = QStringLiteral("OutCubic");
	bool smoothCaret = true;
	bool smoothScroll = true;
	bool caretFade = true;

	QColor color(const QString &key) const;
	QColor panelColor(const QString &key) const; // applies panelOpacity

	QJsonObject toJson() const;
	static Theme fromJson(const QJsonObject &obj, const Theme &base);
	static Theme oledDefaults();

	static const QList<ThemeColorKey> &colorKeys();
	static QStringList easingNames();
	static QColor parseColor(const QString &text); // #RRGGBB, #RRGGBBAA or a color name
};
