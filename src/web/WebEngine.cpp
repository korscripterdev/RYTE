#include "web/WebEngine.h"

#include "core/Fonts.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrlQuery>
#include <QWebEngineDownloadRequest>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>

namespace RyteWeb {

namespace {

// Serves ryte://fonts/<file> from the bundled fonts so pages can use RYTE's interface font.
class FontSchemeHandler : public QWebEngineUrlSchemeHandler
{
public:
	using QWebEngineUrlSchemeHandler::QWebEngineUrlSchemeHandler;

	void requestStarted(QWebEngineUrlRequestJob *job) override
	{
		const QUrl url = job->requestUrl();
		const QString name = QFileInfo(url.path()).fileName();
		QFile file(QStringLiteral(":/fonts/") + name);
		if (url.host() != QLatin1String("fonts") || !file.open(QIODevice::ReadOnly)) {
			job->fail(QWebEngineUrlRequestJob::UrlNotFound);
			return;
		}
		auto *buffer = new QBuffer(job);
		buffer->setData(file.readAll());
		buffer->open(QIODevice::ReadOnly);
		// Fonts are fetched cross-origin from web pages, so allow any origin.
		job->setAdditionalResponseHeaders({ { QByteArrayLiteral("Access-Control-Allow-Origin"), QByteArrayLiteral("*") } });
		job->reply("font/ttf", buffer);
	}
};

std::function<void(const QUrl &)> &newTabHandler()
{
	static std::function<void(const QUrl &)> handler;
	return handler;
}

QString cssColor(const QColor &c)
{
	return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

} // namespace

QString pageStyleCss(const QString &fontUrl)
{
	const Theme &t = RYTE_THEME.theme();
	QString css = QStringLiteral(
		"::selection{background:%1;}"
		"::-webkit-scrollbar{width:11px;height:11px;background:transparent;}"
		"::-webkit-scrollbar-thumb{background:%2;border-radius:6px;border:3px solid transparent;background-clip:content-box;}"
		"::-webkit-scrollbar-thumb:hover{background:%3;border:3px solid transparent;background-clip:content-box;}"
		"::-webkit-scrollbar-corner{background:transparent;}")
					  .arg(cssColor(t.color("selection")), cssColor(t.color("scrollbar")), cssColor(t.color("scrollbarHover")));
	if (!fontUrl.isEmpty() && !Fonts::interfaceFamily().isEmpty()) {
		css += QStringLiteral("@font-face{font-family:'RYTE UI';src:url('%1');font-weight:300 900;font-style:normal;}").arg(fontUrl);
	}
	css += QStringLiteral("body,input,textarea,button,select{font-family:'RYTE UI',system-ui,-apple-system,sans-serif !important;}");
	return css;
}

namespace {

void installPageStyle(QWebEngineProfile *profile)
{
	QWebEngineScriptCollection *scripts = profile->scripts();
	for (const QWebEngineScript &old : scripts->find(QStringLiteral("ryte-style"))) {
		scripts->remove(old);
	}
	if (!Settings::boolValue("browser.themeStyle")) {
		return;
	}
	QString css = pageStyleCss(QStringLiteral("ryte://fonts/suite-variable.ttf"));
	css.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('`'), QStringLiteral("\\`"));
	QWebEngineScript script;
	script.setName(QStringLiteral("ryte-style"));
	script.setInjectionPoint(QWebEngineScript::DocumentReady);
	script.setWorldId(QWebEngineScript::ApplicationWorld);
	script.setRunsOnSubFrames(true);
	script.setSourceCode(QStringLiteral(
		"(function(){var s=document.getElementById('ryte-style');if(!s){s=document.createElement('style');s.id='ryte-style';"
		"(document.head||document.documentElement).appendChild(s);}s.textContent=`%1`;})();").arg(css));
	scripts->insert(script);
}

} // namespace

void registerSchemes()
{
	QWebEngineUrlScheme scheme("ryte");
	scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
	scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::CorsEnabled | QWebEngineUrlScheme::ContentSecurityPolicyIgnored);
	QWebEngineUrlScheme::registerScheme(scheme);
}

