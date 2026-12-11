#include "translate/TranslationFiles.h"

#include <algorithm>

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace Translations {

// ---- Ordered JSON ----------------------------------------------------------------------------

struct JsonNode
{
	enum Kind { Object, Array, String, Other } kind = Other;
	QList<QPair<QString, QSharedPointer<JsonNode>>> members;
	QList<QSharedPointer<JsonNode>> items;
	QString text; // the string, or the raw JSON of a number / true / false / null
};

namespace {

constexpr QChar KeySep(0x1f); // between the levels of a nested JSON key
constexpr QChar CtxSep(0x04); // between context and source (.po, .ts)

struct JsonReader
{
	const QString &s;
	int i = 0;
	QString error;

	void ws()
	{
		while (i < s.size() && s.at(i).isSpace()) {
			++i;
		}
	}
	QString string()
	{
		QString out;
		++i; // "
		while (i < s.size() && s.at(i) != QLatin1Char('"')) {
			QChar c = s.at(i++);
			if (c == QLatin1Char('\\') && i < s.size()) {
				const QChar e = s.at(i++);
				switch (e.unicode()) {
				case 'n': c = QLatin1Char('\n'); break;
				case 't': c = QLatin1Char('\t'); break;
				case 'r': c = QLatin1Char('\r'); break;
				case 'b': c = QLatin1Char('\b'); break;
				case 'f': c = QLatin1Char('\f'); break;
				case 'u': c = QChar(s.mid(i, 4).toUShort(nullptr, 16)); i += 4; break;
				default: c = e;
				}
			}
			out += c;
		}
		++i;
		return out;
	}
	QSharedPointer<JsonNode> value()
	{
		auto n = QSharedPointer<JsonNode>::create();
		ws();
		if (i >= s.size()) {
			error = QStringLiteral("unexpected end");
			return n;
		}
		const QChar c = s.at(i);
		if (c == QLatin1Char('{')) {
			n->kind = JsonNode::Object;
			++i;
			ws();
			while (i < s.size() && s.at(i) != QLatin1Char('}') && error.isEmpty()) {
				if (s.at(i) != QLatin1Char('"')) {
					error = QStringLiteral("expected a key at %1").arg(i);
					break;
				}
				const QString key = string();
				ws();
				if (i < s.size() && s.at(i) == QLatin1Char(':')) {
					++i;
				}
				n->members.append({ key, value() });
				ws();
				if (i < s.size() && s.at(i) == QLatin1Char(',')) {
					++i;
					ws();
				}
			}
			++i;
		} else if (c == QLatin1Char('[')) {
			n->kind = JsonNode::Array;
			++i;
			ws();
			while (i < s.size() && s.at(i) != QLatin1Char(']') && error.isEmpty()) {
				n->items.append(value());
				ws();
				if (i < s.size() && s.at(i) == QLatin1Char(',')) {
					++i;
					ws();
				}
			}
			++i;
		} else if (c == QLatin1Char('"')) {
			n->kind = JsonNode::String;
			n->text = string();
		} else {
			const int start = i;
			while (i < s.size() && !QStringLiteral(",}] \t\r\n").contains(s.at(i))) {
				++i;
			}
			n->text = s.mid(start, i - start);
		}
		return n;
	}
};

QString quote(const QString &s)
{
	QString out = QStringLiteral("\"");
	for (const QChar c : s) {
		switch (c.unicode()) {
		case '"': out += QLatin1String("\\\""); break;
		case '\\': out += QLatin1String("\\\\"); break;
		case '\n': out += QLatin1String("\\n"); break;
		case '\r': out += QLatin1String("\\r"); break;
		case '\t': out += QLatin1String("\\t"); break;
		default:
			if (c.unicode() < 0x20) {
				out += QStringLiteral("\\u%1").arg(int(c.unicode()), 4, 16, QLatin1Char('0'));
			} else {
				out += c;
			}
		}
	}
	return out + QLatin1Char('"');
}

// The way Python's json.dump(indent=…) writes, which most tools match.
QString dump(const JsonNode &n, const QString &unit, int level)
{
	const QString in = unit.repeated(level + 1), out = unit.repeated(level);
	switch (n.kind) {
	case JsonNode::Object: {
		if (n.members.isEmpty()) {
			return QStringLiteral("{}");
		}
		QStringList parts;
		for (const auto &m : n.members) {
			parts << in + quote(m.first) + QStringLiteral(": ") + dump(*m.second, unit, level + 1);
		}
		return QStringLiteral("{\n") + parts.join(QStringLiteral(",\n")) + QLatin1Char('\n') + out + QLatin1Char('}');
	}
	case JsonNode::Array: {
		if (n.items.isEmpty()) {
			return QStringLiteral("[]");
		}
		QStringList parts;
		for (const auto &item : n.items) {
			parts << in + dump(*item, unit, level + 1);
		}
		return QStringLiteral("[\n") + parts.join(QStringLiteral(",\n")) + QLatin1Char('\n') + out + QLatin1Char(']');
	}
	case JsonNode::String:
		return quote(n.text);
	case JsonNode::Other:
		return n.text;
	}
	return {};
}

void flatten(File &f, const JsonNode &n, const QString &prefix)
{
	for (const auto &m : n.members) {
		if (f.format == Format::Arb && m.first.startsWith(QLatin1Char('@'))) {
			if (m.first == QLatin1String("@@locale") && m.second->kind == JsonNode::String) {
				f.language = m.second->text;
			}
			continue;
		}
		const QString key = prefix.isEmpty() ? m.first : prefix + KeySep + m.first;
		const JsonNode &v = *m.second;
		if (v.kind == JsonNode::Object) {
			flatten(f, v, key);
		} else if (v.kind == JsonNode::String) {
			f.keys << key;
			f.values.insert(key, v.text);
		} else if (v.kind == JsonNode::Array) {
			QStringList forms; // plural forms
			for (const auto &item : v.items) {
				forms << item->text;
			}
			f.keys << key;
			f.values.insert(key, forms.join(QStringLiteral(" | ")));
			f.readOnly.insert(key);
		}
	}
}

void setJson(JsonNode &root, const QString &key, const QString &value)
{
	JsonNode *n = &root;
	const QStringList path = key.split(KeySep);
	for (int i = 0; i < path.size(); ++i) {
		const bool last = i == path.size() - 1;
		QSharedPointer<JsonNode> child;
		for (const auto &m : n->members) {
			if (m.first == path.at(i)) {
				child = m.second;
			}
		}
		if (!child) {
			child = QSharedPointer<JsonNode>::create();
			child->kind = last ? JsonNode::String : JsonNode::Object;
			n->members.append({ path.at(i), child });
		}
		if (last) {
			child->kind = JsonNode::String;
			child->text = value;
		}
		n = child.data();
	}
}

// ---- gettext ---------------------------------------------------------------------------------

QString poUnescape(const QString &s)
{
	QString out;
	for (int i = 0; i < s.size(); ++i) {
		if (s.at(i) == QLatin1Char('\\') && i + 1 < s.size()) {
			const QChar e = s.at(++i);
			out += e == QLatin1Char('n') ? QChar(QLatin1Char('\n')) : e == QLatin1Char('t') ? QChar(QLatin1Char('\t')) : e;
		} else {
			out += s.at(i);
		}
	}
	return out;
}

QString poEscape(const QString &s)
{
	QString out = s;
	out.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\"")).replace(QLatin1Char('\n'), QLatin1String("\\n")).replace(QLatin1Char('\t'), QLatin1String("\\t"));
	return out;
}

