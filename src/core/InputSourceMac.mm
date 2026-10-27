// macOS side of InputSource: Text Input Sources (Carbon).
#include <Carbon/Carbon.h>

#include <QString>

namespace InputSource {

namespace {

TISInputSourceRef g_saved = nullptr;

} // namespace

void macSelectEnglish()
{
	if (g_saved) {
		return;
	}
	TISInputSourceRef current = TISCopyCurrentKeyboardInputSource();
	if (!current) {
		return;
	}
	// Already a Latin layout (ABC, U.S., Dvorak …): nothing to switch or restore.
	CFBooleanRef ascii = static_cast<CFBooleanRef>(TISGetInputSourceProperty(current, kTISPropertyInputSourceIsASCIICapable));
	if (ascii && CFBooleanGetValue(ascii)) {
		CFRelease(current);
		return;
	}
	TISInputSourceRef english = TISCopyCurrentASCIICapableKeyboardInputSource();
	if (!english) {
		CFRelease(current);
		return;
	}
	g_saved = current;
	TISSelectInputSource(english);
	CFRelease(english);
}

void macRestore()
{
	if (!g_saved) {
		return;
	}
	TISSelectInputSource(g_saved);
	CFRelease(g_saved);
	g_saved = nullptr;
}

// "A" for an ASCII-capable layout, otherwise a sign for the source's first language.
QString macCurrentLabel()
{
	TISInputSourceRef current = TISCopyCurrentKeyboardInputSource();
	if (!current) {
		return QString();
	}
	QString label = QStringLiteral("A");
	CFBooleanRef ascii = static_cast<CFBooleanRef>(TISGetInputSourceProperty(current, kTISPropertyInputSourceIsASCIICapable));
	if (!ascii || !CFBooleanGetValue(ascii)) {
		label = QStringLiteral("?");
		CFArrayRef languages = static_cast<CFArrayRef>(TISGetInputSourceProperty(current, kTISPropertyInputSourceLanguages));
		if (languages && CFArrayGetCount(languages) > 0) {
			const QString language = QString::fromCFString(static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages, 0)));
			label = language.startsWith(QLatin1String("ko")) ? QStringLiteral("한")
				: language.startsWith(QLatin1String("ja"))   ? QStringLiteral("あ")
				: language.startsWith(QLatin1String("zh"))   ? QStringLiteral("中")
															 : language.left(2).toUpper();
		}
	}
	CFRelease(current);
	return label;
}

namespace {
TISInputSourceRef g_toggleBack = nullptr;
}

void macToggle()
{
	TISInputSourceRef current = TISCopyCurrentKeyboardInputSource();
	if (!current) {
		return;
	}
	CFBooleanRef ascii = static_cast<CFBooleanRef>(TISGetInputSourceProperty(current, kTISPropertyInputSourceIsASCIICapable));
	if (ascii && CFBooleanGetValue(ascii)) {
		if (g_toggleBack) {
			TISSelectInputSource(g_toggleBack);
		}
		CFRelease(current);
		return;
	}
	if (g_toggleBack) {
		CFRelease(g_toggleBack);
	}
	g_toggleBack = current; // keeps the reference
	if (TISInputSourceRef english = TISCopyCurrentASCIICapableKeyboardInputSource()) {
		TISSelectInputSource(english);
		CFRelease(english);
	}
}

} // namespace InputSource
