#include "web/ExtensionWebview.h"

#include "extensions/ExtensionManager.h"
#include "theme/ThemeManager.h"
#include "web/WebEngine.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineView>

namespace {

constexpr auto kMarker = "__ryte_webview__:";

// Messages from the page arrive as console messages with a marker.
class BridgePage : public QWebEnginePage
{
public:
	BridgePage(QWebEngineProfile *profile, const QString &panelId, QObject *parent)
		: QWebEnginePage(profile, parent)
		, m_panelId(panelId)
	{
	}

protected:
	void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString &message, int line, const QString &source) override
	{
		if (message.startsWith(QLatin1String(kMarker))) {
			const QJsonDocument doc = QJsonDocument::fromJson(message.mid(int(qstrlen(kMarker))).toUtf8());
			const QJsonValue value = doc.isArray() && doc.array().size() == 1 ? doc.array().first() : QJsonValue();
			ExtensionManager::instance().webviewMessage(m_panelId, value);
			return;
		}
		const QString owner = m_panelId.section(QLatin1Char('#'), 0, 0);
		const QString kind = level == ErrorMessageLevel ? QStringLiteral("error") : level == WarningMessageLevel ? QStringLiteral("warning") : QStringLiteral("info");
		emit ExtensionManager::instance().log(kind, owner, QStringLiteral("webview: %1 (%2:%3)").arg(message, QUrl(source).fileName()).arg(line));
	}

	bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override
	{
		// Links leave the webview for the system browser.
		if (type == NavigationTypeLinkClicked && (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))) {
			RyteWeb::openNewWindow(url);
			return false;
		}
		return QWebEnginePage::acceptNavigationRequest(url, type, isMainFrame);
	}

private:
	QString m_panelId;
};

} // namespace

ExtensionWebview::ExtensionWebview(const QString &panelId, const QString &title, const QString &extensionPath, bool enableScripts, QWidget *parent)
	: EditorTab(parent)
	, m_panelId(panelId)
	, m_title(title)
	, m_extensionPath(extensionPath)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_view = new QWebEngineView(this);
	auto *page = new BridgePage(RyteWeb::previewProfile(), panelId, m_view);
	m_view->setPage(page);
	Q_UNUSED(enableScripts) // scripts stay on: the bridge to the extension is a script
	page->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
	page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
	page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
	QWebEngineScript bridge;
	bridge.setName(QStringLiteral("ryte-webview-bridge"));
	bridge.setInjectionPoint(QWebEngineScript::DocumentCreation);
	bridge.setWorldId(QWebEngineScript::MainWorld);
	bridge.setSourceCode(bridgeScript());
	page->scripts().insert(bridge);
	page->setBackgroundColor(RYTE_THEME.theme().color("editorBackground"));
	layout->addWidget(m_view);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &ExtensionWebview::applyTheme);
}

ExtensionWebview::~ExtensionWebview()
{
	if (!m_disposedByExtension) {
		ExtensionManager::instance().webviewDisposed(m_panelId);
	}
}

void ExtensionWebview::disposeFromExtension()
{
	m_disposedByExtension = true;
	emit closeRequested();
}

QString ExtensionWebview::bridgeScript() const
{
	// acquireRyteApi / acquireVsCodeApi, state kept per panel, theme variables.
	return QStringLiteral(R"JS(
(function () {
	const marker = '%1';
	const send = console.log.bind(console);
	let state = undefined;
	try { state = JSON.parse(sessionStorage.getItem('ryte-webview-state')); } catch (e) {}
	let acquired = false;
	function acquire() {
		if (acquired) { return window.__ryteApi; }
		acquired = true;
		window.__ryteApi = Object.freeze({
			postMessage(message) { send(marker + JSON.stringify([message === undefined ? null : message])); },
			getState() { return state; },
			setState(value) { state = value; try { sessionStorage.setItem('ryte-webview-state', JSON.stringify(value)); } catch (e) {} return value; },
		});
		return window.__ryteApi;
	}
	window.acquireRyteApi = acquire;
	window.acquireVsCodeApi = acquire;
	window.__ryteReceive = function (data) { window.dispatchEvent(new MessageEvent('message', { data })); };
	window.__ryteTheme = function (vars, dark) {
		const root = document.documentElement;
		for (const k in vars) { root.style.setProperty(k, vars[k]); }
		if (document.body) {
			document.body.classList.toggle('vscode-dark', dark);
			document.body.classList.toggle('vscode-light', !dark);
			document.body.classList.toggle('ryte-dark', dark);
			document.body.classList.toggle('ryte-light', !dark);
		}
	};
	document.addEventListener('DOMContentLoaded', function () { if (window.__ryteThemeVars) { window.__ryteTheme(window.__ryteThemeVars, window.__ryteThemeDark); } });
})();
)JS").arg(QLatin1String(kMarker));
}

