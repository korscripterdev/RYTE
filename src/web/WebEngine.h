#pragma once

#include <QString>
#include <QUrl>
#include <QWebEnginePage>
#include <functional>

class QWebEngineProfile;
class QWebEngineSettings;

// Shared pieces of RYTE's web support (Qt WebEngine / Chromium):
// - the browser profile (cookies and cache kept between sessions, downloads)
// - "ryte://" URLs that serve the bundled fonts to web pages
// - the style injected into pages so they match the IDE (font, scrollbars, selection)
// - turning address-bar input into a URL or a web search
namespace RyteWeb {

// Must run before QApplication is created.
void registerSchemes();

QWebEngineProfile *browserProfile();  // persistent, RYTE-styled
QWebEngineProfile *previewProfile();  // for HTML previews: off the record, pages shown as written

void applyBrowserSettings(QWebEngineSettings *settings);
QUrl urlFromInput(const QString &input); // URL as typed, or a search
QUrl searchUrl(const QString &terms);
QString startPageHtml();

// Pages that want a new window (target=_blank, window.open) get a new RYTE tab.
void setNewTabHandler(std::function<QWebEnginePage *()> handler);

class WebPage : public QWebEnginePage
{
	Q_OBJECT

public:
	explicit WebPage(QWebEngineProfile *profile, QObject *parent = nullptr);

signals:
	void consoleMessage(const QString &message);

protected:
	QWebEnginePage *createWindow(WebWindowType type) override;
	void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString &message, int line, const QString &source) override;
};

}
