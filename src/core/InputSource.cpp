#include "core/InputSource.h"

#include "core/I18n.h"
#include "core/Settings.h"

#include <QEvent>
#include <QPointer>
#include <QWidget>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <imm.h>
#endif

namespace InputSource {

#ifdef Q_OS_MACOS
// InputSourceMac.mm
void macSelectEnglish();
void macRestore();
QString macCurrentLabel();
void macToggle();
#endif

namespace {

#ifdef Q_OS_WIN
HWND g_window = nullptr;
DWORD g_conversion = 0;
DWORD g_sentence = 0;
bool g_saved = false;
#endif

class FocusWatcher : public QObject
{
public:
	FocusWatcher(QWidget *widget, std::function<bool()> enabled)
		: QObject(widget)
		, m_enabled(std::move(enabled))
	{
		widget->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		auto *widget = static_cast<QWidget *>(watched);
		switch (event->type()) {
		case QEvent::FocusIn:
			if (m_enabled()) {
				selectEnglish(widget);
			}
			break;
		case QEvent::FocusOut:
		case QEvent::Hide:
			restore(widget); // also undoes a switch made while focused (see KeybindingsPage)
			break;
		default:
			break;
		}
		return false;
	}

private:
	std::function<bool()> m_enabled;
};

} // namespace

void selectEnglish(QWidget *widget)
{
#ifdef Q_OS_MACOS
	Q_UNUSED(widget);
	macSelectEnglish();
#elif defined(Q_OS_WIN)
	if (g_saved || !widget) {
		return;
	}
	const HWND hwnd = reinterpret_cast<HWND>(widget->window()->winId());
	const HIMC himc = ImmGetContext(hwnd);
	if (!himc) {
		return;
	}
	DWORD conversion = 0;
	DWORD sentence = 0;
	if (ImmGetConversionStatus(himc, &conversion, &sentence) && (conversion & IME_CMODE_NATIVE)) {
		g_window = hwnd;
		g_conversion = conversion;
		g_sentence = sentence;
		g_saved = true;
		ImmSetConversionStatus(himc, conversion & ~DWORD(IME_CMODE_NATIVE | IME_CMODE_KATAKANA | IME_CMODE_FULLSHAPE), sentence);
	}
	ImmReleaseContext(hwnd, himc);
#else
	Q_UNUSED(widget);
#endif
}

void restore(QWidget *widget)
{
	Q_UNUSED(widget);
#ifdef Q_OS_MACOS
	macRestore();
#elif defined(Q_OS_WIN)
	if (!g_saved) {
		return;
	}
	g_saved = false;
	if (const HIMC himc = ImmGetContext(g_window)) {
		ImmSetConversionStatus(himc, g_conversion, g_sentence);
		ImmReleaseContext(g_window, himc);
	}
#endif
}

void englishWhileFocused(QWidget *widget, std::function<bool()> enabled)
{
	new FocusWatcher(widget, std::move(enabled));
}

bool wantedFor(const char *place)
{
	const QString mode = Settings::stringValue("workbench.input.englishInput");
	if (mode == QLatin1String("off")) {
		return false;
	}
	if (qstrcmp(place, "shortcuts") == 0 || mode == QLatin1String("always")) {
		return true;
	}
	// "auto": command names are Korean in a Korean UI (and found with ㅍㅇㅇㄱ), so keep Hangul there.
	return !I18n::effectiveLanguage().startsWith(QLatin1String("ko"));
}

QString currentLabel(QWidget *widget)
{
#ifdef Q_OS_MACOS
	Q_UNUSED(widget);
	return macCurrentLabel();
#elif defined(Q_OS_WIN)
	if (!widget) {
		return QString();
	}
	const HWND hwnd = reinterpret_cast<HWND>(widget->window()->winId());
	const LANGID language = LOWORD(reinterpret_cast<quintptr>(GetKeyboardLayout(0)));
	const HIMC himc = ImmGetContext(hwnd);
	DWORD conversion = 0;
	DWORD sentence = 0;
	const bool native = himc && ImmGetConversionStatus(himc, &conversion, &sentence) && (conversion & IME_CMODE_NATIVE);
	if (himc) {
		ImmReleaseContext(hwnd, himc);
	}
	if (!native) {
		return QStringLiteral("A");
	}
	switch (PRIMARYLANGID(language)) {
	case LANG_KOREAN: return QStringLiteral("한");
	case LANG_JAPANESE: return QStringLiteral("あ");
	case LANG_CHINESE: return QStringLiteral("中");
	default: return QStringLiteral("A");
	}
#else
	Q_UNUSED(widget);
	return QString();
#endif
}

void toggle(QWidget *widget)
{
#ifdef Q_OS_MACOS
	Q_UNUSED(widget);
	macToggle();
#elif defined(Q_OS_WIN)
	if (!widget) {
		return;
	}
	const HWND hwnd = reinterpret_cast<HWND>(widget->window()->winId());
	if (const HIMC himc = ImmGetContext(hwnd)) {
		DWORD conversion = 0;
		DWORD sentence = 0;
		if (ImmGetConversionStatus(himc, &conversion, &sentence)) {
			ImmSetConversionStatus(himc, conversion ^ IME_CMODE_NATIVE, sentence);
		}
		ImmReleaseContext(hwnd, himc);
	}
#else
	Q_UNUSED(widget);
#endif
}

} // namespace InputSource
