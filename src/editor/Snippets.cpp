#include "editor/Snippets.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>

namespace Snippets {

namespace {

QString g_workspaceRoot;
QHash<QString, QList<Snippet>> g_cache;
QList<QPair<QString, QString>> g_extensionFiles;
QElapsedTimer g_cacheAge;

// VS Code's JSON allows comments and trailing commas in snippet files.
QByteArray stripJsonComments(const QByteArray &in)
{
	QByteArray out;
	out.reserve(in.size());
	bool inString = false;
	for (int i = 0; i < in.size(); ++i) {
		const char c = in.at(i);
		if (inString) {
			out += c;
			if (c == '\\' && i + 1 < in.size()) {
				out += in.at(++i);
			} else if (c == '"') {
				inString = false;
			}
			continue;
		}
		if (c == '"') {
			inString = true;
			out += c;
		} else if (c == '/' && i + 1 < in.size() && in.at(i + 1) == '/') {
			while (i < in.size() && in.at(i) != '\n') {
				++i;
			}
			out += '\n';
		} else if (c == '/' && i + 1 < in.size() && in.at(i + 1) == '*') {
			i += 2;
			while (i + 1 < in.size() && !(in.at(i) == '*' && in.at(i + 1) == '/')) {
				++i;
			}
			++i;
		} else if (c == ',') {
			int j = i + 1;
			while (j < in.size() && QChar(in.at(j)).isSpace()) {
				++j;
			}
			if (j < in.size() && (in.at(j) == '}' || in.at(j) == ']')) {
				continue; // trailing comma
			}
			out += c;
		} else {
			out += c;
		}
	}
	return out;
}

// languageId empty: take every snippet whose "scope" is empty or contains the language.
void loadFile(const QString &path, const QString &languageId, bool scoped, QList<Snippet> *out)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const QJsonObject root = QJsonDocument::fromJson(stripJsonComments(f.readAll())).object();
	const bool bundled = path.startsWith(QLatin1Char(':'));
	for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
		const QJsonObject o = it.value().toObject();
		if (scoped) {
			const QString scope = o.value(QStringLiteral("scope")).toString().trimmed();
			if (!scope.isEmpty()) {
				bool match = false;
				for (const QString &s : scope.split(QLatin1Char(','))) {
					match = match || s.trimmed() == languageId;
				}
				if (!match) {
					continue;
				}
			}
		}
		const QJsonValue prefixValue = o.value(QStringLiteral("prefix"));
		const QJsonValue bodyValue = o.value(QStringLiteral("body"));
		QString body;
		if (bodyValue.isArray()) {
			QStringList lines;
			for (const QJsonValue &line : bodyValue.toArray()) {
				lines << line.toString();
			}
			body = lines.join(QLatin1Char('\n'));
		} else {
			body = bodyValue.toString();
		}
		const QString description = o.value(QStringLiteral("description")).toString(it.key());
		QStringList prefixes;
		if (prefixValue.isArray()) {
			for (const QJsonValue &p : prefixValue.toArray()) {
				prefixes << p.toString();
			}
		} else {
			prefixes << prefixValue.toString();
		}
		for (const QString &prefix : prefixes) {
			if (!prefix.isEmpty()) {
				out->append(Snippet { prefix, description, body, bundled ? QString() : path });
			}
		}
	}
}

void loadCodeSnippets(const QString &dir, const QString &languageId, QList<Snippet> *out)
{
	if (dir.isEmpty()) {
		return;
	}
	const QFileInfoList files = QDir(dir).entryInfoList({ QStringLiteral("*.code-snippets") }, QDir::Files, QDir::Name);
	for (const QFileInfo &fi : files) {
		loadFile(fi.absoluteFilePath(), languageId, true, out);
	}
}

// ---------------------------------------------------------------------------
// Parser: builds a small tree first, so mirrors ($1 used before ${1:default}) get the default.
// ---------------------------------------------------------------------------

struct Transform {
	QString regex;
	QString format;
	QString options;
	bool valid = false;
};

