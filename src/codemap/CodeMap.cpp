#include "codemap/CodeMap.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace CodeMap {

namespace {

enum class Family { CLike, Python, Script };

Family familyOf(const QString &suffix)
{
	if (suffix == QLatin1String("py")) {
		return Family::Python;
	}
	if (QStringList { QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mjs"), QStringLiteral("cjs") }.contains(suffix)) {
		return Family::Script;
	}
	return Family::CLike;
}

const QStringList &sourceSuffixes()
{
	static const QStringList s { QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("h"), QStringLiteral("hh"), QStringLiteral("hpp"),
		QStringLiteral("hxx"), QStringLiteral("m"), QStringLiteral("mm"), QStringLiteral("java"), QStringLiteral("kt"), QStringLiteral("cs"), QStringLiteral("swift"), QStringLiteral("go"),
		QStringLiteral("rs"), QStringLiteral("py"), QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mjs"), QStringLiteral("cjs"),
		QStringLiteral("php"), QStringLiteral("dart") };
	return s;
}

bool keyword(const QString &w)
{
	static const QSet<QString> k { QStringLiteral("if"), QStringLiteral("for"), QStringLiteral("while"), QStringLiteral("switch"), QStringLiteral("catch"), QStringLiteral("return"),
		QStringLiteral("sizeof"), QStringLiteral("else"), QStringLiteral("do"), QStringLiteral("try"), QStringLiteral("new"), QStringLiteral("delete"), QStringLiteral("throw"),
		QStringLiteral("case"), QStringLiteral("typeof"), QStringLiteral("await"), QStringLiteral("yield"), QStringLiteral("using"), QStringLiteral("foreach"), QStringLiteral("lock"),
		QStringLiteral("synchronized"), QStringLiteral("when"), QStringLiteral("match"), QStringLiteral("defer"), QStringLiteral("select"), QStringLiteral("with"),
		QStringLiteral("assert"), QStringLiteral("alignof"), QStringLiteral("decltype"), QStringLiteral("static_assert"), QStringLiteral("operator"), QStringLiteral("guard"),
		QStringLiteral("elif"), QStringLiteral("except"), QStringLiteral("function"), QStringLiteral("forEach"), QStringLiteral("Q_FOREACH"), QStringLiteral("emit") };
	return k.contains(w);
}

// Comments and string contents become spaces; lines stay where they were.
QString strip(const QString &s, Family family)
{
	QString out = s;
	const int n = s.size();
	auto blank = [&](int from, int to) {
		for (int k = from; k < to && k < n; ++k) {
			if (out.at(k) != QLatin1Char('\n')) {
				out[k] = QLatin1Char(' ');
			}
		}
	};
	int i = 0;
	while (i < n) {
		const QChar c = s.at(i);
		const QChar d = i + 1 < n ? s.at(i + 1) : QChar();
		if (family != Family::Python && c == QLatin1Char('/') && d == QLatin1Char('/')) {
			const int end = s.indexOf(QLatin1Char('\n'), i);
			blank(i, end < 0 ? n : end);
			i = end < 0 ? n : end;
		} else if (family != Family::Python && c == QLatin1Char('/') && d == QLatin1Char('*')) {
			const int end = s.indexOf(QLatin1String("*/"), i + 2);
			blank(i, end < 0 ? n : end + 2);
			i = end < 0 ? n : end + 2;
		} else if (family == Family::Python && c == QLatin1Char('#')) {
			const int end = s.indexOf(QLatin1Char('\n'), i);
			blank(i, end < 0 ? n : end);
			i = end < 0 ? n : end;
		} else if (family == Family::Python && (s.mid(i, 3) == QLatin1String("\"\"\"") || s.mid(i, 3) == QLatin1String("'''"))) {
			const int end = s.indexOf(s.mid(i, 3), i + 3);
			blank(i + 3, end < 0 ? n : end);
			i = end < 0 ? n : end + 3;
		} else if (c == QLatin1Char('"') || c == QLatin1Char('`') || (c == QLatin1Char('\'') && family != Family::CLike)
			|| (c == QLatin1Char('\'') && s.indexOf(QLatin1Char('\''), i + 1) > 0 && s.indexOf(QLatin1Char('\''), i + 1) - i <= 4)) {
			int k = i + 1;
			while (k < n && s.at(k) != c && (c == QLatin1Char('`') || s.at(k) != QLatin1Char('\n'))) {
				k += s.at(k) == QLatin1Char('\\') ? 2 : 1;
			}
			blank(i + 1, k);
			i = k + 1;
		} else {
			++i;
		}
	}
	return out;
}

int matching(const QString &s, int open, QChar o, QChar c)
{
	int depth = 0;
	for (int i = open; i < s.size(); ++i) {
		if (s.at(i) == o) {
			++depth;
		} else if (s.at(i) == c && --depth == 0) {
			return i;
		}
	}
	return s.size() - 1;
}

struct Lines
{
	QList<int> starts { 0 };
	explicit Lines(const QString &s)
	{
		for (int i = 0; i < s.size(); ++i) {
			if (s.at(i) == QLatin1Char('\n')) {
				starts << i + 1;
			}
		}
	}
	int at(int offset) const { return int(std::upper_bound(starts.cbegin(), starts.cend(), offset) - starts.cbegin()); } // 1-based
};

int complexity(const QString &body, Family family)
{
	static const QRegularExpression branch(QStringLiteral("\\b(if|for|while|case|catch|foreach|elif|except|when)\\b|&&|\\|\\||\\s\\?\\s"));
	static const QRegularExpression logic(QStringLiteral("\\b(and|or)\\b"));
	int n = 1;
	for (auto it = branch.globalMatch(body); it.hasNext(); it.next()) {
		++n;
	}
	if (family == Family::Python) {
		for (auto it = logic.globalMatch(body); it.hasNext(); it.next()) {
			++n;
		}
	}
	return n;
}

QSet<QString> words(const QString &text)
{
	static const QRegularExpression word(QStringLiteral("[A-Za-z_$][\\w$]*"));
	QSet<QString> out;
	for (auto it = word.globalMatch(text); it.hasNext();) {
		out.insert(it.next().captured());
	}
	return out;
}

QStringList splitBases(QString header)
{
	// Generic arguments and constructor calls go first: "Base<T>(x)" -> "Base".
	static const QRegularExpression generics(QStringLiteral("<[^<>]*>"));
	for (int guard = 0; guard < 4 && header.contains(QLatin1Char('<')); ++guard) {
		header.remove(generics);
	}
	header.remove(QRegularExpression(QStringLiteral("\\([^()]*\\)")));
	header.replace(QRegularExpression(QStringLiteral("\\b(extends|implements)\\b")), QStringLiteral(","));
	QStringList out;
	for (QString b : header.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
		b.remove(QRegularExpression(QStringLiteral("\\b(public|private|protected|virtual|internal|open)\\b")));
		b = b.trimmed();
		if (b.startsWith(QLatin1Char(':'))) {
			b = b.mid(1).trimmed();
		}
		b = b.section(QLatin1Char(' '), 0, 0);
		if (!b.isEmpty() && b != QLatin1String("object") && QRegularExpression(QStringLiteral("^[\\w.:]+$")).match(b).hasMatch()) {
			out << b.section(QLatin1Char('.'), -1).section(QStringLiteral("::"), -1);
		}
	}
	return out;
}

struct ClassRange
{
	QString name;
	int from, to, indent;
};

// ---- Imports -------------------------------------------------------------------------------------

struct Resolver
{
	const QSet<QString> &files;
	QHash<QString, QStringList> byName;

	explicit Resolver(const QSet<QString> &f)
		: files(f)
	{
		for (const QString &p : f) {
			byName[p.section(QLatin1Char('/'), -1)] << p;
		}
	}
	QString exact(const QString &path) const
	{
		const QString clean = QDir::cleanPath(path);
		return files.contains(clean) ? clean : QString();
	}
	// A path ending in `tail` ("net/Socket.h"), preferring one near `from`.
	QString bySuffix(const QString &tail, const QString &from) const
	{
		const QStringList candidates = byName.value(tail.section(QLatin1Char('/'), -1));
		QString best;
		for (const QString &c : candidates) {
			if (c == tail || c.endsWith(QLatin1Char('/') + tail)) {
				if (best.isEmpty() || c.section(QLatin1Char('/'), 0, 0) == from.section(QLatin1Char('/'), 0, 0)) {
					best = c;
				}
			}
		}
		return best;
	}
};

QStringList imports(const QString &rel, const QString &text, const Resolver &r)
{
	QStringList out;
	const QString dir = rel.contains(QLatin1Char('/')) ? rel.section(QLatin1Char('/'), 0, -2) + QLatin1Char('/') : QString();
	const QString suffix = QFileInfo(rel).suffix().toLower();
	auto add = [&](const QString &p) {
		if (!p.isEmpty() && p != rel && !out.contains(p)) {
			out << p;
		}
	};
	auto firstOf = [&](const QStringList &candidates) {
		for (const QString &c : candidates) {
			const QString hit = r.exact(c);
			if (!hit.isEmpty()) {
				return hit;
			}
		}
		return QString();
	};
	if (familyOf(suffix) == Family::Python) {
		static const QRegularExpression from(QStringLiteral("^\\s*from\\s+(\\.*)([\\w.]*)\\s+import\\s+([\\w, ()]+)"), QRegularExpression::MultilineOption);
		static const QRegularExpression plainImport(QStringLiteral("^\\s*import\\s+([\\w., ]+)"), QRegularExpression::MultilineOption);
		auto module = [&](const QString &dots, const QString &name) {
			QString base;
			if (!dots.isEmpty()) {
				QDir d(dir.isEmpty() ? QStringLiteral(".") : dir);
				for (int k = 1; k < dots.size(); ++k) {
					d.setPath(d.path() + QStringLiteral("/.."));
				}
				base = QDir::cleanPath(d.path()) + QLatin1Char('/');
				if (base == QLatin1String("./")) {
					base.clear();
				}
			}
			const QString path = QString(name).replace(QLatin1Char('.'), QLatin1Char('/'));
			const QString hit = firstOf({ base + path + QStringLiteral(".py"), base + path + QStringLiteral("/__init__.py"), dir + path + QStringLiteral(".py") });
			if (!hit.isEmpty() || !dots.isEmpty() || path.isEmpty()) {
				return hit;
			}
			const QString any = r.bySuffix(path + QStringLiteral(".py"), rel);
			return any.isEmpty() ? r.bySuffix(path + QStringLiteral("/__init__.py"), rel) : any;
		};
		for (auto it = from.globalMatch(text); it.hasNext();) {
			const auto m = it.next();
			const QString mod = module(m.captured(1), m.captured(2));
			if (!mod.isEmpty()) {
				add(mod);
			}
			// "from pkg import sub" may name modules.
			for (QString name : m.captured(3).remove(QLatin1Char('(')).remove(QLatin1Char(')')).split(QLatin1Char(','))) {
				name = name.trimmed().section(QLatin1Char(' '), 0, 0);
				if (!name.isEmpty()) {
					const QString sub = module(m.captured(1), m.captured(2).isEmpty() ? name : m.captured(2) + QLatin1Char('.') + name);
					if (!sub.isEmpty() && sub != mod) {
						add(sub);
					}
				}
			}
		}
		for (auto it = plainImport.globalMatch(text); it.hasNext();) {
			for (QString name : it.next().captured(1).split(QLatin1Char(','))) {
				add(module(QString(), name.trimmed().section(QLatin1Char(' '), 0, 0)));
			}
		}
		return out;
	}
	if (familyOf(suffix) == Family::Script) {
		static const QRegularExpression re(QStringLiteral("(?:from\\s*|import\\s*\\(?\\s*|require\\(\\s*)['\"](\\.{1,2}/[^'\"]+)['\"]"));
		for (auto it = re.globalMatch(text); it.hasNext();) {
			const QString spec = dir + it.next().captured(1);
			add(firstOf({ spec, spec + QStringLiteral(".ts"), spec + QStringLiteral(".tsx"), spec + QStringLiteral(".js"), spec + QStringLiteral(".jsx"), spec + QStringLiteral(".mjs"),
				spec + QStringLiteral("/index.ts"), spec + QStringLiteral("/index.tsx"), spec + QStringLiteral("/index.js"), spec + QStringLiteral("/index.jsx") }));
		}
		return out;
	}
	static const QRegularExpression include(QStringLiteral("^\\s*#\\s*(?:include|import)\\s*\"([^\"]+)\""), QRegularExpression::MultilineOption);
	for (auto it = include.globalMatch(text); it.hasNext();) {
		const QString inc = it.next().captured(1);
		const QString near = r.exact(dir + inc);
		add(near.isEmpty() ? r.bySuffix(inc, rel) : near);
	}
	if (suffix == QLatin1String("java") || suffix == QLatin1String("kt")) {
		static const QRegularExpression imp(QStringLiteral("^\\s*import\\s+(?:static\\s+)?([\\w.]+)"), QRegularExpression::MultilineOption);
		for (auto it = imp.globalMatch(text); it.hasNext();) {
			const QString path = it.next().captured(1).replace(QLatin1Char('.'), QLatin1Char('/'));
			for (const QString &ext : { QStringLiteral(".java"), QStringLiteral(".kt") }) {
				add(r.bySuffix(path + ext, rel));
			}
		}
	}
	if (suffix == QLatin1String("rs")) {
		static const QRegularExpression mod(QStringLiteral("^\\s*(?:pub\\s+)?mod\\s+(\\w+)\\s*;"), QRegularExpression::MultilineOption);
		const QString stem = QFileInfo(rel).completeBaseName();
		const QString base = (stem == QLatin1String("mod") || stem == QLatin1String("lib") || stem == QLatin1String("main")) ? dir : dir + stem + QLatin1Char('/');
		for (auto it = mod.globalMatch(text); it.hasNext();) {
			const QString name = it.next().captured(1);
			add(firstOf({ base + name + QStringLiteral(".rs"), base + name + QStringLiteral("/mod.rs") }));
		}
	}
	return out;
}

} // namespace

QHash<QString, int> countWords(const QString &text)
{
	static const QRegularExpression word(QStringLiteral("[A-Za-z_$~][\\w$]*"));
	QHash<QString, int> out;
	for (auto it = word.globalMatch(text); it.hasNext();) {
		++out[it.next().captured()];
	}
	return out;
}

namespace {

void addFile(Map &map, const QString &rel, const QString &text, const Resolver &resolver)
{
	const Family family = familyOf(QFileInfo(rel).suffix().toLower());
	const QStringList deps = imports(rel, text, resolver);
	if (!deps.isEmpty()) {
		map.imports.insert(rel, deps);
	}
	const QString s = strip(text, family);
	const Lines lines(s);

	if (family == Family::Python) {
		static const QRegularExpression cls(QStringLiteral("^([ \\t]*)class\\s+(\\w+)\\s*(?:\\(([^)]*)\\))?\\s*:"), QRegularExpression::MultilineOption);
		static const QRegularExpression def(QStringLiteral("^([ \\t]*)(?:async\\s+)?def\\s+(\\w+)\\s*\\("), QRegularExpression::MultilineOption);
		const QStringList rows = s.split(QLatin1Char('\n'));
		auto blockEnd = [&](int line, int indent) { // first line after the block (0-based)
			int k = line + 1;
			for (; k < rows.size(); ++k) {
				const QString &row = rows.at(k);
				if (row.trimmed().isEmpty()) {
					continue;
				}
				int ind = 0;
				while (ind < row.size() && row.at(ind).isSpace()) {
					++ind;
				}
				if (ind <= indent) {
					break;
				}
			}
			return k;
		};
		QList<ClassRange> ranges;
		for (auto it = cls.globalMatch(s); it.hasNext();) {
			const auto m = it.next();
			ClassInfo c;
			c.name = m.captured(2);
			c.file = rel;
			c.line = lines.at(m.capturedStart());
			QString bases = m.captured(3);
			bases.remove(QRegularExpression(QStringLiteral("\\w+\\s*=\\s*[\\w.]+"))); // metaclass=…
			c.bases = splitBases(bases);
			map.classes << c;
			ranges << ClassRange { c.name, c.line - 1, blockEnd(c.line - 1, m.captured(1).size()), int(m.captured(1).size()) };
		}
		for (auto it = def.globalMatch(s); it.hasNext();) {
			const auto m = it.next();
			Function f;
			const int line = lines.at(m.capturedStart(2)) - 1;
			const int indent = m.captured(1).size();
			const int end = blockEnd(line, indent);
			QString owner;
			for (const ClassRange &r : ranges) {
				if (line > r.from && line < r.to && r.indent < indent) {
					owner = r.name; // the innermost wins: later classes start later
				}
			}
			f.name = owner.isEmpty() ? m.captured(2) : owner + QStringLiteral("::") + m.captured(2);
			f.file = rel;
			f.line = line + 1;
			f.lines = end - line;
			const QString body = rows.mid(line + 1, end - line - 1).join(QLatin1Char('\n'));
			f.complexity = complexity(body, family);
			f.calls = words(body);
			const QString n = m.captured(2);
			f.entry = (n.startsWith(QLatin1String("__")) && n.endsWith(QLatin1String("__"))) || n.startsWith(QLatin1String("test")) || n == QLatin1String("main");
			map.functions << f;
		}
		return;
	}

	// Classes: a name followed (after bases) by '{'; forward declarations end in ';'.
	static const QRegularExpression cls(QStringLiteral("\\b(?<!enum\\s)(class|struct|interface|trait|record|object)\\s+(?:\\w+\\s+)*?([A-Za-z_]\\w*)"));
	QList<ClassRange> ranges;
	for (auto it = cls.globalMatch(s); it.hasNext();) {
		const auto m = it.next();
		int k = m.capturedEnd();
		while (k < s.size() && s.at(k) != QLatin1Char('{') && s.at(k) != QLatin1Char(';') && s.at(k) != QLatin1Char('}') && s.at(k) != QLatin1Char('=')) {
			++k;
		}
		if (k >= s.size() || s.at(k) != QLatin1Char('{')) {
			continue;
		}
		QString header = s.mid(m.capturedEnd(), k - m.capturedEnd()).simplified();
		if (header.startsWith(QLatin1Char('<'))) {
			header = header.mid(matching(header, 0, QLatin1Char('<'), QLatin1Char('>')) + 1).trimmed();
		}
		if (header.startsWith(QLatin1String("final"))) {
			header = header.mid(5).trimmed();
		}
		if (header.startsWith(QLatin1Char('('))) { // Kotlin / record constructor
			header = header.mid(matching(header, 0, QLatin1Char('('), QLatin1Char(')')) + 1).trimmed();
		}
		if (header.startsWith(QLatin1String("where")) || header.contains(QLatin1String(" where "))) {
			header = header.section(QLatin1String("where"), 0, 0).trimmed();
		}
		if (!header.isEmpty() && !header.startsWith(QLatin1Char(':')) && !header.startsWith(QLatin1String("extends")) && !header.startsWith(QLatin1String("implements"))) {
			continue; // "template<class T> void f() {" and the like
		}
		ClassInfo c;
		c.name = m.captured(2);
		c.file = rel;
		c.line = lines.at(m.capturedStart(2));
		c.bases = splitBases(header);
		map.classes << c;
		ranges << ClassRange { c.name, k, matching(s, k, QLatin1Char('{'), QLatin1Char('}')), 0 };
	}
	if (QFileInfo(rel).suffix() == QLatin1String("rs")) {
		static const QRegularExpression impl(QStringLiteral("\\bimpl\\s*(?:<[^>]*>\\s*)?([\\w:]+)(?:<[^>]*>)?\\s+for\\s+([\\w:]+)"));
		for (auto it = impl.globalMatch(s); it.hasNext();) {
			const auto m = it.next();
			const QString type = m.captured(2).section(QStringLiteral("::"), -1);
			bool found = false;
			for (ClassInfo &c : map.classes) {
				if (c.name == type && c.file == rel) {
					c.bases << m.captured(1).section(QStringLiteral("::"), -1);
					found = true;
				}
			}
			if (!found) {
				map.classes << ClassInfo { type, rel, lines.at(m.capturedStart(2)), { m.captured(1).section(QStringLiteral("::"), -1) } };
			}
		}
		static const QRegularExpression implBlock(QStringLiteral("\\bimpl\\s*(?:<[^>]*>\\s*)?(?:[\\w:]+(?:<[^>]*>)?\\s+for\\s+)?([\\w:]+)[^{;]*\\{"));
		for (auto it = implBlock.globalMatch(s); it.hasNext();) {
			const auto m = it.next();
			ranges << ClassRange { m.captured(1).section(QStringLiteral("::"), -1), int(m.capturedEnd() - 1), matching(s, int(m.capturedEnd() - 1), QLatin1Char('{'), QLatin1Char('}')), 0 };
		}
	}

	// Functions: a name, its parameters, then '{' (after const / -> T / : init-list …).
	static const QRegularExpression fn(QStringLiteral("([A-Za-z_~$][\\w$]*(?:::~?[A-Za-z_]\\w*)*)\\s*(?:<[^<>(){};]*>)?\\s*\\("));
	static const QRegularExpression arrow(QStringLiteral("\\b(?:const|let|var)\\s+([A-Za-z_$][\\w$]*)\\s*(?::[^=]+)?=\\s*(?:async\\s*)?(?:\\([^()]*\\)|[A-Za-z_$][\\w$]*)\\s*(?::[^=]+)?=>\\s*\\{"));
	struct Found { QString name; int start, open; QString tail; };
	QList<Found> found;
	int cursor = 0;
	for (auto it = fn.globalMatch(s); it.hasNext();) {
		const auto m = it.next();
		if (m.capturedStart() < cursor) {
			continue;
		}
		const QString name = m.captured(1);
		const QString last = name.section(QStringLiteral("::"), -1);
		if (keyword(last) || keyword(name)) {
			continue;
		}
		int p = m.capturedStart(1) - 1;
		while (p >= 0 && s.at(p).isSpace()) {
			--p;
		}
		if (p >= 0 && (s.at(p) == QLatin1Char('.') || (s.at(p) == QLatin1Char('>') && p > 0 && s.at(p - 1) == QLatin1Char('-')) || s.at(p) == QLatin1Char('='))) {
			continue; // a call: obj.f(, p->f(, x = f(
		}
		const int close = matching(s, m.capturedEnd() - 1, QLatin1Char('('), QLatin1Char(')'));
		int k = close + 1;
		while (k < s.size() && s.at(k) != QLatin1Char('{') && s.at(k) != QLatin1Char(';') && s.at(k) != QLatin1Char('}') && k - close < 300) {
			++k;
		}
		if (k >= s.size() || s.at(k) != QLatin1Char('{')) {
			continue;
		}
		const QString tail = s.mid(close + 1, k - close - 1);
		if (tail.contains(QLatin1String("=>")) || tail.trimmed().startsWith(QLatin1Char('='))) {
			continue;
		}
		found << Found { name, int(m.capturedStart(1)), k, tail };
		cursor = matching(s, k, QLatin1Char('{'), QLatin1Char('}')) + 1;
	}
	for (auto it = arrow.globalMatch(s); it.hasNext();) {
		const auto m = it.next();
		found << Found { m.captured(1), int(m.capturedStart(1)), int(m.capturedEnd() - 1), QString() };
	}
	for (const Found &f0 : found) {
		const int close = matching(s, f0.open, QLatin1Char('{'), QLatin1Char('}'));
		Function f;
		QString owner;
		if (!f0.name.contains(QStringLiteral("::"))) {
			for (const ClassRange &r : ranges) {
				if (f0.start > r.from && f0.start < r.to) {
					owner = r.name;
				}
			}
		}
		f.name = owner.isEmpty() ? f0.name : owner + QStringLiteral("::") + f0.name;
		f.file = rel;
		f.line = lines.at(f0.start);
		f.lines = lines.at(close) - f.line + 1;
		const QString body = s.mid(f0.open + 1, close - f0.open - 1);
		f.complexity = complexity(body, family);
		f.calls = words(body);
		const QString n = f.shortName();
		const QString cls = f.name.contains(QStringLiteral("::")) ? f.name.section(QStringLiteral("::"), -2, -2) : QString();
		f.entry = n == QLatin1String("main") || n == QLatin1String("init") || n.startsWith(QLatin1Char('~')) || n == cls || n == QLatin1String("constructor")
			|| n.startsWith(QLatin1String("test")) || n.startsWith(QLatin1String("Test")) || f0.tail.contains(QLatin1String("override")) || n.endsWith(QLatin1String("Event"))
			|| s.mid(qMax(0, f0.start - 60), qMin(60, f0.start)).contains(QLatin1String("@Override"));
		map.functions << f;
	}
}

} // namespace

void addFile(Map &map, const QString &rel, const QString &text, const QSet<QString> &files)
{
	addFile(map, rel, text, Resolver(files));
}

void finish(Map &map, const QHash<QString, int> &wordCounts)
{
	QHash<QString, int> definitions;
	for (const Function &f : map.functions) {
		++definitions[f.shortName()];
	}
	for (Function &f : map.functions) {
		f.references = qMax(0, wordCounts.value(f.shortName()) - definitions.value(f.shortName()));
		QSet<QString> calls;
		for (const QString &w : f.calls) {
			if (w != f.shortName() && definitions.contains(w)) {
				calls.insert(w);
			}
		}
		f.calls = calls;
	}
}

bool possiblyUnused(const Function &f)
{
	return !f.entry && f.references == 0;
}

Map analyze(const QString &root, int maxFiles)
{
	Map map;
	static const QSet<QString> skip { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral("dist"), QStringLiteral("target"), QStringLiteral("vendor"),
		QStringLiteral("venv"), QStringLiteral(".venv"), QStringLiteral("__pycache__"), QStringLiteral("third_party"), QStringLiteral("external"), QStringLiteral("Pods"), QStringLiteral(".gradle") };
	QStringList paths;
	QDirIterator it(root, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
	const QDir base(root);
	while (it.hasNext()) {
		const QString path = it.next();
		const QString rel = base.relativeFilePath(path);
		const QStringList parts = rel.split(QLatin1Char('/'));
		if (std::any_of(parts.cbegin(), parts.cend() - 1, [](const QString &p) { return skip.contains(p) || p.startsWith(QLatin1String("build")) || p.startsWith(QLatin1Char('.')); })) {
			continue;
		}
		if (!sourceSuffixes().contains(it.fileInfo().suffix().toLower()) || it.fileInfo().size() > 2 * 1024 * 1024) {
			continue;
		}
		if (paths.size() >= maxFiles) {
			map.truncated = true;
			break;
		}
		paths << rel;
	}
	const QSet<QString> files(paths.cbegin(), paths.cend());
	const Resolver resolver(files);
	QHash<QString, int> counts;
	for (const QString &rel : paths) {
		QFile f(base.filePath(rel));
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QString text = QString::fromUtf8(f.readAll());
		addFile(map, rel, text, resolver);
		const QHash<QString, int> c = countWords(strip(text, familyOf(QFileInfo(rel).suffix().toLower())));
		for (auto w = c.begin(); w != c.end(); ++w) {
			counts[w.key()] += w.value();
		}
	}
	map.files = paths.size();
	finish(map, counts);
	return map;
}

} // namespace CodeMap
