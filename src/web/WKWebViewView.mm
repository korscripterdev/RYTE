// WKWebView (Safari's engine) backend for the browser tab (macOS).
// Built without ARC: Objective-C objects are released by hand.
#include "web/NativeWebView.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QDesktopServices>
#include <QFile>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>

class WKWebViewView;

namespace {

NSString *toNS(const QString &text)
{
	return text.toNSString();
}

QString fromNS(NSString *text)
{
	return text ? QString::fromNSString(text) : QString();
}

QUrl fromNSURL(NSURL *url)
{
	return url ? QUrl::fromNSURL(url) : QUrl();
}

// NSEvent -> Qt key sequence. Qt maps Command to Ctrl and Control to Meta on macOS.
QKeySequence keysFor(NSEvent *event)
{
	NSString *chars = event.charactersIgnoringModifiers;
	if (chars.length == 0) {
		return {};
	}
	const unichar c = [chars characterAtIndex:0];
	int key = 0;
	if (c >= NSF1FunctionKey && c <= NSF35FunctionKey) {
		key = Qt::Key_F1 + int(c - NSF1FunctionKey);
	} else if (c == NSLeftArrowFunctionKey) {
		key = Qt::Key_Left;
	} else if (c == NSRightArrowFunctionKey) {
		key = Qt::Key_Right;
	} else if (c == NSUpArrowFunctionKey) {
		key = Qt::Key_Up;
	} else if (c == NSDownArrowFunctionKey) {
		key = Qt::Key_Down;
	} else if (c == '\r') {
		key = Qt::Key_Return;
	} else if (c == '\t') {
		key = Qt::Key_Tab;
	} else if (c == 0x1b) {
		key = Qt::Key_Escape;
	} else if (c >= 0x20 && c < 0x7f) {
		key = QChar(c).toUpper().unicode(); // Qt key codes match Latin-1 for printable keys
	} else {
		return {};
	}
	Qt::KeyboardModifiers mods;
	const NSEventModifierFlags flags = event.modifierFlags;
	if (flags & NSEventModifierFlagCommand) {
		mods |= Qt::ControlModifier;
	}
	if (flags & NSEventModifierFlagControl) {
		mods |= Qt::MetaModifier;
	}
	if (flags & NSEventModifierFlagOption) {
		mods |= Qt::AltModifier;
	}
	if (flags & NSEventModifierFlagShift) {
		mods |= Qt::ShiftModifier;
	}
	return QKeySequence(QKeyCombination(mods, Qt::Key(key)));
}

// WKWebView's default user agent lacks the "Version/x Safari/y" part, which
// makes sites treat it as an unknown browser; add Safari's like Safari does.
NSString *safariUserAgentSuffix()
{
	NSString *version = nil;
	NSBundle *safari = [NSBundle bundleWithPath:@"/Applications/Safari.app"];
	if (safari) {
		version = [safari objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
	}
	if (!version) {
		version = @"18.0";
	}
	return [NSString stringWithFormat:@"Version/%@ Safari/605.1.15", version];
}

} // namespace

// Gets WebKit's callbacks and forwards them to the C++ view.
@interface RyteWKDelegate : NSObject <WKNavigationDelegate, WKUIDelegate>
@property (nonatomic, assign) WKWebViewView *owner;
@end

// Gives RYTE's shortcuts a chance before the page takes the key.
@interface RyteWKWebView : WKWebView
@property (nonatomic, assign) WKWebViewView *owner;
@end

class WKWebViewView : public NativeWebView
{
public:
	explicit WKWebViewView(QWidget *parent)
		: NativeWebView(parent)
	{
		WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
		config.websiteDataStore = [WKWebsiteDataStore defaultDataStore];
		config.applicationNameForUserAgent = safariUserAgentSuffix();
		@try {
			[config.preferences setValue:@YES forKey:@"developerExtrasEnabled"]; // Inspect Element before macOS 13.3
		} @catch (NSException *) {
		}
		m_view = [[RyteWKWebView alloc] initWithFrame:NSMakeRect(0, 0, 800, 600) configuration:config];
		[config release];
		m_view.owner = this;
		m_view.allowsBackForwardNavigationGestures = YES;
		m_view.allowsMagnification = YES;
		if (@available(macOS 13.3, *)) {
			m_view.inspectable = YES;
		}
		m_delegate = [[RyteWKDelegate alloc] init];
		m_delegate.owner = this;
		m_view.navigationDelegate = m_delegate;
		m_view.UIDelegate = m_delegate;
		for (NSString *key in @[ @"URL", @"title", @"canGoBack", @"canGoForward", @"estimatedProgress" ]) {
			[m_view addObserver:m_delegate forKeyPath:key options:NSKeyValueObservingOptionNew context:nullptr];
		}

		auto *layout = new QVBoxLayout(this);
		layout->setContentsMargins(0, 0, 0, 0);
		m_window = QWindow::fromWinId(reinterpret_cast<WId>(m_view));
		m_container = QWidget::createWindowContainer(m_window, this);
		m_container->setFocusPolicy(Qt::StrongFocus);
		layout->addWidget(m_container);
		setFocusProxy(m_container);
		applySettings();
	}