struct Node {
	enum Kind { Text, Tabstop, Variable, Choice } kind = Text;
	QString text;    // Text: the text; Variable: the name
	int index = 0;
	bool hasDefault = false;
	QList<Node> children;
	QStringList choices;
	Transform transform;
};

class Parser
{
public:
	explicit Parser(const QString &s)
		: m_s(s)
	{
	}

	QList<Node> parse(const QString &stop = QString())
	{
		QList<Node> nodes;
		QString text;
		auto flush = [&] {
			if (!text.isEmpty()) {
				Node n;
				n.text = text;
				nodes << n;
				text.clear();
			}
		};
		while (m_i < m_s.size()) {
			const QChar c = m_s.at(m_i);
			if (!stop.isEmpty() && stop.contains(c)) {
				break;
			}
			if (c == QLatin1Char('\\') && m_i + 1 < m_s.size() && QStringLiteral("$}\\").contains(m_s.at(m_i + 1))) {
				text += m_s.at(m_i + 1);
				m_i += 2;
				continue;
			}
			if (c == QLatin1Char('$')) {
				const int save = m_i;
				Node n;
				if (parseDollar(&n)) {
					flush();
					nodes << n;
					continue;
				}
				m_i = save;
			}
			text += c;
			++m_i;
		}
		flush();
		return nodes;
	}

private:
	bool parseInt(int *out)
	{
		const int start = m_i;
		while (m_i < m_s.size() && m_s.at(m_i).isDigit()) {
			++m_i;
		}
		if (m_i == start) {
			return false;
		}
		*out = m_s.mid(start, m_i - start).toInt();
		return true;
	}

	bool parseName(QString *out)
	{
		const int start = m_i;
		if (m_i < m_s.size() && (m_s.at(m_i).isLetter() || m_s.at(m_i) == QLatin1Char('_'))) {
			++m_i;
			while (m_i < m_s.size() && (m_s.at(m_i).isLetterOrNumber() || m_s.at(m_i) == QLatin1Char('_'))) {
				++m_i;
			}
		}
		*out = m_s.mid(start, m_i - start);
		return !out->isEmpty();
	}

	bool expect(QChar c)
	{
		if (m_i < m_s.size() && m_s.at(m_i) == c) {
			++m_i;
			return true;
		}
		return false;
	}

	// "/regex/format/options}" after the name or index.
	bool parseTransform(Transform *t)
	{
		if (!expect(QLatin1Char('/'))) {
			return false;
		}
		auto until = [this](QChar end, QString *out) {
			while (m_i < m_s.size() && m_s.at(m_i) != end) {
				if (m_s.at(m_i) == QLatin1Char('\\') && m_i + 1 < m_s.size()) {
					if (m_s.at(m_i + 1) == end) {
						*out += end;
					} else {
						*out += m_s.at(m_i);
						*out += m_s.at(m_i + 1);
					}
					m_i += 2;
					continue;
				}
				*out += m_s.at(m_i++);
			}
			return expect(end);
		};
		if (!until(QLatin1Char('/'), &t->regex)) {
			return false;
		}
		// The format may contain ${1:/upcase}, so count braces.
		int depth = 0;
		while (m_i < m_s.size()) {
			const QChar c = m_s.at(m_i);
			if (c == QLatin1Char('\\') && m_i + 1 < m_s.size()) {
				t->format += c;
				t->format += m_s.at(m_i + 1);
				m_i += 2;
				continue;
			}
			if (c == QLatin1Char('{')) {
				++depth;
			} else if (c == QLatin1Char('}')) {
				--depth;
			} else if (c == QLatin1Char('/') && depth <= 0) {
				break;
			}
			t->format += c;
			++m_i;
		}
		if (!expect(QLatin1Char('/'))) {
			return false;
		}
		while (m_i < m_s.size() && m_s.at(m_i).isLetter()) {
			t->options += m_s.at(m_i++);
		}
		t->valid = true;
		return true;
	}