QWebEngineProfile *browserProfile()
{
	static QWebEngineProfile *profile = [] {
		auto *p = new QWebEngineProfile(QStringLiteral("RYTE"), qApp);
		p->installUrlSchemeHandler("ryte", new FontSchemeHandler(p));
		p->setHttpCacheType(QWebEngineProfile::DiskHttpCache);
		p->setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies);
		// Google answers with a reCAPTCHA when the user agent doesn't look like a
		// real Chrome: drop the "QtWebEngine/x.y" token and report Windows like
		// Chrome does ("Windows NT 10.0" on Windows 10 and 11).
		QString agent = p->httpUserAgent();
		agent.remove(QRegularExpression(QStringLiteral("QtWebEngine/\\S+\\s*")));
		agent.replace(QRegularExpression(QStringLiteral("Windows NT [0-9.]+")), QStringLiteral("Windows NT 10.0"));
		p->setHttpUserAgent(agent);
		// Accept-Language from the system's languages, like a browser.
		QStringList languages;
		qreal q = 1.0;
		for (const QString &lang : QLocale::system().uiLanguages()) {
			languages << (q >= 1.0 ? lang : QStringLiteral("%1;q=%2").arg(lang).arg(q, 0, 'f', 1));
			q = qMax(0.1, q - 0.1);
		}
		if (!languages.isEmpty()) {
			p->setHttpAcceptLanguage(languages.join(QLatin1Char(',')));
		}
		applyBrowserSettings(p->settings());
		installPageStyle(p);
		// Downloads: ask where to save, like a browser.
		QObject::connect(p, &QWebEngineProfile::downloadRequested, p, [](QWebEngineDownloadRequest *download) {
			const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
			const QString target = QFileDialog::getSaveFileName(QApplication::activeWindow(), QCoreApplication::translate("RyteWeb", "Save Download"),
				QDir(dir).filePath(download->downloadFileName()));
			if (target.isEmpty()) {
				download->cancel();
				return;
			}
			download->setDownloadDirectory(QFileInfo(target).absolutePath());
			download->setDownloadFileName(QFileInfo(target).fileName());
			download->accept();
		});
		const auto refresh = [p] {
			applyBrowserSettings(p->settings());
			installPageStyle(p);
		};
		QObject::connect(&RYTE_THEME, &ThemeManager::themeChanged, p, refresh);
		QObject::connect(Settings::notifier(), &Settings::Notifier::changed, p, [refresh](const QString &key) {
			if (key.startsWith(QLatin1String("browser."))) {
				refresh();
			}
		});
		return p;
	}();
	return profile;
}

QWebEngineProfile *previewProfile()
{
	static QWebEngineProfile *profile = [] {
		auto *p = new QWebEngineProfile(qApp); // off the record
		p->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
		p->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
		return p;
	}();
	return profile;
}

void applyBrowserSettings(QWebEngineSettings *settings)
{
	settings->setAttribute(QWebEngineSettings::JavascriptEnabled, Settings::boolValue("browser.javascript"));
	settings->setAttribute(QWebEngineSettings::ForceDarkMode, Settings::boolValue("browser.forceDarkMode") && RYTE_THEME.theme().dark);
	settings->setAttribute(QWebEngineSettings::ScrollAnimatorEnabled, RYTE_THEME.theme().smoothScroll);
	settings->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
	settings->setAttribute(QWebEngineSettings::PdfViewerEnabled, true);
}

QUrl searchUrl(const QString &terms)
{
	QString pattern = Settings::stringValue("browser.searchUrl");
	if (!pattern.contains(QLatin1String("%s"))) {
		pattern = QStringLiteral("https://www.google.com/search?q=%s");
	}
	pattern.replace(QLatin1String("%s"), QString::fromLatin1(QUrl::toPercentEncoding(terms.trimmed())));
	return QUrl(pattern);
}