struct PoEntry
{
	QStringList lines;
	QString context, id, str;
	bool plural = false;
};

QList<PoEntry> poEntries(const QString &text)
{
	QList<PoEntry> entries;
	PoEntry cur;
	QString field;
	auto flush = [&] {
		if (!cur.lines.isEmpty()) {
			entries << cur;
		}
		cur = PoEntry();
		field.clear();
	};
	static const QRegularExpression keyword(QStringLiteral("^(msgctxt|msgid_plural|msgid|msgstr(?:\\[(\\d+)\\])?)\\s+\"(.*)\"\\s*$"));
	static const QRegularExpression more(QStringLiteral("^\\s*\"(.*)\"\\s*$"));
	for (const QString &line : text.split(QLatin1Char('\n'))) {
		if (line.trimmed().isEmpty()) {
			flush();
			continue;
		}
		cur.lines << line;
		auto append = [&](const QString &part) {
			const QString v = poUnescape(part);
			if (field == QLatin1String("msgctxt")) {
				cur.context += v;
			} else if (field == QLatin1String("msgid")) {
				cur.id += v;
			} else if (field == QLatin1String("msgstr") || field == QLatin1String("msgstr[0]")) {
				cur.str += v;
			}
		};
		const auto k = keyword.match(line);
		if (k.hasMatch()) {
			field = k.captured(1);
			if (field.startsWith(QLatin1String("msgstr["))) {
				cur.plural = true;
			}
			append(k.captured(3));
			continue;
		}
		const auto m = more.match(line);
		if (m.hasMatch()) {
			append(m.captured(1));
		} else {
			field.clear(); // a comment
		}
	}
	flush();
	return entries;
}

