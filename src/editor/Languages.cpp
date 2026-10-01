#include "editor/Languages.h"

#include "definition.h"
#include "repository.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <deque>

namespace Languages {
namespace {

QJsonObject &config()
{
	static QJsonObject cfg = [] {
		QFile f(QStringLiteral(":/languages/languages.json"));
		if (!f.open(QIODevice::ReadOnly)) {
			return QJsonObject();
		}
		return QJsonDocument::fromJson(f.readAll()).object();
	}();
	return cfg;
}

QString slug(const QString &name)
{
	QString out;
	for (const QChar c : name.toLower()) {
		if (c.isLetterOrNumber()) {
			out += c;
		} else if (c == QLatin1Char('+')) {
			out += QStringLiteral("p");
		} else if (c == QLatin1Char('#')) {
			out += QStringLiteral("sharp");
		} else if (!out.endsWith(QLatin1Char('-'))) {
			out += QLatin1Char('-');
		}
	}
	while (out.endsWith(QLatin1Char('-'))) {
		out.chop(1);
	}
	return out.isEmpty() ? QStringLiteral("language") : out;
}

} // namespace

int symbolKindForWord(const QString &word)
{
	static const QHash<QString, int> kinds = {
		{ "file", 1 }, { "module", 2 }, { "namespace", 3 }, { "package", 4 }, { "class", 5 }, { "method", 6 },
		{ "property", 7 }, { "field", 8 }, { "constructor", 9 }, { "enum", 10 }, { "interface", 11 }, { "function", 12 },
		{ "variable", 13 }, { "constant", 14 }, { "string", 15 }, { "struct", 23 }, { "event", 24 }, { "operator", 25 },
		// Source keywords that name a kind.
		{ "union", 23 }, { "record", 23 }, { "trait", 11 }, { "protocol", 11 }, { "impl", 5 }, { "object", 5 },
		{ "extension", 5 }, { "type", 5 }, { "fun", 12 }, { "func", 12 }, { "fn", 12 }, { "def", 12 }, { "sub", 12 },
		{ "proc", 12 }, { "procedure", 12 }, { "macro", 12 }, { "project", 2 }, { "add_executable", 5 }, { "add_library", 5 },
	};
	const QString key = word.simplified().section(QLatin1Char(' '), 0, 0).toLower();
	return kinds.value(key, 12);
}

namespace {

QList<OutlineRule> parseOutline(const QJsonArray &array)
{
	QList<OutlineRule> rules;
	for (const QJsonValue &v : array) {
		const QJsonObject o = v.toObject();
		OutlineRule r;
		QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
		if (o.value(QStringLiteral("caseInsensitive")).toBool()) {
			options |= QRegularExpression::CaseInsensitiveOption;
		}
		r.pattern = QRegularExpression(o.value(QStringLiteral("pattern")).toString(), options);
		r.nameGroup = o.value(QStringLiteral("name")).toInt(1);
		const QJsonValue kind = o.value(QStringLiteral("kind"));
		if (kind.isDouble()) {
			r.kindGroup = kind.toInt();
		} else {
			r.kind = symbolKindForWord(kind.toString(QStringLiteral("function")));
		}
		if (r.pattern.isValid()) {
			rules << r;
		}
	}
	return rules;
}

QStringList toStringList(const QJsonValue &v)
{
	QStringList out;
	for (const QJsonValue &item : v.toArray()) {
		out << item.toString();
	}
	return out;
}

struct Registry {
	std::deque<LanguageDef> storage;
	QHash<QString, LanguageDef *> byDefinition;
	QHash<QString, QString> idToDefinition;
	LanguageDef plain;

	Registry()
	{
		plain.id = QStringLiteral("plaintext");
		plain.name = QCoreApplication::translate("Languages", "Plain Text");
		plain.autoClosePairs = toStringList(config().value(QStringLiteral("defaults")).toObject().value(QStringLiteral("autoClose")));
		const QJsonObject langs = config().value(QStringLiteral("languages")).toObject();
		for (auto it = langs.constBegin(); it != langs.constEnd(); ++it) {
			const QString id = it.value().toObject().value(QStringLiteral("id")).toString();
			if (!id.isEmpty()) {
				idToDefinition.insert(id, it.key());
			}
		}
	}