	bool parseDollar(Node *n)
	{
		++m_i; // '$'
		if (m_i >= m_s.size()) {
			return false;
		}
		int index = 0;
		QString name;
		if (parseInt(&index)) {
			n->kind = Node::Tabstop;
			n->index = index;
			return true;
		}
		if (parseName(&name)) {
			n->kind = Node::Variable;
			n->text = name;
			return true;
		}
		if (!expect(QLatin1Char('{'))) {
			return false;
		}
		if (parseInt(&index)) {
			n->index = index;
			if (expect(QLatin1Char('}'))) {
				n->kind = Node::Tabstop;
				return true;
			}
			if (expect(QLatin1Char(':'))) {
				n->kind = Node::Tabstop;
				n->hasDefault = true;
				n->children = parse(QStringLiteral("}"));
				return expect(QLatin1Char('}'));
			}
			if (expect(QLatin1Char('|'))) {
				n->kind = Node::Choice;
				QString choice;
				while (m_i < m_s.size()) {
					const QChar c = m_s.at(m_i);
					if (c == QLatin1Char('\\') && m_i + 1 < m_s.size() && QStringLiteral(",|\\$}").contains(m_s.at(m_i + 1))) {
						choice += m_s.at(m_i + 1);
						m_i += 2;
						continue;
					}
					if (c == QLatin1Char(',')) {
						n->choices << choice;
						choice.clear();
						++m_i;
						continue;
					}
					if (c == QLatin1Char('|')) {
						n->choices << choice;
						++m_i;
						return expect(QLatin1Char('}'));
					}
					choice += c;
					++m_i;
				}
				return false;
			}
			if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('/')) {
				n->kind = Node::Tabstop;
				return parseTransform(&n->transform) && expect(QLatin1Char('}'));
			}
			return false;
		}
		if (parseName(&name)) {
			n->kind = Node::Variable;
			n->text = name;
			if (expect(QLatin1Char('}'))) {
				return true;
			}
			if (expect(QLatin1Char(':'))) {
				n->hasDefault = true;
				n->children = parse(QStringLiteral("}"));
				return expect(QLatin1Char('}'));
			}
			if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('/')) {
				return parseTransform(&n->transform) && expect(QLatin1Char('}'));
			}
		}
		return false;
	}

	const QString &m_s;
	int m_i = 0;
};

QString applyTransform(const QString &value, const Transform &t)
{
	if (!t.valid) {
		return value;
	}
	QRegularExpression::PatternOptions opts;
	if (t.options.contains(QLatin1Char('i'))) {
		opts |= QRegularExpression::CaseInsensitiveOption;
	}
	if (t.options.contains(QLatin1Char('m'))) {
		opts |= QRegularExpression::MultilineOption;
	}
	const QRegularExpression re(t.regex, opts);
	if (!re.isValid()) {
		return value;
	}
	const bool global = t.options.contains(QLatin1Char('g'));
	static const QRegularExpression ref(QStringLiteral("\\$(\\d+)|\\$\\{(\\d+)(?::(?:/(upcase|downcase|capitalize|camelcase|pascalcase)|\\+([^}]*)|\\?([^:}]*):([^}]*)|-?([^}]*)))?\\}"));
	auto format = [&](const QRegularExpressionMatch &m) {
		QString out;
		int pos = 0;
		auto it = ref.globalMatch(t.format);
		while (it.hasNext()) {
			const QRegularExpressionMatch r = it.next();
			out += t.format.mid(pos, r.capturedStart() - pos);
			pos = int(r.capturedEnd());
			const int group = (r.captured(1).isEmpty() ? r.captured(2) : r.captured(1)).toInt();
			QString g = m.captured(group);
			const QString op = r.captured(3);
			if (op == QLatin1String("upcase")) {
				g = g.toUpper();
			} else if (op == QLatin1String("downcase")) {
				g = g.toLower();
			} else if (op == QLatin1String("capitalize")) {
				g = g.isEmpty() ? g : g.left(1).toUpper() + g.mid(1);
			} else if (op == QLatin1String("camelcase") || op == QLatin1String("pascalcase")) {
				const QStringList words = g.split(QRegularExpression(QStringLiteral("[-_\\s]+")), Qt::SkipEmptyParts);
				g.clear();
				for (int i = 0; i < words.size(); ++i) {
					const QString w = words.at(i).toLower();
					g += (i == 0 && op == QLatin1String("camelcase")) ? w : w.left(1).toUpper() + w.mid(1);
				}
			} else if (r.capturedStart(4) >= 0) {
				g = g.isEmpty() ? QString() : r.captured(4); // ${1:+if}
			} else if (r.capturedStart(5) >= 0) {
				g = g.isEmpty() ? r.captured(6) : r.captured(5); // ${1:?if:else}
			} else if (r.capturedStart(7) >= 0 && g.isEmpty()) {
				g = r.captured(7); // ${1:-else} / ${1:else}
			}
			out += g;
		}
		out += t.format.mid(pos);
		out.replace(QStringLiteral("\\n"), QStringLiteral("\n")).replace(QStringLiteral("\\t"), QStringLiteral("\t"));
		return out;
	};
	QString result;
	int pos = 0;
	auto it = re.globalMatch(value);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (m.capturedLength() == 0 && m.capturedStart() >= value.size()) {
			break;
		}
		result += value.mid(pos, m.capturedStart() - pos);
		result += format(m);
		pos = int(m.capturedEnd());
		if (!global) {
			break;
		}
	}
	result += value.mid(pos);
	return result;
}

