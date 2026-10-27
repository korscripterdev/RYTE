// Korean and input: typing with the wrong keyboard layout, Korean names turned into identifiers,
// character counts with 원고지 pages, searching the web for an error, and a coding font for
// Hangul suggested on the first start.
#include "ui/MainWindow.h"

#include "core/Hangul.h"
#include "core/I18n.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "ui/CommandPalette.h"
#include "ui/Toast.h"

#include <QDesktopServices>
#include <QFontDatabase>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include <cmath>

void MainWindow::buildKoreanCommands(QMenu *transform)
{
	addCommand(transform, QT_TR_NOOP("Convert Text Typed in the Wrong Keyboard Layout (한/영)"), QKeySequence(), [this] {
		auto *code = currentCodeTab();
		if (code && !code->editor()->convertKeyboardLayout()) {
			notify(tr("Select the text typed with the wrong keyboard layout (or put the cursor after it)."), Toast::Info);
		}
	});
	addCommand(transform, QT_TR_NOOP("Korean Name to Identifier…"), QKeySequence(), [this] { koreanIdentifierPicker(); });
}

// "사용자 이름" → userName, user_name, UserName, USER_NAME (and the romanized sayongjaIreum).
void MainWindow::koreanIdentifierPicker()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QTextCursor range;
	const QString korean = code->editor()->selectionOrWord(&range);
	if (!Hangul::hasHangul(korean)) {
		notify(tr("Select a Korean name (e.g. 사용자 이름) to turn it into an identifier."), Toast::Info);
		return;
	}
	const QStringList words = Hangul::identifierWords(korean);
	QStringList romanized;
	static const QRegularExpression separators(QStringLiteral("[\\s_\\-]+"));
	for (QString part : korean.split(separators, Qt::SkipEmptyParts)) {
		part.chop(Hangul::particleLength(part));
		romanized << Hangul::romanize(part);
	}
	const auto camel = [](const QStringList &w, bool pascal) {
		QString out;
		for (int i = 0; i < w.size(); ++i) {
			const QString lower = w.at(i).toLower();
			out += (i == 0 && !pascal) ? lower : lower.left(1).toUpper() + lower.mid(1);
		}
		return out;
	};
	QStringList candidates = { camel(words, false), words.join(QLatin1Char('_')).toLower(), camel(words, true), words.join(QLatin1Char('_')).toUpper(),
		words.join(QLatin1Char('-')).toLower(), camel(romanized, false) };
	candidates.removeDuplicates();
	QPointer<CodeEditor> editor(code->editor());
	const int start = range.selectionStart();
	const int end = range.selectionEnd();
	QList<PaletteItem> items;
	const QStringList kinds = { tr("camelCase"), tr("snake_case"), tr("PascalCase"), tr("CONSTANT_CASE"), tr("kebab-case"), tr("romanized") };
	for (int i = 0; i < candidates.size(); ++i) {
		const QString name = candidates.at(i);
		items << PaletteItem { name, kinds.value(i), QStringLiteral("file-code"), [editor, name, start, end] {
			if (!editor) {
				return;
			}
			QTextCursor c(editor->document());
			c.setPosition(start);
			c.setPosition(end, QTextCursor::KeepAnchor);
			c.insertText(name);
			editor->setTextCursor(c);
		} };
	}
	m_palette->open(items, tr("Identifier for “%1”").arg(korean));
}