	LanguageDef *build(const KSyntaxHighlighting::Definition &def)
	{
		if (auto *existing = byDefinition.value(def.name())) {
			return existing;
		}
		const QJsonObject defaults = config().value(QStringLiteral("defaults")).toObject();
		const QJsonObject cfg = config().value(QStringLiteral("languages")).toObject().value(def.name()).toObject();

		LanguageDef &l = storage.emplace_back();
		l.definitionName = def.name();
		l.name = def.translatedName();
		l.section = def.translatedSection();
		l.id = cfg.value(QStringLiteral("id")).toString(slug(def.name()));
		l.server = cfg.value(QStringLiteral("server")).toString();
		l.iconColorKey = cfg.value(QStringLiteral("icon")).toString();
		for (const QString &ext : def.extensions()) {
			QString e = ext;
			if (e.startsWith(QLatin1String("*."))) {
				e = e.mid(2);
			}
			l.extensions << e;
		}
		const QString line = def.singleLineCommentMarker();
		if (!line.isEmpty()) {
			l.lineComments << line;
		}
		const auto block = def.multiLineCommentMarker();
		l.blockCommentStart = block.first;
		l.blockCommentEnd = block.second;
		l.indentationFolding = def.indentationBasedFoldingEnabled();
		l.autoClosePairs = toStringList(cfg.contains(QStringLiteral("autoClose")) ? cfg.value(QStringLiteral("autoClose")) : defaults.value(QStringLiteral("autoClose")));
		l.indentAfter = toStringList(cfg.value(QStringLiteral("indentAfter")));
		l.markup = cfg.value(QStringLiteral("markup")).toBool();
		l.outline = parseOutline(cfg.contains(QStringLiteral("outline")) ? cfg.value(QStringLiteral("outline")).toArray()
																		 : defaults.value(QStringLiteral("outline")).toArray());
		for (const QJsonValue &v : cfg.value(QStringLiteral("run")).toArray()) {
			const QJsonObject o = v.toObject();
			l.run << RunRule { o.value(QStringLiteral("requires")).toString(), o.value(QStringLiteral("platform")).toString(),
				o.value(QStringLiteral("extension")).toString(), o.value(QStringLiteral("command")).toString() };
		}
		l.debug = cfg.value(QStringLiteral("debug")).toObject();
		byDefinition.insert(def.name(), &l);
		idToDefinition.insert(l.id, def.name());
		return &l;
	}
};

Registry &registry()
{
	static Registry r;
	return r;
}

QStringList fileTypeList(const char *key)
{
	return toStringList(config().value(QStringLiteral("fileTypes")).toObject().value(QString::fromLatin1(key)));
}

} // namespace

KSyntaxHighlighting::Repository &repository()
{
	static KSyntaxHighlighting::Repository repo;
	return repo;
}

const LanguageDef &plainText()
{
	return registry().plain;
}

const LanguageDef &forFile(const QString &filePath)
{
	const KSyntaxHighlighting::Definition def = repository().definitionForFileName(QFileInfo(filePath).fileName());
	if (!def.isValid()) {
		return plainText();
	}
	return *registry().build(def);
}

const LanguageDef &byId(const QString &idOrName)
{
	if (idOrName.isEmpty() || idOrName == plainText().id) {
		return plainText();
	}
	Registry &r = registry();
	QString name = r.idToDefinition.value(idOrName, idOrName);
	KSyntaxHighlighting::Definition def = repository().definitionForName(name);
	if (!def.isValid()) {
		// Fall back to matching the generated slug.
		for (const KSyntaxHighlighting::Definition &d : repository().definitions()) {
			if (slug(d.name()) == idOrName) {
				def = d;
				break;
			}
		}
	}
	return def.isValid() ? *r.build(def) : plainText();
}

QList<const LanguageDef *> all()
{
	QList<const LanguageDef *> out;
	for (const KSyntaxHighlighting::Definition &d : repository().definitions()) {
		if (!d.isHidden() && d.isValid()) {
			out << registry().build(d);
		}
	}
	std::sort(out.begin(), out.end(), [](const LanguageDef *a, const LanguageDef *b) { return a->name.localeAwareCompare(b->name) < 0; });
	return out;
}

int count()
{
	int n = 0;
	for (const KSyntaxHighlighting::Definition &d : repository().definitions()) {
		n += !d.isHidden() && d.isValid();
	}
	return n;
}

const QSet<QString> &keywords(const LanguageDef &language)
{
	// Loaded on first use: it requires parsing the whole syntax definition.
	auto &l = const_cast<LanguageDef &>(language);
	if (!l.keywordsLoaded && !l.definitionName.isEmpty()) {
		l.keywordsLoaded = true;
		const KSyntaxHighlighting::Definition def = repository().definitionForName(l.definitionName);
		for (const QString &list : def.keywordLists()) {
			for (const QString &word : def.keywordList(list)) {
				if (!word.isEmpty() && !word.contains(QLatin1Char(' ')) && word.size() < 40) {
					l.keywords.insert(word);
				}
			}
		}
	}
	return language.keywords;
}

bool isFontFile(const QString &filePath)
{
	static const QStringList exts = fileTypeList("fonts");
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

bool isImageFile(const QString &filePath)
{
	// Configured list plus whatever the installed Qt image plugins can read (icns, tiff, tga…).
	static const QStringList exts = [] {
		QStringList list = fileTypeList("images");
		for (const QByteArray &format : QImageReader::supportedImageFormats()) {
			const QString f = QString::fromLatin1(format).toLower();
			if (!list.contains(f) && f != QLatin1String("svg") && f != QLatin1String("svgz") && f != QLatin1String("pdf")) {
				list << f;
			}
		}
		return list;
	}();
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

bool isAudioFile(const QString &filePath)
{
	static const QStringList exts = fileTypeList("audio");
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

bool isVideoFile(const QString &filePath)
{
	static const QStringList exts = fileTypeList("video");
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

bool looksBinary(const QString &filePath)
{
	QFile f(filePath);
	if (!f.open(QIODevice::ReadOnly)) {
		return false;
	}
	const QByteArray head = f.read(8192);
	if (head.isEmpty()) {
		return false;
	}
	// UTF-16 text with a BOM is text even though it contains NUL bytes.
	if (head.startsWith("\xFF\xFE") || head.startsWith("\xFE\xFF")) {
		return false;
	}
	if (head.contains('\0')) {
		return true;
	}
	int control = 0;
	for (const char c : head) {
		const uchar u = uchar(c);
		if (u < 0x20 && u != '\n' && u != '\r' && u != '\t' && u != '\f' && u != 0x1b) {
			++control;
		}
	}
	return control * 100 / head.size() > 10;
}

}

QChar LanguageDef::closingFor(QChar open) const
{
	for (const QString &pair : autoClosePairs) {
		if (pair.size() == 2 && pair.at(0) == open) {
			return pair.at(1);
		}
	}
	return {};
}

bool LanguageDef::autoCloses(QChar ch) const
{
	return !closingFor(ch).isNull();
}