class Renderer
{
public:
	explicit Renderer(const VariableResolver &resolve)
		: m_resolve(resolve)
	{
	}

	void collectDefaults(const QList<Node> &nodes)
	{
		for (const Node &n : nodes) {
			if ((n.kind == Node::Tabstop && n.hasDefault) || n.kind == Node::Choice) {
				if (!m_defaults.contains(n.index)) {
					m_defaults.insert(n.index, &n);
				}
			}
			collectDefaults(n.children);
		}
	}

	void render(const QList<Node> &nodes, bool withStops)
	{
		for (const Node &n : nodes) {
			switch (n.kind) {
			case Node::Text:
				out += n.text;
				break;
			case Node::Tabstop:
			case Node::Choice: {
				const int start = int(out.size());
				QStringList choices = n.choices;
				if (n.kind == Node::Choice) {
					out += n.choices.value(0);
				} else if (n.hasDefault) {
					render(n.children, withStops);
				} else if (const Node *def = m_defaults.value(n.index); def && depth < 8) {
					++depth;
					if (def->kind == Node::Choice) {
						out += def->choices.value(0);
						choices = def->choices;
					} else {
						render(def->children, false); // a mirror repeats the text, not the nested stops
					}
					--depth;
				}
				if (n.transform.valid) {
					const QString value = out.mid(start);
					out.truncate(start);
					out += applyTransform(value, n.transform);
					break; // transformed mirrors are not editable stops
				}
				if (withStops) {
					stops << SnippetTabstop { n.index, start, int(out.size()) - start, choices };
				}
				break;
			}
			case Node::Variable: {
				QString value = m_resolve ? m_resolve(n.text) : QString();
				if (value.isNull()) {
					value = standardVariable(n.text);
				}
				if (!value.isNull()) {
					out += applyTransform(value, n.transform);
				} else if (n.hasDefault) {
					render(n.children, withStops);
				} else {
					out += n.text; // unknown variable: its name, like VS Code
				}
				break;
			}
			}
		}
	}

	QString out;
	QList<SnippetTabstop> stops;

private:
	const VariableResolver &m_resolve;
	QHash<int, const Node *> m_defaults;
	int depth = 0;
};

} // namespace

QString userSnippetsDir()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/snippets");
	QDir().mkpath(dir);
	return dir;
}

