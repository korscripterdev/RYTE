#include "editor/SyntaxHighlighter.h"

#include "theme/ThemeManager.h"

#include <QRegularExpression>

namespace {

bool isIdentStart(QChar c)
{
	return c.isLetter() || c == QLatin1Char('_');
}

bool isIdentPart(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_');
}

bool isOperatorChar(QChar c)
{
	static const QString ops = QStringLiteral("+-*/%=<>!&|^~?:;,.[](){}");
	return ops.contains(c);
}

int skipNumber(const QString &text, int i)
{
	const int n = text.size();
	if (text[i] == QLatin1Char('0') && i + 1 < n && QStringLiteral("xXbBoO").contains(text[i + 1])) {
		i += 2;
		while (i < n && (text[i].isLetterOrNumber() || text[i] == QLatin1Char('_') || text[i] == QLatin1Char('\''))) {
			++i;
		}
		return i;
	}
	while (i < n) {
		const QChar c = text[i];
		if (c.isDigit() || c == QLatin1Char('.') || c == QLatin1Char('_') || c == QLatin1Char('\'')) {
			++i;
		} else if ((c == QLatin1Char('e') || c == QLatin1Char('E')) && i + 1 < n
			&& (text[i + 1].isDigit() || text[i + 1] == QLatin1Char('-') || text[i + 1] == QLatin1Char('+'))) {
			i += 2;
		} else if (QStringLiteral("fFdDlLuUmMn").contains(c)) {
			++i;
		} else {
			break;
		}
	}
	return i;
}

} // namespace

SyntaxHighlighter::SyntaxHighlighter(QTextDocument *document, const LanguageDef &language)
	: QSyntaxHighlighter(document)
	, m_lang(&language)
{
	reloadTheme();
}

void SyntaxHighlighter::setLanguage(const LanguageDef &language)
{
	m_lang = &language;
	rehighlight();
}

void SyntaxHighlighter::reloadTheme()
{
	const Theme &t = RYTE_THEME.theme();
	auto fmt = [&](const char *key, bool bold = false, bool italic = false) {
		QTextCharFormat f;
		f.setForeground(t.color(QString::fromLatin1(key)));
		if (bold) {
			f.setFontWeight(QFont::DemiBold);
		}
		f.setFontItalic(italic);
		return f;
	};
	m_keyword = fmt("syntaxKeyword");
	m_type = fmt("syntaxType");
	m_function = fmt("syntaxFunction");
	m_string = fmt("syntaxString");
	m_number = fmt("syntaxNumber");
	m_comment = fmt("syntaxComment", false, true);
	m_preprocessor = fmt("syntaxPreprocessor");
	m_operator = fmt("syntaxOperator");
	m_constant = fmt("syntaxConstant");
	m_annotation = fmt("syntaxAnnotation");
	m_tag = fmt("syntaxTag");
	m_added = t.color("gitAdded");
	m_removed = t.color("gitDeleted");
	rehighlight();
}

bool SyntaxHighlighter::isKeyword(const QString &word) const
{
	if (m_lang->caseInsensitive) {
		const QString lower = word.toLower();
		for (const QString &k : m_lang->keywords) {
			if (k.compare(lower, Qt::CaseInsensitive) == 0) {
				return true;
			}
		}
		return false;
	}
	return m_lang->keywords.contains(word);
}

int SyntaxHighlighter::scanString(const QString &text, int start, QChar quote) const
{
	int i = start + 1;
	const int n = text.size();
	while (i < n) {
		if (text[i] == QLatin1Char('\\')) {
			i += 2;
			continue;
		}
		if (text[i] == quote) {
			return i + 1;
		}
		++i;
	}
	return n;
}

