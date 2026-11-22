#pragma once

#include "editor/EditorTab.h"
#include "theme/Theme.h"

#include <QTimer>

class QComboBox;
class QScrollArea;
class QVBoxLayout;
class CodeEditor;

// "Theme Studio": edit every aspect of a theme with a live preview, then save,
// import or export it as a .json file.
class ThemeEditor : public EditorTab
{
	Q_OBJECT

public:
	explicit ThemeEditor(QWidget *parent = nullptr);

	QString title() const override { return tr("Theme Studio"); }
	QString iconName() const override { return QStringLiteral("palette"); }
	bool isModified() const override { return m_dirty; }
	bool save() override;

private:
	void loadTheme(const Theme &theme);
	void rebuildForm();
	void reloadThemeList(const QString &selectId);
	void changed();
	void setDirty(bool dirty);
	void newTheme();
	void importTheme();
	void exportTheme();
	void deleteTheme();
	void revert();

	QWidget *section(QVBoxLayout *parent, const QString &title, const QString &subtitle = QString());
	QWidget *colorRow(const QString &key, const QString &label);
	QWidget *sliderRow(const QString &label, int min, int max, int value, const QString &suffix, std::function<void(int)> apply);

	Theme m_working;
	Theme m_original;
	bool m_dirty = false;
	QComboBox *m_themes = nullptr;
	QScrollArea *m_scroll = nullptr;
	CodeEditor *m_preview = nullptr;
	QTimer m_applyTimer;
	QString m_languageForColors; // the language shown in "Syntax colors per language"
};