// Status bar count for documents: words, and for Korean text characters (with and without
// spaces) and 200-character manuscript pages (원고지 매수).
QString MainWindow::documentCountText(CodeEditorTab *code, QString *tooltip) const
{
	const QString text = code->editor()->toPlainText();
	static const QRegularExpression space(QStringLiteral("\\s+"));
	const int words = int(text.split(space, Qt::SkipEmptyParts).size());
	int chars = 0;
	int nonSpace = 0;
	bool korean = false;
	for (const QChar c : text) {
		if (c == QLatin1Char('\n')) {
			continue;
		}
		++chars;
		if (!c.isSpace()) {
			++nonSpace;
		}
		korean = korean || Hangul::isSyllable(c);
	}
	const int pages = int(std::ceil(chars / 200.0));
	if (tooltip) {
		*tooltip = tr("%n word(s)", nullptr, words) + QLatin1Char('\n') + tr("%1 characters with spaces, %2 without").arg(chars).arg(nonSpace);
		if (korean) {
			*tooltip += QLatin1Char('\n') + tr("%n manuscript page(s) of 200 characters (원고지)", nullptr, pages);
		}
	}
	if (korean && Settings::boolValue("workbench.statusBar.koreanCharacterCount")) {
		return tr("  ·  %n word(s)", nullptr, words) + tr(", %1 chars").arg(chars);
	}
	return tr("  ·  %n word(s)", nullptr, words);
}

void MainWindow::searchErrorOnWeb(const QString &message)
{
	QString query = message.section(QLatin1Char('\n'), 0, 0).simplified();
	// Paths and line numbers only make the search worse.
	query.remove(QRegularExpression(QStringLiteral("(?:[A-Za-z]:)?[\\\\/][^\\s:'\"]+")));
	query.remove(QRegularExpression(QStringLiteral("\\b\\d+:\\d+\\b")));
	if (auto *code = currentCodeTab()) {
		query = code->editor()->language().name + QLatin1Char(' ') + query.simplified();
	}
	QString url = Settings::stringValue("problems.searchUrl");
	if (!url.contains(QLatin1String("%s"))) {
		url = QStringLiteral("https://www.google.com/search?q=%s");
	}
	QDesktopServices::openUrl(QUrl(url.replace(QLatin1String("%s"), QString::fromLatin1(QUrl::toPercentEncoding(query.left(300))))));
}

// First start in Korean: coding fonts with Hangul that are on this computer.
void MainWindow::recommendHangulFont()
{
	QSettings s;
	if (s.value(QStringLiteral("fonts/hangulRecommended")).toBool() || !Settings::boolValue("editor.recommendHangulFont")) {
		return;
	}
	const bool korean = I18n::effectiveLanguage().startsWith(QLatin1String("ko")) || QLocale::system().language() == QLocale::Korean;
	if (!korean) {
		return;
	}
	s.setValue(QStringLiteral("fonts/hangulRecommended"), true);
	const QStringList known = { QStringLiteral("D2Coding"), QStringLiteral("D2Coding ligature"), QStringLiteral("NanumGothicCoding"), QStringLiteral("Nanum Gothic Coding"),
		QStringLiteral("Sarasa Mono K"), QStringLiteral("Sarasa Fixed K"), QStringLiteral("Sarasa Term K"), QStringLiteral("Noto Sans Mono CJK KR"),
		QStringLiteral("Source Han Mono"), QStringLiteral("JetBrains Mono NL"), QStringLiteral("Monoplex KR"), QStringLiteral("Hack Nerd Font") };
	const QStringList families = QFontDatabase::families(QFontDatabase::Korean);
	QStringList found;
	const QString current = Settings::stringValue("editor.hangulFontFamily");
	for (const QString &k : known) {
		for (const QString &f : families) {
			if (f.compare(k, Qt::CaseInsensitive) == 0 && !found.contains(f) && f.compare(current, Qt::CaseInsensitive) != 0) {
				found << f;
			}
		}
	}
	if (found.isEmpty()) {
		return;
	}
	QList<Toast::Action> actions;
	for (int i = 0; i < found.size() && i < 2; ++i) {
		const QString family = found.at(i);
		actions << Toast::Action { tr("Use %1").arg(family), [family] { Settings::setValue(QStringLiteral("editor.hangulFontFamily"), family); } };
	}
	actions << Toast::Action { tr("Font Settings"), [this] { openSettingsAt(QStringLiteral("editor.hangulFontFamily")); } };
	notify(tr("Korean text uses %1 (built in). These coding fonts with Hangul are also on this computer: %2").arg(current.isEmpty() ? QStringLiteral("D2Coding") : current, found.join(QStringLiteral(", "))),
		Toast::Info, actions);
}
