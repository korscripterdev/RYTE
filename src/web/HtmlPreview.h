#pragma once

#include "editor/EditorTab.h"

#include <QFileSystemWatcher>
#include <QPointF>
#include <QPointer>
#include <QTimer>

class CodeEditorTab;
class QSplitter;
class QToolButton;
class QWebEngineView;

// Live preview of an HTML file rendered by Chromium. Linked CSS, JavaScript
// and images are watched and the page reloads when any of them changes (Live);
// unsaved edits in the editor show up while typing. JavaScript can be turned
// off and Chromium's DevTools opened beside the page.
class HtmlPreview : public EditorTab
{
	Q_OBJECT

public:
	HtmlPreview(const QString &filePath, CodeEditorTab *source, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("eye"); }
	void reload() override;

signals:
	void consoleMessage(const QString &message);
	void openInBrowserRequested(const QUrl &url);

private:
	void scheduleReload();
	void render();
	void watchResources();
	void toggleDevTools(bool on);

	QString m_path;
	QPointer<CodeEditorTab> m_source;
	QWebEngineView *m_view;
	QWebEngineView *m_devTools = nullptr;
	QSplitter *m_split;
	QToolButton *m_live;
	QToolButton *m_js;
	QToolButton *m_devButton;
	QFileSystemWatcher m_watcher;
	QTimer m_timer;
	QPointF m_scroll;
	bool m_restoreScroll = false;
};
