#pragma once

#include "lsp/LspClient.h"

#include <QWidget>

class QTextDocument;

// IntelliSense list: fuzzy filtered, ranked suggestions with kind icons and a
// details pane (signature and documentation). The editor keeps the keyboard
// focus and forwards Up/Down/Page keys; Tab / Enter accept.
class SuggestWidget : public QWidget
{
	Q_OBJECT

public:
	struct Entry
	{
		LspCompletionItem item;
		QString source;   // "lsp", "snippet", "word", "keyword", "symbol"
		int locality = 0; // word suggestions: lower is nearer to the caret
	int boost = 0;	  // added to the filter score (the completion engine's ranking breaks ties)
		// Filled by filter():
		int score = 0;
		QList<int> matches;
		bool recent = false;
	};

	explicit SuggestWidget(QWidget *editor);
	~SuggestWidget() override;

	void setEntries(const QList<Entry> &entries);
	// Filters by the word before the caret; returns the number of visible rows.
	int filter(const QString &prefix);
	void setOptions(int maxVisible, bool containsFilter, const QString &selectionMode, bool inlineDetails, bool showIcons);
	void setEditorFont(const QFont &font);

	void popup(const QRect &globalCursorRect);
	void dismiss();
	bool isOpen() const { return isVisible(); }

	int count() const { return int(m_visible.size()); }
	int currentRow() const { return m_current; }
	const Entry *current() const;
	void setCurrentRow(int row);
	void moveSelection(int delta);  // Up / Down (wraps around)
	void movePage(int direction);   // PageUp / PageDown
	// Replaces the item of the current row (completionItem/resolve answers).
	void updateCurrent(const LspCompletionItem &resolved);

	void toggleDetails();
	bool detailsShown() const { return m_detailsShown; }

	// Remembers accepted suggestions for the "recently used" selection.
	static void noteAccepted(const QString &label, const QString &prefix);

signals:
	void accepted();
	void currentChanged();

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;

private:
	int rowHeight() const;
	int listWidth() const;
	void relayout();
	void ensureVisible();
	void updateDetails();
	QRect listRect() const;
	QRect detailsRect() const;

	QWidget *m_editor;
	QList<Entry> m_all;
	QList<int> m_visible; // indexes into m_all, best first
	int m_current = 0;
	int m_top = 0;
	int m_maxVisible = 12;
	bool m_contains = false;
	QString m_selectionMode = QStringLiteral("first");
	bool m_inlineDetails = false;
	bool m_icons = true;
	bool m_detailsShown = true;
	QFont m_font;
	QString m_prefix;
	QRect m_anchor;
	QTextDocument *m_doc = nullptr;
	int m_listWidth = 360;
	int m_detailsWidth = 0;
};