void ExtensionWebview::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	QJsonObject vars;
	const QFont editor = RYTE_THEME.editorFont();
	const auto set = [&vars, &t](const char *ryte, const char *vscode, const char *color) {
		const QString value = t.color(QLatin1String(color)).name(QColor::HexArgb).replace(QRegularExpression(QStringLiteral("^#ff")), QStringLiteral("#"));
		vars.insert(QStringLiteral("--ryte-") + QLatin1String(ryte), value);
		if (vscode) {
			vars.insert(QStringLiteral("--vscode-") + QLatin1String(vscode), value);
		}
	};
	set("background", "editor-background", "editorBackground");
	set("foreground", "editor-foreground", "editorText");
	set("text", "foreground", "text");
	set("muted", "descriptionForeground", "textMuted");
	set("accent", "focusBorder", "accent");
	set("accent-text", "button-foreground", "accentText");
	set("button", "button-background", "accent");
	set("surface", "sideBar-background", "surface");
	set("elevated", "editorWidget-background", "elevated");
	set("border", "panel-border", "border");
	set("hover", "list-hoverBackground", "hover");
	set("selection", "list-activeSelectionBackground", "selection");
	set("input", "input-background", "surfaceAlt");
	set("error", "errorForeground", "error");
	set("warning", "editorWarning-foreground", "warning");
	set("link", "textLink-foreground", "accent");
	vars.insert(QStringLiteral("--vscode-font-family"), QStringLiteral("system-ui, sans-serif"));
	vars.insert(QStringLiteral("--vscode-font-size"), QStringLiteral("13px"));
	vars.insert(QStringLiteral("--vscode-editor-font-family"), QStringLiteral("'%1', monospace").arg(editor.family()));
	vars.insert(QStringLiteral("--vscode-editor-font-size"), QStringLiteral("%1px").arg(editor.pointSize() > 0 ? editor.pointSize() + 1 : 13));
	vars.insert(QStringLiteral("--ryte-editor-font"), QStringLiteral("'%1', monospace").arg(editor.family()));
	const QString json = QString::fromUtf8(QJsonDocument(vars).toJson(QJsonDocument::Compact));
	const QString dark = t.dark ? QStringLiteral("true") : QStringLiteral("false");
	m_view->page()->runJavaScript(QStringLiteral("window.__ryteThemeVars = %1; window.__ryteThemeDark = %2; if (window.__ryteTheme) { window.__ryteTheme(%1, %2); }").arg(json, dark));
	m_view->page()->setBackgroundColor(t.color("editorBackground"));
}

void ExtensionWebview::setTitle(const QString &title)
{
	m_title = title;
	emit titleChanged();
}

void ExtensionWebview::setHtml(const QString &html)
{
	m_html = html;
	// Relative links (styles, scripts, images) resolve inside the extension folder.
	const QUrl base = QUrl::fromLocalFile(QDir(m_extensionPath).absolutePath() + QLatin1Char('/'));
	m_view->setHtml(html, base);
	connect(m_view, &QWebEngineView::loadFinished, this, &ExtensionWebview::applyTheme, Qt::UniqueConnection);
}

void ExtensionWebview::postMessage(const QJsonValue &message)
{
	const QString json = QString::fromUtf8(QJsonDocument(QJsonArray { message }).toJson(QJsonDocument::Compact));
	m_view->page()->runJavaScript(QStringLiteral("window.__ryteReceive && window.__ryteReceive(%1[0]);").arg(json));
}