void SyntaxHighlighter::highlightDiff(const QString &text)
{
	QTextCharFormat f;
	if (text.startsWith(QLatin1String("+++")) || text.startsWith(QLatin1String("---"))) {
		setFormat(0, text.size(), m_keyword);
	} else if (text.startsWith(QLatin1Char('+'))) {
		f.setForeground(m_added);
		QColor bg = m_added;
		bg.setAlpha(28);
		f.setBackground(bg);
		setFormat(0, text.size(), f);
	} else if (text.startsWith(QLatin1Char('-'))) {
		f.setForeground(m_removed);
		QColor bg = m_removed;
		bg.setAlpha(28);
		f.setBackground(bg);
		setFormat(0, text.size(), f);
	} else if (text.startsWith(QLatin1String("@@"))) {
		setFormat(0, text.size(), m_type);
	} else if (text.startsWith(QLatin1String("diff ")) || text.startsWith(QLatin1String("index "))) {
		setFormat(0, text.size(), m_comment);
	}
}

void SyntaxHighlighter::highlightBlock(const QString &text)
{
	const LanguageDef &L = *m_lang;
	if (L.id == QLatin1String("diff")) {
		highlightDiff(text);
		return;
	}
	if (L.id == QLatin1String("plaintext")) {
		return;
	}

	const int n = text.size();
	int i = 0;
	int state = previousBlockState();
	if (state < 0) {
		state = Normal;
	}
	setCurrentBlockState(Normal);

	auto continueDelimited = [&](const QString &endToken, const QTextCharFormat &format, int stateId) -> bool {
		const int end = text.indexOf(endToken, i);
		if (end < 0) {
			setFormat(i, n - i, format);
			setCurrentBlockState(stateId);
			i = n;
			return false;
		}
		setFormat(i, end + endToken.size() - i, format);
		i = end + endToken.size();
		return true;
	};

	if (state == BlockComment && !continueDelimited(L.blockCommentEnd, m_comment, BlockComment)) {
		return;
	}
	if (state == TripleDouble && !continueDelimited(QStringLiteral("\"\"\""), m_string, TripleDouble)) {
		return;
	}
	if (state == TripleSingle && !continueDelimited(QStringLiteral("'''"), m_string, TripleSingle)) {
		return;
	}
	if (state == Backtick && !continueDelimited(QStringLiteral("`"), m_string, Backtick)) {
		return;
	}

	// Markdown: headings, emphasis and code spans only.
	if (L.id == QLatin1String("markdown")) {
		const QString trimmed = text.trimmed();
		if (trimmed.startsWith(QLatin1Char('#'))) {
			QTextCharFormat h = m_keyword;
			h.setFontWeight(QFont::Bold);
			setFormat(0, n, h);
		} else if (trimmed.startsWith(QLatin1String("```"))) {
			setFormat(0, n, m_string);
		} else if (trimmed.startsWith(QLatin1String("- ")) || trimmed.startsWith(QLatin1String("* ")) || trimmed.startsWith(QLatin1String("> "))) {
			setFormat(text.indexOf(trimmed), 1, m_operator);
		}
		for (int k = 0; k < n; ++k) {
			if (text[k] == QLatin1Char('`')) {
				const int end = text.indexOf(QLatin1Char('`'), k + 1);
				if (end > k) {
					setFormat(k, end - k + 1, m_string);
					k = end;
				}
			} else if (text[k] == QLatin1Char('[')) {
				const int close = text.indexOf(QLatin1String("]("), k);
				if (close > k) {
					setFormat(k, close - k + 1, m_function);
				}
			}
		}
		return;
	}

	// Leading whitespace, then line-level constructs.
	int firstNonSpace = 0;
	while (firstNonSpace < n && text[firstNonSpace].isSpace()) {
		++firstNonSpace;
	}

	if (L.preprocessor && i == 0 && firstNonSpace < n && text[firstNonSpace] == QLatin1Char('#')) {
		int end = firstNonSpace + 1;
		while (end < n && text[end].isSpace()) {
			++end;
		}
		while (end < n && isIdentPart(text[end])) {
			++end;
		}
		setFormat(firstNonSpace, end - firstNonSpace, m_preprocessor);
		// #include <header>
		const int lt = text.indexOf(QLatin1Char('<'), end);
		const int gt = text.indexOf(QLatin1Char('>'), lt + 1);
		if (text.mid(firstNonSpace).contains(QLatin1String("include")) && lt >= 0 && gt > lt) {
			setFormat(lt, gt - lt + 1, m_string);
		}
		i = end;
	}

	if (L.keyValue && (L.id == QLatin1String("ini") || L.id == QLatin1String("yaml"))) {
		if (firstNonSpace < n && text[firstNonSpace] == QLatin1Char('[')) {
			const int close = text.indexOf(QLatin1Char(']'), firstNonSpace);
			setFormat(firstNonSpace, (close < 0 ? n : close + 1) - firstNonSpace, m_keyword);
			return;
		}
		const int sep = L.id == QLatin1String("yaml") ? text.indexOf(QLatin1Char(':')) : text.indexOf(QRegularExpression(QStringLiteral("[=:]")));
		bool commented = false;
		for (const QString &lc : L.lineComments) {
			if (text.mid(firstNonSpace).startsWith(lc)) {
				commented = true;
			}
		}
		if (sep > firstNonSpace && !commented) {
			int keyStart = firstNonSpace;
			if (L.id == QLatin1String("yaml") && text.mid(firstNonSpace).startsWith(QLatin1String("- "))) {
				keyStart += 2;
			}
			if (!text.mid(keyStart, sep - keyStart).contains(QLatin1Char('"')) && !text.mid(keyStart, sep - keyStart).contains(QLatin1Char(' ')) ) {
				setFormat(keyStart, sep - keyStart, m_tag);
				i = sep;
			}
		}
	}

	while (i < n) {
		const QChar ch = text[i];

		// Line comments.
		bool isLineComment = false;
		for (const QString &lc : L.lineComments) {
			if (text.mid(i, lc.size()).compare(lc, L.caseInsensitive ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0) {
				// '#' is not a comment start in the middle of words for shell-like languages.
				if (lc == QLatin1String("#") && i > 0 && !text[i - 1].isSpace() && L.id != QLatin1String("python") && L.id != QLatin1String("cmake")) {
					continue;
				}
				isLineComment = true;
				break;
			}
		}
		if (isLineComment) {
			setFormat(i, n - i, m_comment);
			return;
		}

		// Block comments.
		if (!L.blockCommentStart.isEmpty() && text.mid(i, L.blockCommentStart.size()) == L.blockCommentStart) {
			const int end = text.indexOf(L.blockCommentEnd, i + L.blockCommentStart.size());
			if (end < 0) {
				setFormat(i, n - i, m_comment);
				setCurrentBlockState(BlockComment);
				return;
			}
			setFormat(i, end + L.blockCommentEnd.size() - i, m_comment);
			i = end + L.blockCommentEnd.size();
			continue;
		}

		// Markup tags.
		if (L.markup && ch == QLatin1Char('<')) {
			int j = i + 1;
			if (j < n && (text[j] == QLatin1Char('/') || text[j] == QLatin1Char('?') || text[j] == QLatin1Char('!'))) {
				++j;
			}
			const int nameStart = j;
			while (j < n && (isIdentPart(text[j]) || text[j] == QLatin1Char(':') || text[j] == QLatin1Char('-') || text[j] == QLatin1Char('.'))) {
				++j;
			}
			setFormat(i, nameStart - i, m_operator);
			setFormat(nameStart, j - nameStart, m_tag);
			i = j;
			continue;
		}
		if (L.markup && (ch == QLatin1Char('>') || (ch == QLatin1Char('/') && i + 1 < n && text[i + 1] == QLatin1Char('>')))) {
			setFormat(i, ch == QLatin1Char('>') ? 1 : 2, m_operator);
			i += ch == QLatin1Char('>') ? 1 : 2;
			continue;
		}
		if (L.markup && isIdentStart(ch)) {
			int j = i;
			while (j < n && (isIdentPart(text[j]) || text[j] == QLatin1Char(':') || text[j] == QLatin1Char('-'))) {
				++j;
			}
			if (j < n && text[j] == QLatin1Char('=')) {
				setFormat(i, j - i, m_function);
			}
			i = j;
			continue;
		}
		if (L.markup && ch == QLatin1Char('&')) {
			const int semi = text.indexOf(QLatin1Char(';'), i);
			if (semi > i && semi - i < 10) {
				setFormat(i, semi - i + 1, m_constant);
				i = semi + 1;
				continue;
			}
		}

		// Triple-quoted strings.
		if (L.tripleQuotes && (text.mid(i, 3) == QLatin1String("\"\"\"") || text.mid(i, 3) == QLatin1String("'''"))) {
			const QString token = text.mid(i, 3);
			const int end = text.indexOf(token, i + 3);
			if (end < 0) {
				setFormat(i, n - i, m_string);
				setCurrentBlockState(token.startsWith(QLatin1Char('"')) ? TripleDouble : TripleSingle);
				return;
			}
			setFormat(i, end + 3 - i, m_string);
			i = end + 3;
			continue;
		}

		// Strings.
		if (ch == QLatin1Char('"') || (ch == QLatin1Char('\'') && L.singleQuoteStrings)) {
			// Rust/C++ style lifetimes and digit separators are not strings.
			const int end = scanString(text, i, ch);
			const bool isKey = L.keyValue && L.id == QLatin1String("json") && text.mid(end).trimmed().startsWith(QLatin1Char(':'));
			setFormat(i, end - i, isKey ? m_tag : m_string);
			i = end;
			continue;
		}
		if (ch == QLatin1Char('`') && L.backtickStrings) {
			const int end = text.indexOf(QLatin1Char('`'), i + 1);
			if (end < 0) {
				setFormat(i, n - i, m_string);
				setCurrentBlockState(Backtick);
				return;
			}
			setFormat(i, end + 1 - i, m_string);
			i = end + 1;
			continue;
		}

		// Numbers.
		if (ch.isDigit() || (ch == QLatin1Char('.') && i + 1 < n && text[i + 1].isDigit() && (i == 0 || !isIdentPart(text[i - 1])))) {
			if (i > 0 && isIdentPart(text[i - 1])) {
				++i;
				continue;
			}
			const int end = skipNumber(text, i);
			setFormat(i, end - i, m_number);
			i = end;
			continue;
		}

		// Annotations / decorators.
		if (L.annotations && ch == QLatin1Char('@') && i + 1 < n && isIdentStart(text[i + 1])) {
			int j = i + 1;
			while (j < n && (isIdentPart(text[j]) || text[j] == QLatin1Char('.'))) {
				++j;
			}
			setFormat(i, j - i, m_annotation);
			i = j;
			continue;
		}

		// Shell-style variables.
		if (ch == QLatin1Char('$') && i + 1 < n
			&& (L.id == QLatin1String("shellscript") || L.id == QLatin1String("powershell") || L.id == QLatin1String("cmake") || L.id == QLatin1String("yaml"))) {
			int j = i + 1;
			if (text[j] == QLatin1Char('{')) {
				const int close = text.indexOf(QLatin1Char('}'), j);
				j = close < 0 ? n : close + 1;
			} else {
				while (j < n && isIdentPart(text[j])) {
					++j;
				}
			}
			setFormat(i, j - i, m_constant);
			i = j;
			continue;
		}

		// Identifiers.
		if (isIdentStart(ch)) {
			int j = i;
			while (j < n && isIdentPart(text[j])) {
				++j;
			}
			const QString word = text.mid(i, j - i);
			int k = j;
			while (k < n && text[k] == QLatin1Char(' ')) {
				++k;
			}
			const bool call = k < n && text[k] == QLatin1Char('(');

			if (isKeyword(word)) {
				setFormat(i, j - i, m_keyword);
			} else if (L.constants.contains(word) || (word.size() > 1 && word == word.toUpper() && word.at(0).isLetter() && !L.caseInsensitive)) {
				setFormat(i, j - i, m_constant);
			} else if (L.types.contains(word) || (L.capitalizedAreTypes && word.at(0).isUpper() && !call)) {
				setFormat(i, j - i, m_type);
			} else if (call) {
				setFormat(i, j - i, m_function);
			} else if (L.keyValue && L.id == QLatin1String("json")) {
				// bare words in JSON5
			}
			i = j;
			continue;
		}

		if (isOperatorChar(ch)) {
			if (!QStringLiteral("()[]{},;.").contains(ch)) {
				setFormat(i, 1, m_operator);
			}
			++i;
			continue;
		}
		++i;
	}
}
