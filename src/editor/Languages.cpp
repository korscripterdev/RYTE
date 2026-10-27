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

	// Extension languages: by lower-case file extension / file name, and by id.
	QHash<QString, QString> extensionByFileExt;
	QHash<QString, QString> extensionByFileName;
	QHash<QString, ExtensionLanguage> extensionLanguages;
	QHash<QString, LanguageDef *> extensionDefs; // languages that exist only through extensions

	void applyExtension(LanguageDef &l, const ExtensionLanguage &e)
	{
		for (const QString &ext : e.extensions) {
			if (!l.extensions.contains(ext)) {
				l.extensions << ext;
			}
		}
		if (!e.lineComments.isEmpty()) {
			l.lineComments = e.lineComments;
		}
		if (!e.blockCommentStart.isEmpty()) {
			l.blockCommentStart = e.blockCommentStart;
			l.blockCommentEnd = e.blockCommentEnd;
		}
		if (!e.autoClosePairs.isEmpty()) {
			l.autoClosePairs = e.autoClosePairs;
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
		if (extensionLanguages.contains(l.id)) {
			applyExtension(l, extensionLanguages.value(l.id));
		}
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
	Registry &r = registry();
	if (!r.extensionLanguages.isEmpty()) {
		const QFileInfo info(filePath);
		QString id = r.extensionByFileName.value(info.fileName().toLower());
		if (id.isEmpty()) {
			id = r.extensionByFileExt.value(info.suffix().toLower());
		}
		if (id.isEmpty() && !info.completeSuffix().isEmpty()) {
			id = r.extensionByFileExt.value(info.completeSuffix().toLower());
		}
		if (!id.isEmpty()) {
			const LanguageDef &l = byId(id);
			if (&l != &plainText()) {
				return l;
			}
		}
	}
	const KSyntaxHighlighting::Definition def = repository().definitionForFileName(QFileInfo(filePath).fileName());
	if (!def.isValid()) {
		return plainText();
	}
	return *registry().build(def);
}

QString iconColorKeyForFile(const QString &filePath)
{
	static QHash<QString, QString> byFileName;
	const QString name = QFileInfo(filePath).fileName();
	const auto it = byFileName.constFind(name);
	if (it != byFileName.constEnd()) {
		return *it;
	}
	const KSyntaxHighlighting::Definition def = repository().definitionForFileName(name);
	const QString key = def.isValid()
		? config().value(QStringLiteral("languages")).toObject().value(def.name()).toObject().value(QStringLiteral("icon")).toString()
		: QString();
	byFileName.insert(name, key);
	return key;
}

const LanguageDef &byId(const QString &idOrName)
{
	if (idOrName.isEmpty() || idOrName == plainText().id) {
		return plainText();
	}
	Registry &r = registry();
	if (LanguageDef *l = r.extensionDefs.value(idOrName)) {
		return *l;
	}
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
	for (const LanguageDef *l : std::as_const(registry().extensionDefs)) {
		out << l;
	}
	std::sort(out.begin(), out.end(), [](const LanguageDef *a, const LanguageDef *b) { return a->name.localeAwareCompare(b->name) < 0; });
	return out;
}

void setExtensionLanguages(const QList<ExtensionLanguage> &languages)
{
	Registry &r = registry();
	r.extensionByFileExt.clear();
	r.extensionByFileName.clear();
	r.extensionLanguages.clear();
	r.extensionDefs.clear(); // the LanguageDefs stay in storage: open editors may still use them
	for (const ExtensionLanguage &e : languages) {
		if (e.id.isEmpty()) {
			continue;
		}
		ExtensionLanguage merged = r.extensionLanguages.value(e.id);
		merged.id = e.id;
		if (!e.name.isEmpty()) {
			merged.name = e.name;
		}
		merged.extensions += e.extensions;
		merged.filenames += e.filenames;
		if (!e.lineComments.isEmpty()) {
			merged.lineComments = e.lineComments;
		}
		if (!e.blockCommentStart.isEmpty()) {
			merged.blockCommentStart = e.blockCommentStart;
			merged.blockCommentEnd = e.blockCommentEnd;
		}
		if (!e.autoClosePairs.isEmpty()) {
			merged.autoClosePairs = e.autoClosePairs;
		}
		if (!e.definitionName.isEmpty()) {
			merged.definitionName = e.definitionName;
		}
		if (!e.textMateScope.isEmpty()) {
			merged.textMateScope = e.textMateScope;
		}
		r.extensionLanguages.insert(e.id, merged);
		for (const QString &ext : e.extensions) {
			r.extensionByFileExt.insert(ext.toLower(), e.id);
		}
		for (const QString &name : e.filenames) {
			r.extensionByFileName.insert(name.toLower(), e.id);
		}
	}
	for (const ExtensionLanguage &e : std::as_const(r.extensionLanguages)) {
		// A grammar from the extension, or a language RYTE already knows by this id.
		KSyntaxHighlighting::Definition def;
		if (!e.definitionName.isEmpty()) {
			def = repository().definitionForName(e.definitionName);
		}
		if (!def.isValid()) {
			const QString name = r.idToDefinition.value(e.id, e.id);
			def = repository().definitionForName(name);
		}
		if (def.isValid()) {
			LanguageDef *l = r.build(def);
			if (l->id != e.id) {
				r.extensionDefs.insert(e.id, l);
			}
			r.applyExtension(*l, e);
			continue;
		}
		LanguageDef &l = r.storage.emplace_back();
		l.id = e.id;
		l.name = e.name.isEmpty() ? e.id : e.name;
		l.section = QCoreApplication::translate("Languages", "Extensions");
		l.autoClosePairs = r.plain.autoClosePairs;
		l.textMateScope = e.textMateScope; // highlighted by its TextMate grammar
		r.applyExtension(l, e);
		r.extensionDefs.insert(e.id, &l);
	}
}

void addSyntaxFolder(const QString &folder)
{
	if (!repository().customSearchPaths().contains(folder)) {
		repository().addCustomSearchPath(folder);
	}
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
