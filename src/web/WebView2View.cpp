// Microsoft Edge WebView2 backend for the browser tab (Windows).
#include "web/NativeWebView.h"

#if defined(Q_OS_WIN) && defined(RYTE_HAS_WEBVIEW2)

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>

#include <functional>

#include <windows.h>
#include <shlwapi.h>
#include <wrl.h>

#include <WebView2.h>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

// Bundled fonts are served from this made-up host (requests never leave the app).
const wchar_t kFontHost[] = L"https://ryte.local/*";

QString takeString(LPWSTR text)
{
	const QString result = text ? QString::fromWCharArray(text) : QString();
	if (text) {
		CoTaskMemFree(text);
	}
	return result;
}

std::wstring wide(const QString &text)
{
	return text.toStdWString();
}

// One environment (browser process and profile folder) shared by all browser tabs.
class Environment
{
public:
	using Ready = std::function<void(ICoreWebView2Environment *)>;

	static void get(const Ready &ready)
	{
		Environment &e = instance();
		if (e.m_env || e.m_failed) {
			ready(e.m_env.Get());
			return;
		}
		e.m_waiting.push_back(ready);
		if (e.m_waiting.size() > 1) {
			return; // already being created
		}
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/WebView2");
		QDir().mkpath(folder);
		if (Settings::boolValue("browser.forceDarkMode") && RYTE_THEME.theme().dark) {
			// Dark pages for sites without a dark theme, like Qt WebEngine's ForceDarkMode.
			QByteArray args = qgetenv("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS");
			args += args.isEmpty() ? "" : " ";
			qputenv("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", args + "--enable-features=WebContentsForceDark");
		}
		const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, wide(QDir::toNativeSeparators(folder)).c_str(), nullptr,
			Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([](HRESULT result, ICoreWebView2Environment *env) -> HRESULT {
				instance().finish(SUCCEEDED(result) ? env : nullptr);
				return S_OK;
			}).Get());
		if (FAILED(hr)) {
			e.finish(nullptr);
		}
	}

private:
	static Environment &instance()
	{
		static Environment e;
		return e;
	}

	void finish(ICoreWebView2Environment *env)
	{
		m_env = env;
		m_failed = !env;
		const std::vector<Ready> waiting = std::move(m_waiting);
		m_waiting.clear();
		for (const Ready &ready : waiting) {
			ready(env);
		}
	}

	ComPtr<ICoreWebView2Environment> m_env;
	bool m_failed = false;
	std::vector<Ready> m_waiting;
};

Qt::Key qtKey(UINT vk)
{
	if (vk >= 'A' && vk <= 'Z') {
		return Qt::Key(Qt::Key_A + int(vk - 'A'));
	}
	if (vk >= '0' && vk <= '9') {
		return Qt::Key(Qt::Key_0 + int(vk - '0'));
	}
	if (vk >= VK_F1 && vk <= VK_F24) {
		return Qt::Key(Qt::Key_F1 + int(vk - VK_F1));
	}
	switch (vk) {
	case VK_LEFT: return Qt::Key_Left;
	case VK_RIGHT: return Qt::Key_Right;
	case VK_UP: return Qt::Key_Up;
	case VK_DOWN: return Qt::Key_Down;
	case VK_PRIOR: return Qt::Key_PageUp;
	case VK_NEXT: return Qt::Key_PageDown;
	case VK_HOME: return Qt::Key_Home;
	case VK_END: return Qt::Key_End;
	case VK_TAB: return Qt::Key_Tab;
	case VK_RETURN: return Qt::Key_Return;
	case VK_ESCAPE: return Qt::Key_Escape;
	case VK_DELETE: return Qt::Key_Delete;
	case VK_OEM_COMMA: return Qt::Key_Comma;
	case VK_OEM_PERIOD: return Qt::Key_Period;
	case VK_OEM_PLUS: return Qt::Key_Equal;
	case VK_OEM_MINUS: return Qt::Key_Minus;
	case VK_OEM_1: return Qt::Key_Semicolon;
	case VK_OEM_2: return Qt::Key_Slash;
	case VK_OEM_3: return Qt::Key_QuoteLeft;
	case VK_OEM_4: return Qt::Key_BracketLeft;
	case VK_OEM_5: return Qt::Key_Backslash;
	case VK_OEM_6: return Qt::Key_BracketRight;
	case VK_OEM_7: return Qt::Key_Apostrophe;
	default: return Qt::Key_unknown;
	}
}