	~WKWebViewView() override
	{
		for (NSString *key in @[ @"URL", @"title", @"canGoBack", @"canGoForward", @"estimatedProgress" ]) {
			[m_view removeObserver:m_delegate forKeyPath:key];
		}
		m_view.navigationDelegate = nil;
		m_view.UIDelegate = nil;
		m_view.owner = nullptr;
		m_delegate.owner = nullptr;
		[m_view stopLoading];
		[m_delegate release];
		[m_view release]; // the QWindow wrapping it keeps its own reference until the container goes
	}

	void load(const QUrl &url) override
	{
		if (url.isLocalFile()) {
			NSURL *file = url.toNSURL();
			[m_view loadFileURL:file allowingReadAccessToURL:[file URLByDeletingLastPathComponent]];
		} else {
			[m_view loadRequest:[NSURLRequest requestWithURL:url.toNSURL()]];
		}
	}
	void setHtml(const QString &html) override { [m_view loadHTMLString:toNS(html) baseURL:nil]; }
	void back() override { [m_view goBack]; }
	void forward() override { [m_view goForward]; }
	void reload() override { [m_view reload]; }
	void stop() override { [m_view stopLoading]; }
	bool canGoBack() const override { return m_view.canGoBack; }
	bool canGoForward() const override { return m_view.canGoForward; }
	QUrl url() const override { return fromNSURL(m_view.URL); }
	QString title() const override { return fromNS(m_view.title); }
	void setZoomFactor(qreal factor) override
	{
		if (@available(macOS 11.0, *)) {
			m_view.pageZoom = factor;
		} else {
			m_view.magnification = factor;
		}
	}
	void runJavaScript(const QString &script) override { [m_view evaluateJavaScript:toNS(script) completionHandler:nil]; }

	void setDevToolsVisible(bool visible) override
	{
		if (!visible) {
			return;
		}
		// Web Inspector (also reachable from the page's context menu › Inspect Element).
		SEL inspectorSel = NSSelectorFromString(@"_inspector");
		if ([m_view respondsToSelector:inspectorSel]) {
			id inspector = [m_view performSelector:inspectorSel];
			SEL showSel = NSSelectorFromString(@"show");
			if (inspector && [inspector respondsToSelector:showSel]) {
				[inspector performSelector:showSel];
			}
		}
	}

	// The start page gets the font inline; other sites use the system font
	// (WebKit runs in its own process and can't see fonts loaded by RYTE).
	QString fontUrl() const override
	{
		static const QString url = [] {
			QFile file(QStringLiteral(":/fonts/suite-variable.ttf"));
			return file.open(QIODevice::ReadOnly) ? QStringLiteral("data:font/ttf;base64,") + QString::fromLatin1(file.readAll().toBase64()) : QString();
		}();
		return url;
	}
	QString pageFontUrl() const override { return {}; }

