#pragma once

#include "editor/EditorTab.h"

#include <QJsonValue>

class QWebEngineView;

// A webview panel created by an extension (ryte.window.createWebviewPanel).
// The page talks to the extension with acquireRyteApi() / acquireVsCodeApi():
// postMessage(), getState() / setState(), and "message" events. RYTE's theme
// colors are CSS variables (--ryte-*, and VS Code's --vscode-* names).
class ExtensionWebview : public EditorTab
{
	Q_OBJECT

public:
	ExtensionWebview(const QString &panelId, const QString &title, const QString &extensionPath, bool enableScripts, QWidget *parent = nullptr);
	~ExtensionWebview() override;

	QString title() const override { return m_title; }
	QString iconName() const override { return QStringLiteral("extensions"); }
	QString panelId() const { return m_panelId; }

	void setTitle(const QString &title);
	void setHtml(const QString &html);
	void postMessage(const QJsonValue &message);
	void disposeFromExtension(); // closed by the extension: don't report it back

signals:
	void closeRequested();

private:
	QString bridgeScript() const;
	void applyTheme();

	QString m_panelId;
	QString m_title;
	QString m_extensionPath;
	QString m_html;
	QWebEngineView *m_view;
	bool m_disposedByExtension = false;
};