class WebView2View : public NativeWebView
{
public:
	explicit WebView2View(QWidget *parent)
		: NativeWebView(parent)
	{
		// WebView2 draws into a child of this widget's own window.
		setAttribute(Qt::WA_NativeWindow);
		setAttribute(Qt::WA_NoSystemBackground);
		setFocusPolicy(Qt::StrongFocus);
		const HWND hwnd = reinterpret_cast<HWND>(winId());
		QPointer<WebView2View> self(this);
		Environment::get([self, hwnd](ICoreWebView2Environment *env) {
			if (!self) {
				return;
			}
			if (!env) {
				emit self->loadFinished(false);
				return;
			}
			self->m_env = env;
			env->CreateCoreWebView2Controller(hwnd,
				Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([self](HRESULT result, ICoreWebView2Controller *controller) -> HRESULT {
					if (!self) {
						if (controller) {
							controller->Close();
						}
						return S_OK;
					}
					if (SUCCEEDED(result) && controller) {
						self->created(controller);
					} else {
						emit self->loadFinished(false);
					}
					return S_OK;
				}).Get());
		});
	}

	~WebView2View() override
	{
		if (m_controller) {
			m_controller->Close();
		}
	}

	void load(const QUrl &url) override
	{
		run([this, url] { m_view->Navigate(wide(url.toString(QUrl::FullyEncoded)).c_str()); });
	}
	void setHtml(const QString &html) override
	{
		run([this, html] { m_view->NavigateToString(wide(html).c_str()); });
	}
	void back() override { run([this] { m_view->GoBack(); }); }
	void forward() override { run([this] { m_view->GoForward(); }); }
	void reload() override { run([this] { m_view->Reload(); }); }
	void stop() override { run([this] { m_view->Stop(); }); }
	bool canGoBack() const override { return m_canGoBack; }
	bool canGoForward() const override { return m_canGoForward; }
	QUrl url() const override { return m_url; }
	QString title() const override { return m_title; }
	void setZoomFactor(qreal factor) override
	{
		m_zoom = factor;
		if (m_controller) {
			m_controller->put_ZoomFactor(factor);
		}
	}
	void runJavaScript(const QString &script) override
	{
		run([this, script] { m_view->ExecuteScript(wide(script).c_str(), nullptr); });
	}
	void setDevToolsVisible(bool visible) override
	{
		// WebView2 only offers DevTools in their own window.
		if (visible) {
			run([this] { m_view->OpenDevToolsWindow(); });
		}
	}
	QString fontUrl() const override { return QStringLiteral("https://ryte.local/fonts/suite-variable.ttf"); }

	void applySettings() override
	{
		if (!m_view) {
			return; // applied once the view exists
		}
		const Theme &theme = RYTE_THEME.theme();
		ComPtr<ICoreWebView2Settings> settings;
		if (SUCCEEDED(m_view->get_Settings(&settings))) {
			settings->put_IsScriptEnabled(Settings::boolValue("browser.javascript"));
		}
		ComPtr<ICoreWebView2Controller2> controller2;
		if (SUCCEEDED(m_controller.As(&controller2))) {
			const QColor bg = theme.color("background");
			COREWEBVIEW2_COLOR color;
			color.A = 255;
			color.R = BYTE(bg.red());
			color.G = BYTE(bg.green());
			color.B = BYTE(bg.blue());
			controller2->put_DefaultBackgroundColor(color);
		}
		// prefers-color-scheme follows the RYTE theme.
		ComPtr<ICoreWebView2_13> view13;
		ComPtr<ICoreWebView2Profile> profile;
		if (SUCCEEDED(m_view.As(&view13)) && SUCCEEDED(view13->get_Profile(&profile))) {
			profile->put_PreferredColorScheme(theme.dark ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK : COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT);
		}
		// The RYTE page style, for new documents and the current one.
		if (!m_styleScriptId.empty()) {
			m_view->RemoveScriptToExecuteOnDocumentCreated(m_styleScriptId.c_str());
			m_styleScriptId.clear();
		}
		const QString style = pageStyleScript();
		if (style.isEmpty()) {
			m_view->ExecuteScript(L"(function(){var s=document.getElementById('ryte-style');if(s)s.remove();})();", nullptr);
			return;
		}
		QPointer<WebView2View> self(this);
		m_view->AddScriptToExecuteOnDocumentCreated(wide(style).c_str(),
			Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>([self](HRESULT result, LPCWSTR id) -> HRESULT {
				if (self && SUCCEEDED(result) && id) {
					self->m_styleScriptId = id;
				}
				return S_OK;
			}).Get());
		m_view->ExecuteScript(wide(style).c_str(), nullptr);
	}

protected:
	void resizeEvent(QResizeEvent *event) override
	{
		NativeWebView::resizeEvent(event);
		updateBounds();
	}