	void applySettings() override
	{
		const Theme &theme = RYTE_THEME.theme();
		WKUserContentController *scripts = m_view.configuration.userContentController;
		[scripts removeAllUserScripts];
		const QString style = pageStyleScript();
		if (!style.isEmpty()) {
			WKUserScript *script = [[WKUserScript alloc] initWithSource:toNS(style) injectionTime:WKUserScriptInjectionTimeAtDocumentEnd forMainFrameOnly:NO];
			[scripts addUserScript:script];
			[script release];
			[m_view evaluateJavaScript:toNS(style) completionHandler:nil];
		} else {
			[m_view evaluateJavaScript:@"(function(){var s=document.getElementById('ryte-style');if(s)s.remove();})();" completionHandler:nil];
		}
		// JavaScript on/off is decided per navigation in the delegate.
		// prefers-color-scheme follows the RYTE theme.
		m_view.appearance = [NSAppearance appearanceNamed:theme.dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
		if (@available(macOS 12.0, *)) {
			const QColor bg = theme.color("background");
			m_view.underPageBackgroundColor = [NSColor colorWithSRGBRed:bg.redF() green:bg.greenF() blue:bg.blueF() alpha:1.0];
		}
	}

	// Called from the Objective-C side.
	bool handleKeys(const QKeySequence &keys) { return dispatchShortcut(keys); }
	void notifyUrl() { emit urlChanged(url()); }
	void notifyTitle() { emit titleChanged(title()); }
	void notifyHistory() { emit historyChanged(); }
	void notifyProgress() { emit loadProgress(int(m_view.estimatedProgress * 100)); }
	void notifyStarted() { emit loadStarted(); }
	void notifyFinished(bool ok) { emit loadFinished(ok); }
	void notifyNewWindow(const QUrl &url)
	{
		QPointer<WKWebViewView> self(this);
		QTimer::singleShot(0, this, [self, url] {
			if (self) {
				emit self->newWindowRequested(url);
			}
		});
	}

private:
	RyteWKWebView *m_view = nil;
	RyteWKDelegate *m_delegate = nil;
	QWindow *m_window = nullptr;
	QWidget *m_container = nullptr;
};

@implementation RyteWKDelegate

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
	Q_UNUSED(object);
	Q_UNUSED(change);
	Q_UNUSED(context);
	if (!self.owner) {
		return;
	}
	if ([keyPath isEqualToString:@"URL"]) {
		self.owner->notifyUrl();
	} else if ([keyPath isEqualToString:@"title"]) {
		self.owner->notifyTitle();
	} else if ([keyPath isEqualToString:@"estimatedProgress"]) {
		self.owner->notifyProgress();
	} else {
		self.owner->notifyHistory();
	}
}

- (void)webView:(WKWebView *)webView didStartProvisionalNavigation:(WKNavigation *)navigation
{
	Q_UNUSED(webView);
	Q_UNUSED(navigation);
	if (self.owner) {
		self.owner->notifyStarted();
	}
}

- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation
{
	Q_UNUSED(webView);
	Q_UNUSED(navigation);
	if (self.owner) {
		self.owner->notifyFinished(true);
	}
}

- (void)webView:(WKWebView *)webView didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
	Q_UNUSED(webView);
	Q_UNUSED(navigation);
	if (self.owner && error.code != NSURLErrorCancelled) {
		self.owner->notifyFinished(false);
	}
}

- (void)webView:(WKWebView *)webView didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
	Q_UNUSED(webView);
	Q_UNUSED(navigation);
	if (self.owner && error.code != NSURLErrorCancelled) {
		self.owner->notifyFinished(false);
	}
}

// Settings › Web Browser › JavaScript, applied to every page load.
- (void)webView:(WKWebView *)webView
	decidePolicyForNavigationAction:(WKNavigationAction *)navigationAction
						preferences:(WKWebpagePreferences *)preferences
					decisionHandler:(void (^)(WKNavigationActionPolicy, WKWebpagePreferences *))decisionHandler API_AVAILABLE(macos(10.15))
{
	Q_UNUSED(webView);
	Q_UNUSED(navigationAction);
	if (@available(macOS 11.0, *)) {
		preferences.allowsContentJavaScript = Settings::boolValue("browser.javascript");
	}
	decisionHandler(WKNavigationActionPolicyAllow, preferences);
}

// Files WebKit can't show (downloads) go to the system.
- (void)webView:(WKWebView *)webView
	decidePolicyForNavigationResponse:(WKNavigationResponse *)navigationResponse
					  decisionHandler:(void (^)(WKNavigationResponsePolicy))decisionHandler
{
	Q_UNUSED(webView);
	if (!navigationResponse.canShowMIMEType) {
		QDesktopServices::openUrl(fromNSURL(navigationResponse.response.URL));
		decisionHandler(WKNavigationResponsePolicyCancel);
		return;
	}
	decisionHandler(WKNavigationResponsePolicyAllow);
}

// target=_blank and window.open become new RYTE tabs.
- (WKWebView *)webView:(WKWebView *)webView
	createWebViewWithConfiguration:(WKWebViewConfiguration *)configuration
			   forNavigationAction:(WKNavigationAction *)navigationAction
					windowFeatures:(WKWindowFeatures *)windowFeatures
{
	Q_UNUSED(webView);
	Q_UNUSED(configuration);
	Q_UNUSED(windowFeatures);
	if (self.owner) {
		self.owner->notifyNewWindow(fromNSURL(navigationAction.request.URL));
	}
	return nil;
}

@end

@implementation RyteWKWebView

- (BOOL)performKeyEquivalent:(NSEvent *)event
{
	NSResponder *focus = self.window.firstResponder;
	const BOOL inPage = [focus isKindOfClass:[NSView class]] && [(NSView *)focus isDescendantOf:self];
	if (self.owner && inPage && self.owner->handleKeys(keysFor(event))) {
		return YES;
	}
	return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent *)event
{
	// Function keys and Option+arrows (F12, Alt+Left…) arrive here, not as key equivalents.
	if (self.owner && self.owner->handleKeys(keysFor(event))) {
		return;
	}
	[super keyDown:event];
}

@end

NativeWebView *createWKWebViewView(QWidget *parent)
{
	return new WKWebViewView(parent);
}