QUrl urlFromInput(const QString &input)
{
	const QString text = input.trimmed();
	if (text.isEmpty()) {
		return {};
	}
	static const QRegularExpression scheme(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*:"));
	if (scheme.match(text).hasMatch() && !text.contains(QLatin1Char(' '))) {
		return QUrl(text); // http:, https:, file:, about:, ryte: …
	}
	if (QFileInfo(text).isAbsolute() && QFileInfo::exists(text)) {
		return QUrl::fromLocalFile(text);
	}
	// Looks like a host (has a dot or is localhost, no spaces): open it, otherwise search.
	static const QRegularExpression host(QStringLiteral("^(localhost|[\\w-]+(\\.[\\w-]+)+)(:\\d+)?(/.*)?$"));
	if (!text.contains(QLatin1Char(' ')) && host.match(text).hasMatch()) {
		return QUrl::fromUserInput(text);
	}
	return searchUrl(text);
}

QString startPageHtml(const QString &fontUrl)
{
	const Theme &t = RYTE_THEME.theme();
	const QString placeholder = QCoreApplication::translate("RyteWeb", "Search Google or type a URL").toHtmlEscaped();
	QString pattern = Settings::stringValue("browser.searchUrl");
	if (!pattern.contains(QLatin1String("%s"))) {
		pattern = QStringLiteral("https://www.google.com/search?q=%s");
	}
	return QStringLiteral(R"(<!doctype html><html><head><meta charset="utf-8"><title>%1</title><style>
@font-face{font-family:'RYTE UI';src:url('@RYTE_FONT@');font-weight:300 900;font-style:normal;}
html,body{height:100%;margin:0;background:%2;color:%3;font-family:'RYTE UI',system-ui,sans-serif;}
.wrap{height:100%;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:28px;}
h1{font-weight:700;letter-spacing:6px;font-size:44px;margin:0;color:%3;}
form{width:min(640px,86vw);}
input{width:100%;box-sizing:border-box;padding:15px 20px;font-size:17px;border-radius:%4px;border:1px solid %5;background:%6;color:%3;outline:none;font-family:inherit;}
input:focus{border-color:%7;}
</style></head><body><div class="wrap"><h1>RYTE</h1>
<form onsubmit="go();return false;"><input id="q" autofocus placeholder="%8"></form></div>
<script>
function go(){var t=document.getElementById('q').value.trim();if(!t)return;
var isUrl=/^[a-zA-Z][a-zA-Z0-9+.-]*:/.test(t)||(/^(localhost|[\w-]+(\.[\w-]+)+)(:\d+)?(\/.*)?$/.test(t)&&t.indexOf(' ')<0);
location.href=isUrl?(/^[a-zA-Z][a-zA-Z0-9+.-]*:/.test(t)?t:'https://'+t):'%9'.replace('%s',encodeURIComponent(t));}
</script></body></html>)")
		.arg(QCoreApplication::translate("RyteWeb", "New Tab").toHtmlEscaped(), t.color("background").name(), t.color("text").name())
		.arg(t.radiusLarge)
		.arg(t.color("border").name(), t.color("surfaceAlt").name(), t.color("accent").name(), placeholder, pattern.toHtmlEscaped())
		.replace(QLatin1String("@RYTE_FONT@"), fontUrl);
}

void setNewTabHandler(std::function<void(const QUrl &)> handler)
{
	newTabHandler() = std::move(handler);
}

WebPage::WebPage(QWebEngineProfile *profile, QObject *parent)
	: QWebEnginePage(profile, parent)
{
	setBackgroundColor(RYTE_THEME.theme().color("background"));
}

void openNewWindow(const QUrl &url)
{
	if (!url.isValid() || url.isEmpty()) {
		return;
	}
	if (Settings::boolValue("browser.openLinksInRyte") && newTabHandler()) {
		newTabHandler()(url);
	} else {
		QDesktopServices::openUrl(url);
	}
}

QWebEnginePage *WebPage::createWindow(WebWindowType)
{
	// The browser tab may use another engine, so only take the address the
	// new window would load and open it as a RYTE tab (or in the system browser).
	auto *temp = new QWebEnginePage(profile(), this);
	connect(temp, &QWebEnginePage::urlChanged, temp, [temp](const QUrl &url) {
		openNewWindow(url);
		temp->deleteLater();
	});
	return temp;
}

void WebPage::javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString &message, int line, const QString &source)
{
	const char *kind = level == ErrorMessageLevel ? "error" : level == WarningMessageLevel ? "warning" : "log";
	emit consoleMessage(QStringLiteral("[%1] %2 (%3:%4)").arg(QString::fromLatin1(kind), message, QFileInfo(QUrl(source).path()).fileName()).arg(line));
}

}
