#pragma once

#include "core/FileSearch.h"
#include "editor/EditorTab.h"

#include <QFutureWatcher>
#include <QHash>

#include <functional>

class CodeEditor;
class QLabel;
class QLineEdit;
class QSpinBox;
class QToolButton;

// A search editor: search results as an editor tab, like VS Code's
// "Open in Editor". The query bar re-runs the search; the results keep
// context lines and can be saved as a .code-search file and opened again.
// Double-click, Enter or F12 on a result line opens that place.
class SearchEditorTab : public EditorTab
{
	Q_OBJECT

public:
	struct Settings {
		QString query;
		QString include;
		QString exclude;
		bool matchCase = false;
		bool wholeWord = false;
		bool regex = false;
		int contextLines = 1;
	};

	explicit SearchEditorTab(QWidget *parent = nullptr);

	void setSearch(const Settings &settings, bool run = true);
	bool load(const QString &path); // a .code-search file
	void setOpenTextsProvider(std::function<QHash<QString, QString>()> provider) { m_openTexts = std::move(provider); }
	void focusQuery();
	void runSearch();

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("search"); }
	bool save() override;
	bool saveAs(const QString &path) override;

	static bool isSearchFile(const QString &path);

signals:
	void openLocation(const QString &path, int line, int column);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void showResults();
	QString header() const;
	bool openLineAt(int blockNumber);
	Settings current() const;

	struct Location {
		QString path;
		int line = 0;
		int column = 0;
	};
	QString m_path;
	CodeEditor *m_editor;
	QLineEdit *m_query;
	QLineEdit *m_include;
	QLineEdit *m_exclude;
	QToolButton *m_case;
	QToolButton *m_word;
	QToolButton *m_regex;
	QSpinBox *m_context;
	QLabel *m_summary;
	QHash<int, Location> m_locations; // result line (block) -> place
	QFutureWatcher<QList<SearchHit>> m_watcher;
	std::function<QHash<QString, QString>()> m_openTexts;
	QString m_lastQuery;
};
