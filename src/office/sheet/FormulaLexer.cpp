// The formula engine › tokens: numbers, text, references (A1, $B$2, Sheet!C3, 'My sheet'!D4),
// names, operators.
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

QDate toDate(double serial)
{
	int y, m, d;
	serialDate(serial, &y, &m, &d);
	return QDate(y, m, d == 29 && m == 2 && y == 1900 ? 28 : d);
}

double fromDate(const QDate &d)
{
	return dateSerial(d.year(), d.month(), d.day());
}

bool isNameChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.') || c == QLatin1Char('$');
}

QList<Token> tokenize(const QString &f, QString *error)
{
	QList<Token> out;
	int i = 0;
	const int n = int(f.size());
	while (i < n) {
		const QChar c = f[i];
		if (c.isSpace()) {
			++i;
			continue;
		}
		Token t;
		t.start = i;
		if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < n && f[i + 1].isDigit())) {
			int j = i;
			while (j < n && (f[j].isDigit() || f[j] == QLatin1Char('.'))) {
				++j;
			}
			if (j < n && (f[j] == QLatin1Char('e') || f[j] == QLatin1Char('E')) && j + 1 < n
				&& (f[j + 1].isDigit() || ((f[j + 1] == QLatin1Char('+') || f[j + 1] == QLatin1Char('-')) && j + 2 < n && f[j + 2].isDigit()))) {
				j += 2;
				while (j < n && f[j].isDigit()) {
					++j;
				}
			}
			// "1:3" whole rows: a number directly followed by ":" and a number is a reference.
			t.kind = Token::Number;
			t.text = f.mid(i, j - i);
			t.number = t.text.toDouble();
			i = j;
		} else if (c == QLatin1Char('"')) {
			QString s;
			int j = i + 1;
			while (j < n) {
				if (f[j] == QLatin1Char('"')) {
					if (j + 1 < n && f[j + 1] == QLatin1Char('"')) {
						s += QLatin1Char('"');
						j += 2;
						continue;
					}
					break;
				}
				s += f[j++];
			}
			if (j >= n) {
				*error = QStringLiteral("A text in quotes is not closed");
				return {};
			}
			t.kind = Token::String;
			t.text = s;
			i = j + 1;
		} else if (c == QLatin1Char('#')) {
			static const QStringList codes { QStringLiteral("#DIV/0!"), QStringLiteral("#N/A"), QStringLiteral("#NAME?"), QStringLiteral("#NULL!"),
				QStringLiteral("#NUM!"), QStringLiteral("#REF!"), QStringLiteral("#VALUE!") };
			bool found = false;
			for (const QString &code : codes) {
				if (f.mid(i, code.size()).compare(code, Qt::CaseInsensitive) == 0) {
					t.kind = Token::Error;
					t.text = code;
					i += int(code.size());
					found = true;
					break;
				}
			}
			if (!found) {
				*error = QStringLiteral("Unknown error value");
				return {};
			}
		} else if (c == QLatin1Char('\'') || isNameChar(c)) {
			QString sheet;
			bool hasSheet = false;
			int j = i;
			if (c == QLatin1Char('\'')) {
				++j;
				while (j < n) {
					if (f[j] == QLatin1Char('\'')) {
						if (j + 1 < n && f[j + 1] == QLatin1Char('\'')) {
							sheet += QLatin1Char('\'');
							j += 2;
							continue;
						}
						break;
					}
					sheet += f[j++];
				}
				if (j + 1 >= n || f[j + 1] != QLatin1Char('!')) {
					*error = QStringLiteral("A quoted sheet name must be followed by !");
					return {};
				}
				j += 2;
				hasSheet = true;
			} else {
				int k = j;
				while (k < n && (isNameChar(f[k]) || f[k] == QLatin1Char(' ')) && !(f[k] == QLatin1Char(' ') && (k + 1 >= n || !isNameChar(f[k + 1])))) {
					if (f[k] == QLatin1Char(' ')) {
						// Spaces only inside a sheet name, which then needs "!" right after.
						int m = k;
						while (m < n && (isNameChar(f[m]) || f[m] == QLatin1Char(' '))) {
							++m;
						}
						if (m >= n || f[m] != QLatin1Char('!')) {
							break;
						}
					}
					++k;
				}
				if (k < n && f[k] == QLatin1Char('!')) {
					sheet = f.mid(j, k - j);
					hasSheet = true;
					j = k + 1;
				}
			}
			int k = j;
			while (k < n && isNameChar(f[k])) {
				++k;
			}
			const QString word = f.mid(j, k - j);
			t.text = f.mid(i, k - i);
			t.refText = word;
			t.sheet = sheet;
			t.hasSheet = hasSheet;
			i = k;
			static const QRegularExpression cellRe(QStringLiteral("^(\\$?)([A-Za-z]{1,3})(\\$?)(\\d{1,7})$"));
			const auto m = cellRe.match(word);
			int nextNonSpace = i;
			while (nextNonSpace < n && f[nextNonSpace].isSpace()) {
				++nextNonSpace;
			}
			const bool callNext = nextNonSpace < n && f[nextNonSpace] == QLatin1Char('(');
			if (m.hasMatch() && !callNext && columnIndex(m.captured(2)) >= 0) {
				t.kind = Token::Ref;
				t.absCol = !m.captured(1).isEmpty();
				t.col = columnIndex(m.captured(2));
				t.absRow = !m.captured(3).isEmpty();
				t.row = m.captured(4).toInt() - 1;
			} else if (!hasSheet && (word.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0 || word.compare(QLatin1String("FALSE"), Qt::CaseInsensitive) == 0) && !callNext) {
				t.kind = Token::Bool;
				t.number = word.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0 ? 1 : 0;
			} else if (word.isEmpty()) {
				*error = QStringLiteral("A sheet name must be followed by a reference");
				return {};
			} else {
				t.kind = Token::Name; // a function, a column ("A" in A:A) or a row ("3" in 3:3)
			}
		} else if (c == QLatin1Char('(')) {
			t.kind = Token::LParen;
			t.text = c;
			++i;
		} else if (c == QLatin1Char(')')) {
			t.kind = Token::RParen;
			t.text = c;
			++i;
		} else if (c == QLatin1Char(',') || c == QLatin1Char(';')) {
			t.kind = Token::Sep;
			t.text = c;
			++i;
		} else {
			static const QStringList two { QStringLiteral("<="), QStringLiteral(">="), QStringLiteral("<>") };
			const QString pair = f.mid(i, 2);
			if (two.contains(pair)) {
				t.kind = Token::Op;
				t.text = pair;
				i += 2;
			} else if (QStringLiteral("+-*/^&=<>%:").contains(c)) {
				t.kind = Token::Op;
				t.text = c;
				++i;
			} else {
				*error = QStringLiteral("Unexpected character '%1'").arg(c);
				return {};
			}
		}
		t.end = i;
		out << t;
	}
	Token end;
	end.kind = Token::End;
	end.start = end.end = n;
	out << end;
	return out;
}

} // namespace Sheets::Calc
