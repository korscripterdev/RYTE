#pragma once

#include "editor/Languages.h"
#include "lsp/LspClient.h"

#include <QPlainTextEdit>
#include <QPointer>
#include <QTimer>

class QCompleter;
class QStandardItemModel;
class QVariantAnimation;
class SyntaxHighlighter;

class CodeEditor : public QPlainTextEdit
{
	Q_OBJECT

public:
	explicit CodeEditor(QWidget *parent = nullptr);
	~CodeEditor() override;

	void setFilePath(const QString &path) { m_filePath = path; }
	QString filePath() const { return m_filePath; }

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }

	void setLspClient(LspClient *client);
	LspClient *lspClient() const { return m_lsp; }
	void setDiagnostics(const QList<LspDiagnostic> &diagnostics);
	const QList<LspDiagnostic> &diagnostics() const { return m_diagnostics; }

	void setFindHighlights(const QString &term, bool caseSensitive, bool regex);
	void applyTheme();
	void applySettings();

	void goToLine(int line, int column = 0);
	void toggleLineComment();
	void duplicateLines();
	void moveLines(int direction);
	void indentSelection(bool unindent);
	void triggerCompletion(bool explicitRequest);
	void formatDocument();
	void goToDefinition();

	int gutterWidth() const;
	void paintGutter(QPaintEvent *event);

signals:
	void definitionRequested(const QString &path, int line, int column);
	void cursorInfoChanged(int line, int column);
	void statusMessage(const QString &message);

protected:
	void resizeEvent(QResizeEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	void updateGutterWidth();
	void updateGutter(const QRect &rect, int dy);
	void updateExtraSelections();
	void onCursorMoved();
	void insertCompletion(const QModelIndex &index);
	void showCompletions(const QList<LspCompletionItem> &items, const QString &prefix, bool explicitRequest);
	QString wordPrefix() const;
	QString indentUnit() const;
	QString lineIndent(const QTextBlock &block) const;
	bool handleAutoClose(QKeyEvent *event);
	bool handleNewline();
	void showHover();
	int positionFor(int line, int character) const;

	// Caret animation
	void moveCaret(bool animate);
	void restartBlink();

	QWidget *m_gutter = nullptr;
	SyntaxHighlighter *m_highlighter = nullptr;
	const LanguageDef *m_lang = nullptr;
	QString m_filePath;

	QPointer<LspClient> m_lsp;
	QTimer m_changeTimer;
	QList<LspDiagnostic> m_diagnostics;
	QList<QTextEdit::ExtraSelection> m_findSelections;

	QCompleter *m_completer = nullptr;
	QStandardItemModel *m_completionModel = nullptr;
	int m_completionRequest = 0;

	QVariantAnimation *m_caretAnimation = nullptr;
	QVariantAnimation *m_caretFade = nullptr;
	QRectF m_caretRect;
	qreal m_caretOpacity = 1.0;
	bool m_caretOn = true;
	QTimer m_blinkTimer;

	QVariantAnimation *m_scrollAnimation = nullptr;
	int m_scrollTarget = 0;

	QTimer m_hoverTimer;
	QPoint m_hoverPos;

	int m_tabSize = 4;
	bool m_insertSpaces = true;
	bool m_autoClose = true;
	bool m_indentGuides = true;
};