	void showEvent(QShowEvent *event) override
	{
		NativeWebView::showEvent(event);
		if (m_controller) {
			m_controller->put_IsVisible(TRUE);
			updateBounds();
		}
		if (!m_watchingWindow && window()) {
			window()->installEventFilter(this);
			m_watchingWindow = true;
		}
	}

	void hideEvent(QHideEvent *event) override
	{
		NativeWebView::hideEvent(event);
		if (m_controller) {
			m_controller->put_IsVisible(FALSE);
		}
	}

	void focusInEvent(QFocusEvent *event) override
	{
		NativeWebView::focusInEvent(event);
		if (m_controller) {
			m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
		}
	}

	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched == window() && event->type() == QEvent::Move && m_controller) {
			m_controller->NotifyParentWindowPositionChanged(); // keeps popups (selects, menus) in place
		}
		return NativeWebView::eventFilter(watched, event);
	}

private:
	// Calls made before WebView2 is ready run once it is.
	void run(const std::function<void()> &call)
	{
		if (m_view) {
			call();
		} else {
			m_pending.push_back(call);
		}
	}

	void updateBounds()
	{
		if (!m_controller) {
			return;
		}
		RECT bounds;
		GetClientRect(reinterpret_cast<HWND>(winId()), &bounds);
		m_controller->put_Bounds(bounds);
	}

	void created(ICoreWebView2Controller *controller)
	{
		m_controller = controller;
		m_controller->get_CoreWebView2(&m_view);
		ComPtr<ICoreWebView2Settings> settings;
		if (SUCCEEDED(m_view->get_Settings(&settings))) {
			settings->put_AreDevToolsEnabled(TRUE);
			settings->put_IsStatusBarEnabled(TRUE);
			settings->put_IsZoomControlEnabled(TRUE);
		}
		m_controller->put_ZoomFactor(m_zoom);
		connectEvents();
		applySettings();
		updateBounds();
		m_controller->put_IsVisible(isVisible() ? TRUE : FALSE);
		if (hasFocus()) {
			m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
		}
		const std::vector<std::function<void()>> pending = std::move(m_pending);
		m_pending.clear();
		for (const auto &call : pending) {
			call();
		}
	}

	void connectEvents()
	{
		EventRegistrationToken token;
		m_view->add_SourceChanged(Callback<ICoreWebView2SourceChangedEventHandler>([this](ICoreWebView2 *view, ICoreWebView2SourceChangedEventArgs *) -> HRESULT {
			LPWSTR source = nullptr;
			view->get_Source(&source);
			m_url = QUrl(takeString(source));
			emit urlChanged(m_url);
			return S_OK;
		}).Get(), &token);
		m_view->add_DocumentTitleChanged(Callback<ICoreWebView2DocumentTitleChangedEventHandler>([this](ICoreWebView2 *view, IUnknown *) -> HRESULT {
			LPWSTR title = nullptr;
			view->get_DocumentTitle(&title);
			m_title = takeString(title);
			emit titleChanged(m_title);
			return S_OK;
		}).Get(), &token);
		m_view->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>([this](ICoreWebView2 *view, IUnknown *) -> HRESULT {
			BOOL back = FALSE;
			BOOL forward = FALSE;
			view->get_CanGoBack(&back);
			view->get_CanGoForward(&forward);
			m_canGoBack = back;
			m_canGoForward = forward;
			emit historyChanged();
			return S_OK;
		}).Get(), &token);
		m_view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>([this](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *) -> HRESULT {
			emit loadStarted();
			emit loadProgress(10);
			return S_OK;
		}).Get(), &token);
		m_view->add_ContentLoading(Callback<ICoreWebView2ContentLoadingEventHandler>([this](ICoreWebView2 *, ICoreWebView2ContentLoadingEventArgs *) -> HRESULT {
			emit loadProgress(60);
			return S_OK;
		}).Get(), &token);
		m_view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>([this](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) -> HRESULT {
			BOOL ok = FALSE;
			args->get_IsSuccess(&ok);
			emit loadProgress(100);
			emit loadFinished(ok);
			return S_OK;
		}).Get(), &token);
		m_view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>([this](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
			LPWSTR uri = nullptr;
			args->get_Uri(&uri);
			args->put_Handled(TRUE);
			const QUrl url(takeString(uri));
			QTimer::singleShot(0, this, [this, url] { emit newWindowRequested(url); });
			return S_OK;
		}).Get(), &token);

		// ryte.local serves the bundled fonts to pages (start page and the RYTE style).
		m_view->AddWebResourceRequestedFilter(kFontHost, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
		m_view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>([this](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) -> HRESULT {
			ComPtr<ICoreWebView2WebResourceRequest> request;
			args->get_Request(&request);
			LPWSTR uri = nullptr;
			request->get_Uri(&uri);
			const QUrl url(takeString(uri));
			QFile file(QStringLiteral(":/fonts/") + QFileInfo(url.path()).fileName());
			ComPtr<ICoreWebView2WebResourceResponse> response;
			if (url.path().startsWith(QLatin1String("/fonts/")) && file.open(QIODevice::ReadOnly)) {
				const QByteArray data = file.readAll();
				ComPtr<IStream> stream;
				stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(data.constData()), UINT(data.size())));
				m_env->CreateWebResourceResponse(stream.Get(), 200, L"OK",
					L"Content-Type: font/ttf\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: max-age=31536000", &response);
			} else {
				m_env->CreateWebResourceResponse(nullptr, 404, L"Not Found", L"", &response);
			}
			args->put_Response(response.Get());
			return S_OK;
		}).Get(), &token);

		// Keys typed in the page don't reach Qt: hand RYTE's shortcuts back to it.
		m_controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([this](ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *args) -> HRESULT {
			COREWEBVIEW2_KEY_EVENT_KIND kind;
			args->get_KeyEventKind(&kind);
			if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
				return S_OK;
			}
			UINT vk = 0;
			args->get_VirtualKey(&vk);
			const Qt::Key key = qtKey(vk);
			if (key == Qt::Key_unknown) {
				return S_OK;
			}
			Qt::KeyboardModifiers mods;
			if (GetKeyState(VK_CONTROL) & 0x8000) {
				mods |= Qt::ControlModifier;
			}
			if (GetKeyState(VK_SHIFT) & 0x8000) {
				mods |= Qt::ShiftModifier;
			}
			if (GetKeyState(VK_MENU) & 0x8000) {
				mods |= Qt::AltModifier;
			}
			if (dispatchShortcut(QKeySequence(QKeyCombination(mods, key)))) {
				args->put_Handled(TRUE);
			}
			return S_OK;
		}).Get(), &token);
	}

	ComPtr<ICoreWebView2Environment> m_env;
	ComPtr<ICoreWebView2Controller> m_controller;
	ComPtr<ICoreWebView2> m_view;
	std::vector<std::function<void()>> m_pending;
	std::wstring m_styleScriptId;
	QUrl m_url;
	QString m_title;
	qreal m_zoom = 1.0;
	bool m_canGoBack = false;
	bool m_canGoForward = false;
	bool m_watchingWindow = false;
};

} // namespace

NativeWebView *createWebView2View(QWidget *parent)
{
	// Use Qt WebEngine instead when the WebView2 runtime isn't installed.
	static const bool available = [] {
		LPWSTR version = nullptr;
		const HRESULT hr = GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
		return SUCCEEDED(hr) && !takeString(version).isEmpty();
	}();
	return available ? new WebView2View(parent) : nullptr;
}

#elif defined(Q_OS_WIN)

NativeWebView *createWebView2View(QWidget *)
{
	return nullptr; // built without the WebView2 SDK
}

#endif
