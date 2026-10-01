#include "web/NativeWebView.h"

#include "core/Settings.h"
#include "web/WebEngine.h"

#include <QAction>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QShortcut>
#include <QTimer>

#if defined(Q_OS_WIN)
NativeWebView *createWebView2View(QWidget *parent); // WebView2View.cpp, nullptr without the WebView2 runtime
#elif defined(Q_OS_MACOS)
NativeWebView *createWKWebViewView(QWidget *parent); // WKWebViewView.mm
#endif
NativeWebView *createQtWebView(QWidget *parent);   // QtWebView.cpp

NativeWebView *NativeWebView::create(QWidget *parent)
{
	NativeWebView *view = nullptr;
#if defined(Q_OS_WIN)
	view = createWebView2View(parent);
#elif defined(Q_OS_MACOS)
	view = createWKWebViewView(parent);
#endif
	return view ? view : createQtWebView(parent);
}

NativeWebView::NativeWebView(QWidget *parent)
	: QWidget(parent)
{
}

namespace {

QString jsString(const QString &text)
{
	const QByteArray json = QJsonDocument(QJsonArray { text }).toJson(QJsonDocument::Compact);
	return QString::fromUtf8(json.mid(1, json.size() - 2)); // ["…"] -> "…"
}

} // namespace

void NativeWebView::findText(const QString &text, bool backwards)
{
	if (text.isEmpty()) {
		runJavaScript(QStringLiteral("window.getSelection&&window.getSelection().removeAllRanges();"));
		return;
	}
	// window.find(text, caseSensitive, backwards, wrapAround) works in Chromium and WebKit alike.
	runJavaScript(QStringLiteral("window.find(%1,false,%2,true);").arg(jsString(text), backwards ? QStringLiteral("true") : QStringLiteral("false")));
}

QString NativeWebView::pageStyleScript() const
{
	if (!Settings::boolValue("browser.themeStyle")) {
		return {};
	}
	return QStringLiteral(
			   "(function(){function apply(){var s=document.getElementById('ryte-style');if(!s){s=document.createElement('style');s.id='ryte-style';"
			   "(document.head||document.documentElement).appendChild(s);}s.textContent=%1;}"
			   "if(document.readyState==='loading'){document.addEventListener('DOMContentLoaded',apply);}else{apply();}})();")
		.arg(jsString(RyteWeb::pageStyleCss(pageFontUrl())));
}

bool NativeWebView::dispatchShortcut(const QKeySequence &keys)
{
	if (keys.isEmpty()) {
		return false;
	}
	const QKeyCombination combo = keys[0];
	const Qt::KeyboardModifiers mods = combo.keyboardModifiers();
	const bool functionKey = combo.key() >= Qt::Key_F1 && combo.key() <= Qt::Key_F35;
	// Typing, and the page's own editing keys, stay in the page.
	if (!functionKey && !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
		return false;
	}
	static const QList<QKeySequence::StandardKey> pageKeys = { QKeySequence::Copy, QKeySequence::Cut, QKeySequence::Paste,
		QKeySequence::SelectAll, QKeySequence::Undo, QKeySequence::Redo, QKeySequence::Print, QKeySequence::Bold,
		QKeySequence::Italic, QKeySequence::Underline };
	for (QKeySequence::StandardKey standard : pageKeys) {
		if (QKeySequence::keyBindings(standard).contains(keys)) {
			return false;
		}
	}

	QWidget *top = window();
	// Run it after this key event returns: the shortcut may close this tab.
	for (QShortcut *shortcut : top->findChildren<QShortcut *>()) {
		if (!shortcut->isEnabled() || !shortcut->keys().contains(keys)) {
			continue;
		}
		auto *owner = qobject_cast<QWidget *>(shortcut->parent());
		if (!owner) {
			continue;
		}
		const Qt::ShortcutContext context = shortcut->context();
		if (context == Qt::WidgetShortcut && owner != this) {
			continue;
		}
		if (context == Qt::WidgetWithChildrenShortcut && owner != this && !owner->isAncestorOf(this)) {
			continue;
		}
		if ((context == Qt::WindowShortcut || context == Qt::ApplicationShortcut) && !owner->isVisible()) {
			continue;
		}
		QPointer<QShortcut> target(shortcut);
		QTimer::singleShot(0, shortcut, [target] {
			if (target) {
				Q_EMIT target->activated();
			}
		});
		return true;
	}
	for (QAction *action : top->findChildren<QAction *>()) {
		if (!action->isEnabled() || action->shortcutContext() == Qt::WidgetShortcut || !action->shortcuts().contains(keys)) {
			continue;
		}
		QPointer<QAction> target(action);
		QTimer::singleShot(0, action, [target] {
			if (target) {
				target->trigger();
			}
		});
		return true;
	}
	return false;
}
