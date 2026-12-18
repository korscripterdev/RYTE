// Qt WebEngine backend for the browser tab, used where no system web view is
// available (Linux, or Windows without the WebView2 runtime).
#include "web/NativeWebView.h"

#include "theme/ThemeManager.h"
#include "web/WebEngine.h"

#include <QVBoxLayout>
#include <QWebEngineHistory>
#include <QWebEngineView>

namespace {

class QtWebView : public NativeWebView
{
public:
	explicit QtWebView(QWidget *parent)
		: NativeWebView(parent)
	{
		auto *layout = new QVBoxLayout(this);
		layout->setContentsMargins(0, 0, 0, 0);
		m_view = new QWebEngineView(this);
		m_view->setPage(new RyteWeb::WebPage(RyteWeb::browserProfile(), m_view));
		layout->addWidget(m_view);
		setFocusProxy(m_view);

		connect(m_view, &QWebEngineView::urlChanged, this, [this](const QUrl &u) {
			emit urlChanged(u);
			emit historyChanged();
		});
		connect(m_view, &QWebEngineView::titleChanged, this, &NativeWebView::titleChanged);
		connect(m_view, &QWebEngineView::loadStarted, this, &NativeWebView::loadStarted);
		connect(m_view, &QWebEngineView::loadProgress, this, &NativeWebView::loadProgress);
		connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
			emit loadFinished(ok);
			emit historyChanged();
		});
	}

	void load(const QUrl &url) override { m_view->load(url); }
	// A "ryte:" base URL lets the start page load the bundled font.
	void setHtml(const QString &html) override { m_view->setHtml(html, QUrl(QStringLiteral("ryte://start/"))); }
	void back() override { m_view->back(); }
	void forward() override { m_view->forward(); }
	void reload() override { m_view->reload(); }
	void stop() override { m_view->stop(); }
	bool canGoBack() const override { return m_view->history()->canGoBack(); }
	bool canGoForward() const override { return m_view->history()->canGoForward(); }
	QUrl url() const override { return m_view->url(); }
	QString title() const override { return m_view->title(); }
	void setZoomFactor(qreal factor) override { m_view->setZoomFactor(factor); }
	void runJavaScript(const QString &script) override { m_view->page()->runJavaScript(script); }

	bool canDockDevTools() const override { return true; }
	QWidget *createDockedDevTools(QWidget *parent) override
	{
		m_devTools = new QWebEngineView(parent);
		return m_devTools;
	}
	void setDevToolsVisible(bool visible) override
	{
		if (m_devTools) {
			m_view->page()->setDevToolsPage(visible ? m_devTools->page() : nullptr);
		}
	}

	// The shared profile follows settings and theme changes by itself.
	void applySettings() override { m_view->page()->setBackgroundColor(RYTE_THEME.theme().color("background")); }
	QString fontUrl() const override { return QStringLiteral("ryte://fonts/suite-variable.ttf"); }

private:
	QWebEngineView *m_view;
	QWebEngineView *m_devTools = nullptr;
};

} // namespace

NativeWebView *createQtWebView(QWidget *parent)
{
	return new QtWebView(parent);
}
