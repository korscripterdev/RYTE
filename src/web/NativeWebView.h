#pragma once

#include <QKeySequence>
#include <QUrl>
#include <QWidget>

// The engine behind RYTE's web browser tab. Each platform uses its current
// system web view so sites see a modern browser (Google blocks the older
// Chromium inside Qt WebEngine with a reCAPTCHA):
// - Windows: Microsoft Edge WebView2
// - macOS:   WKWebView (Safari's engine)
// - otherwise, or when the system engine is missing: Qt WebEngine
class NativeWebView : public QWidget
{
	Q_OBJECT

public:
	static NativeWebView *create(QWidget *parent);

	virtual void load(const QUrl &url) = 0;
	// Shows a page made by RYTE (the start page). The HTML may use fontUrl().
	virtual void setHtml(const QString &html) = 0;
	virtual void back() = 0;
	virtual void forward() = 0;
	virtual void reload() = 0;
	virtual void stop() = 0;
	virtual bool canGoBack() const = 0;
	virtual bool canGoForward() const = 0;
	virtual QUrl url() const = 0;
	virtual QString title() const = 0;
	virtual void setZoomFactor(qreal factor) = 0;
	virtual void runJavaScript(const QString &script) = 0;

	// Developer tools: docked beside the page when the engine allows it,
	// otherwise in their own window.
	virtual bool canDockDevTools() const { return false; }
	virtual QWidget *createDockedDevTools(QWidget *parent) { Q_UNUSED(parent); return nullptr; }
	virtual void setDevToolsVisible(bool visible) = 0;

	// Re-reads browser.* settings and the theme (JavaScript, page style, colors).
	virtual void applySettings() = 0;

	// Address of the bundled interface font for pages made by RYTE ("" = none).
	virtual QString fontUrl() const = 0;
	// The same for the style added to other sites (may differ when fontUrl() is a large data: URL).
	virtual QString pageFontUrl() const { return fontUrl(); }

	// Find in page; an empty text clears the highlight.
	void findText(const QString &text, bool backwards);

signals:
	void urlChanged(const QUrl &url);
	void titleChanged(const QString &title);
	void loadStarted();
	void loadProgress(int percent);
	void loadFinished(bool ok);
	void historyChanged();
	void newWindowRequested(const QUrl &url);

protected:
	explicit NativeWebView(QWidget *parent);

	// Keys pressed inside a native web view never reach Qt; run RYTE's
	// shortcut (tab shortcuts first, then menu commands) if one matches.
	bool dispatchShortcut(const QKeySequence &keys);

	// JavaScript that adds RYTE's selection color, scrollbars and font to every
	// page; empty when Settings › Web Browser › RYTE Style is off.
	QString pageStyleScript() const;
};