QString workspaceSnippetsDir()
{
	return g_workspaceRoot.isEmpty() ? QString() : g_workspaceRoot + QStringLiteral("/.vscode");
}

void setWorkspaceRoot(const QString &root)
{
	if (g_workspaceRoot != root) {
		g_workspaceRoot = root;
		invalidate();
	}
}

void setExtensionSnippets(const QList<QPair<QString, QString>> &files)
{
	g_extensionFiles = files;
	g_cache.clear();
}

void invalidate()
{
	g_cache.clear();
}

bool isSnippetFile(const QString &path)
{
	if (path.endsWith(QLatin1String(".code-snippets"), Qt::CaseInsensitive)) {
		return true;
	}
	return QFileInfo(path).absolutePath() == QFileInfo(userSnippetsDir()).absoluteFilePath() && path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive);
}

QList<Snippet> forLanguage(const QString &languageId)
{
	// User files can change outside RYTE too; re-read them every few seconds at most.
	if (!g_cacheAge.isValid() || g_cacheAge.elapsed() > 4000) {
		g_cache.clear();
		g_cacheAge.start();
	}
	auto it = g_cache.constFind(languageId);
	if (it != g_cache.constEnd()) {
		return *it;
	}
	QList<Snippet> list;
	loadFile(QStringLiteral(":/snippets/%1.json").arg(languageId), languageId, false, &list);
	loadFile(userSnippetsDir() + QStringLiteral("/%1.json").arg(languageId), languageId, false, &list);
	loadCodeSnippets(userSnippetsDir(), languageId, &list);
	loadCodeSnippets(workspaceSnippetsDir(), languageId, &list);
	for (const auto &file : std::as_const(g_extensionFiles)) {
		if (file.first == languageId) {
			loadFile(file.second, languageId, false, &list);
		} else if (file.first == QLatin1String("*")) {
			loadFile(file.second, languageId, true, &list);
		}
	}
	g_cache.insert(languageId, list);
	return list;
}

QString displayDescription(const Snippet &snippet)
{
	if (!snippet.source.isEmpty()) {
		return snippet.description;
	}
	return QCoreApplication::translate("Snippets", snippet.description.toUtf8().constData());
}