QString poKey(const PoEntry &e)
{
	return e.context.isEmpty() ? e.id : e.context + CtxSep + e.id;
}

QByteArray readBytes(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

// ---- Reading ---------------------------------------------------------------------------------

File read(const QString &path)
{
	File f;
	f.path = path;
	const QString suffix = QFileInfo(path).suffix().toLower();
	f.format = suffix == QLatin1String("arb") ? Format::Arb : suffix == QLatin1String("po") ? Format::Po : suffix == QLatin1String("ts") ? Format::Ts : Format::Json;
	f.original = readBytes(path);
	const QString text = QString::fromUtf8(f.original);
	if (f.format == Format::Json || f.format == Format::Arb) {
		JsonReader r { text };
		f.json = r.value();
		if (!r.error.isEmpty() || f.json->kind != JsonNode::Object) {
			f.error = r.error.isEmpty() ? QStringLiteral("not a JSON object") : r.error;
			return f;
		}
		flatten(f, *f.json, QString());
	} else if (f.format == Format::Po) {
		for (const PoEntry &e : poEntries(text)) {
			if (e.id.isEmpty()) {
				static const QRegularExpression lang(QStringLiteral("Language:\\s*([^\\n]+)"));
				const auto m = lang.match(e.str);
				if (m.hasMatch()) {
					f.language = m.captured(1).trimmed();
				}
				continue;
			}
			const QString key = poKey(e);
			f.keys << key;
			f.values.insert(key, e.str);
			f.sources.insert(key, e.id);
			if (e.plural) {
				f.readOnly.insert(key);
			}
		}
	} else {
		QDomDocument doc;
		const auto result = doc.setContent(f.original);
		if (!result) {
			f.error = result.errorMessage;
			return f;
		}
		f.language = doc.documentElement().attribute(QStringLiteral("language"));
		for (QDomElement ctx = doc.documentElement().firstChildElement(QStringLiteral("context")); !ctx.isNull(); ctx = ctx.nextSiblingElement(QStringLiteral("context"))) {
			const QString name = ctx.firstChildElement(QStringLiteral("name")).text();
			for (QDomElement m = ctx.firstChildElement(QStringLiteral("message")); !m.isNull(); m = m.nextSiblingElement(QStringLiteral("message"))) {
				const QDomElement t = m.firstChildElement(QStringLiteral("translation"));
				if (t.attribute(QStringLiteral("type")) == QLatin1String("obsolete") || t.attribute(QStringLiteral("type")) == QLatin1String("vanished")) {
					continue;
				}
				const QString source = m.firstChildElement(QStringLiteral("source")).text();
				const QString key = name + CtxSep + source;
				if (f.values.contains(key)) {
					continue;
				}
				f.keys << key;
				f.sources.insert(key, source);
				if (m.attribute(QStringLiteral("numerus")) == QLatin1String("yes")) {
					QStringList forms;
					for (QDomElement n = t.firstChildElement(QStringLiteral("numerusform")); !n.isNull(); n = n.nextSiblingElement(QStringLiteral("numerusform"))) {
						forms << n.text();
					}
					f.values.insert(key, forms.join(QStringLiteral(" | ")).remove(QRegularExpression(QStringLiteral("^( \\| )+$"))));
					f.readOnly.insert(key);
				} else {
					f.values.insert(key, t.text());
				}
			}
		}
	}
	return f;
}

Set open(const QString &path)
{
	Set set;
	const QFileInfo info(path);
	QStringList paths;
	static const QStringList kinds { QStringLiteral("json"), QStringLiteral("arb"), QStringLiteral("po"), QStringLiteral("ts") };
	if (info.isDir()) {
		QHash<QString, QStringList> bySuffix;
		for (const QFileInfo &f : QDir(path).entryInfoList(QDir::Files)) {
			if (kinds.contains(f.suffix().toLower())) {
				bySuffix[f.suffix().toLower()] << f.filePath();
			}
		}
		// gettext's locale/<lang>/LC_MESSAGES/<domain>.po
		for (const QFileInfo &d : QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			for (const QFileInfo &f : QDir(d.filePath() + QStringLiteral("/LC_MESSAGES")).entryInfoList({ QStringLiteral("*.po") }, QDir::Files)) {
				bySuffix[QStringLiteral("po")] << f.filePath();
			}
		}
		for (auto it = bySuffix.begin(); it != bySuffix.end(); ++it) {
			if (it.value().size() > paths.size()) {
				paths = it.value();
			}
		}
	} else if (info.dir().dirName() == QLatin1String("LC_MESSAGES")) {
		QDir locales = info.dir();
		locales.cdUp();
		locales.cdUp();
		for (const QFileInfo &d : locales.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			const QString p = d.filePath() + QStringLiteral("/LC_MESSAGES/") + info.fileName();
			if (QFileInfo::exists(p)) {
				paths << p;
			}
		}
	} else {
		// Siblings with the same extension and the same name before the language ("app_ko.ts").
		const QString base = info.completeBaseName();
		const int cut = qMax(base.lastIndexOf(QLatin1Char('_')), base.lastIndexOf(QLatin1Char('-')));
		const QString prefix = cut > 0 && base.size() - cut <= 7 ? base.left(cut + 1) : QString();
		for (const QFileInfo &f : info.dir().entryInfoList({ QStringLiteral("*.") + info.suffix() }, QDir::Files)) {
			if (prefix.isEmpty() || f.completeBaseName().startsWith(prefix)) {
				paths << f.filePath();
			}
		}
	}
	if (paths.isEmpty()) {
		set.error = QStringLiteral("no translation files (.json, .arb, .po, .ts)");
		return set;
	}
	std::sort(paths.begin(), paths.end());

	// The language part of the names: what follows their shared start.
	QStringList bases;
	for (const QString &p : paths) {
		bases << QFileInfo(p).completeBaseName();
	}
	int common = 0;
	if (bases.size() > 1) {
		while (common < bases.first().size()) {
			const QChar c = bases.first().at(common);
			if (!std::all_of(bases.cbegin(), bases.cend(), [&](const QString &b) { return common < b.size() && b.at(common) == c; })) {
				break;
			}
			++common;
		}
		while (common > 0 && !QStringLiteral("_-.").contains(bases.first().at(common - 1))) {
			--common; // back to the separator
		}
	}
	for (const QString &p : paths) {
		File f = read(p);
		if (f.language.isEmpty()) {
			const QFileInfo fi(p);
			if (fi.dir().dirName() == QLatin1String("LC_MESSAGES")) {
				QDir up = fi.dir();
				up.cdUp();
				f.language = up.dirName();
			} else {
				f.language = fi.completeBaseName().mid(common);
				if (f.language.isEmpty()) {
					f.language = fi.completeBaseName();
				}
			}
		}
		set.files << f;
	}
	// JSON and ARB name their strings with keys: the English (or the fullest) file is the source.
	const Format format = set.files.first().format;
	if (format == Format::Json || format == Format::Arb) {
		for (int i = 0; i < set.files.size(); ++i) {
			const QString lang = set.files.at(i).language.toLower();
			if (lang == QLatin1String("en") || lang.startsWith(QLatin1String("en_")) || lang.startsWith(QLatin1String("en-"))) {
				set.reference = i;
			}
		}
		if (set.reference < 0) {
			for (int i = 0; i < set.files.size(); ++i) {
				if (set.reference < 0 || set.files.at(i).keys.size() > set.files.at(set.reference).keys.size()) {
					set.reference = i;
				}
			}
		}
	}
	QSet<QString> seen;
	auto addKeys = [&](const File &f) {
		for (const QString &k : f.keys) {
			if (!seen.contains(k)) {
				seen.insert(k);
				set.keys << k;
			}
		}
	};
	if (set.reference >= 0) {
		addKeys(set.files.at(set.reference));
	}
	for (const File &f : set.files) {
		addKeys(f);
	}
	return set;
}

QString Set::source(const QString &key) const
{
	if (reference >= 0) {
		return files.at(reference).values.value(key);
	}
	for (const File &f : files) {
		if (f.sources.contains(key)) {
			return f.sources.value(key);
		}
	}
	return QString(key).section(CtxSep, -1);
}

bool missing(const File &file, const QString &key)
{
	return file.values.value(key).trimmed().isEmpty();
}

// ---- Writing ---------------------------------------------------------------------------------

QByteArray write(const File &f)
{
	const QString text = QString::fromUtf8(f.original);
	if (f.format == Format::Json || f.format == Format::Arb) {
		JsonNode root = *f.json; // children are shared: edits land in f.json too, which only ever gets the same values
		for (const QString &key : f.changed) {
			setJson(root, key, f.values.value(key));
		}
		static const QRegularExpression firstIndent(QStringLiteral("\\n([ \\t]+)\\S"));
		const auto m = firstIndent.match(text);
		const QString unit = m.hasMatch() ? m.captured(1) : QStringLiteral("  ");
		return (dump(root, unit, 0) + (text.endsWith(QLatin1Char('\n')) || text.isEmpty() ? QStringLiteral("\n") : QString())).toUtf8();
	}
	if (f.format == Format::Po) {
		QStringList out;
		const QList<PoEntry> entries = poEntries(text);
		for (const PoEntry &e : entries) {
			const QString key = poKey(e);
			if (!e.id.isEmpty() && f.changed.contains(key) && !e.plural) {
				QStringList lines;
				bool inStr = false;
				for (const QString &l : e.lines) {
					if (l.startsWith(QLatin1String("msgstr"))) {
						inStr = true;
						lines << QStringLiteral("msgstr \"%1\"").arg(poEscape(f.values.value(key)));
						continue;
					}
					if (inStr && l.trimmed().startsWith(QLatin1Char('"'))) {
						continue;
					}
					inStr = false;
					if (l.startsWith(QLatin1String("#,"))) {
						QString flags = l;
						flags.remove(QRegularExpression(QStringLiteral(",\\s*fuzzy")));
						if (flags.trimmed() == QLatin1String("#,")) {
							continue;
						}
						lines << flags;
						continue;
					}
					lines << l;
				}
				out << lines.join(QLatin1Char('\n'));
			} else {
				out << e.lines.join(QLatin1Char('\n'));
			}
		}
		return (out.join(QStringLiteral("\n\n")) + QLatin1Char('\n')).toUtf8();
	}
	QDomDocument doc;
	if (!doc.setContent(f.original)) {
		return f.original;
	}
	for (QDomElement ctx = doc.documentElement().firstChildElement(QStringLiteral("context")); !ctx.isNull(); ctx = ctx.nextSiblingElement(QStringLiteral("context"))) {
		const QString name = ctx.firstChildElement(QStringLiteral("name")).text();
		for (QDomElement m = ctx.firstChildElement(QStringLiteral("message")); !m.isNull(); m = m.nextSiblingElement(QStringLiteral("message"))) {
			const QString key = name + CtxSep + m.firstChildElement(QStringLiteral("source")).text();
			if (!f.changed.contains(key) || f.readOnly.contains(key)) {
				continue;
			}
			QDomElement t = m.firstChildElement(QStringLiteral("translation"));
			while (t.hasChildNodes()) {
				t.removeChild(t.firstChild());
			}
			t.appendChild(doc.createTextNode(f.values.value(key)));
			if (!f.values.value(key).isEmpty() && t.attribute(QStringLiteral("type")) == QLatin1String("unfinished")) {
				t.removeAttribute(QStringLiteral("type"));
			}
		}
	}
	return doc.toByteArray(4);
}

bool save(File &f, QString *error)
{
	if (f.changed.isEmpty()) {
		return true;
	}
	const QByteArray bytes = write(f);
	QSaveFile out(f.path);
	if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
		*error = out.errorString();
		return false;
	}
	f.original = bytes;
	if (f.format == Format::Json || f.format == Format::Arb) {
		for (const QString &key : f.changed) {
			setJson(*f.json, key, f.values.value(key));
		}
	}
	f.changed.clear();
	return true;
}

} // namespace Translations