QString standardVariable(const QString &name)
{
	const QDateTime now = QDateTime::currentDateTime();
	const QLocale en(QLocale::English);
	if (name == QLatin1String("CURRENT_YEAR")) {
		return now.toString(QStringLiteral("yyyy"));
	}
	// Korean forms: 2026년 10월 4일 (토), 오후 3:07, 토요일.
	if (name.endsWith(QLatin1String("_KO"))) {
		const QLocale ko(QLocale::Korean, QLocale::SouthKorea);
		const QString day = ko.dayName(now.date().dayOfWeek(), QLocale::ShortFormat);
		if (name == QLatin1String("CURRENT_DATE_KO")) {
			return QStringLiteral("%1년 %2월 %3일 (%4)").arg(now.date().year()).arg(now.date().month()).arg(now.date().day()).arg(day);
		}
		if (name == QLatin1String("CURRENT_DATE_SHORT_KO")) {
			return QStringLiteral("%1. %2. %3.").arg(now.date().year()).arg(now.date().month()).arg(now.date().day());
		}
		if (name == QLatin1String("CURRENT_TIME_KO")) {
			const int hour = now.time().hour();
			return QStringLiteral("%1 %2:%3").arg(hour < 12 ? QStringLiteral("오전") : QStringLiteral("오후")).arg(hour % 12 == 0 ? 12 : hour % 12).arg(now.time().minute(), 2, 10, QLatin1Char('0'));
		}
		if (name == QLatin1String("CURRENT_DAY_NAME_KO")) {
			return ko.dayName(now.date().dayOfWeek());
		}
		if (name == QLatin1String("CURRENT_DATETIME_KO")) {
			return standardVariable(QStringLiteral("CURRENT_DATE_KO")) + QLatin1Char(' ') + standardVariable(QStringLiteral("CURRENT_TIME_KO"));
		}
	}
	if (name == QLatin1String("CURRENT_YEAR_SHORT")) {
		return now.toString(QStringLiteral("yy"));
	}
	if (name == QLatin1String("CURRENT_MONTH")) {
		return now.toString(QStringLiteral("MM"));
	}
	if (name == QLatin1String("CURRENT_MONTH_NAME")) {
		return en.monthName(now.date().month());
	}
	if (name == QLatin1String("CURRENT_MONTH_NAME_SHORT")) {
		return en.monthName(now.date().month(), QLocale::ShortFormat);
	}
	if (name == QLatin1String("CURRENT_DATE")) {
		return now.toString(QStringLiteral("dd"));
	}
	if (name == QLatin1String("CURRENT_DAY_NAME")) {
		return en.dayName(now.date().dayOfWeek());
	}
	if (name == QLatin1String("CURRENT_DAY_NAME_SHORT")) {
		return en.dayName(now.date().dayOfWeek(), QLocale::ShortFormat);
	}
	if (name == QLatin1String("CURRENT_HOUR")) {
		return now.toString(QStringLiteral("HH"));
	}
	if (name == QLatin1String("CURRENT_MINUTE")) {
		return now.toString(QStringLiteral("mm"));
	}
	if (name == QLatin1String("CURRENT_SECOND")) {
		return now.toString(QStringLiteral("ss"));
	}
	if (name == QLatin1String("CURRENT_SECONDS_UNIX")) {
		return QString::number(now.toSecsSinceEpoch());
	}
	if (name == QLatin1String("CURRENT_TIMEZONE_OFFSET")) {
		const int offset = now.offsetFromUtc() / 60;
		return QStringLiteral("%1%2:%3").arg(offset < 0 ? QLatin1Char('-') : QLatin1Char('+')).arg(qAbs(offset) / 60, 2, 10, QLatin1Char('0')).arg(qAbs(offset) % 60, 2, 10, QLatin1Char('0'));
	}
	if (name == QLatin1String("RANDOM")) {
		return QStringLiteral("%1").arg(QRandomGenerator::global()->bounded(1000000), 6, 10, QLatin1Char('0'));
	}
	if (name == QLatin1String("RANDOM_HEX")) {
		return QStringLiteral("%1").arg(QRandomGenerator::global()->bounded(0x1000000), 6, 16, QLatin1Char('0'));
	}
	if (name == QLatin1String("UUID")) {
		return QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	if (name == QLatin1String("WORKSPACE_FOLDER")) {
		return g_workspaceRoot.isEmpty() ? QString() : QDir::toNativeSeparators(g_workspaceRoot);
	}
	if (name == QLatin1String("WORKSPACE_NAME")) {
		return g_workspaceRoot.isEmpty() ? QString() : QFileInfo(g_workspaceRoot).fileName();
	}
	return QString();
}

ExpandedSnippet expand(const QString &body, const QString &indent, const VariableResolver &resolve)
{
	Parser parser(body);
	const QList<Node> nodes = parser.parse();
	Renderer r(resolve);
	r.collectDefaults(nodes);
	r.render(nodes, true);

	ExpandedSnippet result;
	QString text = r.out;
	bool hasFinal = false;
	for (const SnippetTabstop &s : std::as_const(r.stops)) {
		hasFinal = hasFinal || s.index == 0;
	}
	if (!hasFinal) {
		r.stops << SnippetTabstop { 0, int(text.size()), 0, {} };
	}
	// Indent continuation lines and shift offsets accordingly.
	auto shift = [&](int offset) {
		return offset + int(QStringView(text).left(offset).count(QLatin1Char('\n')) * indent.size());
	};
	for (SnippetTabstop s : std::as_const(r.stops)) {
		const int end = shift(s.start + s.length);
		s.start = shift(s.start);
		s.length = end - s.start;
		result.stops << s;
	}
	text.replace(QLatin1Char('\n'), QLatin1Char('\n') + indent);
	result.text = text;
	return result;
}

}
