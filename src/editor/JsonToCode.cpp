#include "editor/JsonToCode.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <memory>

namespace JsonToCode {

namespace {

enum class Base { Unknown, String, Int, Double, Bool, Object, Array };

struct Kind
{
	Base base = Base::Unknown;
	QString type;               // Object: the type name
	std::shared_ptr<Kind> item; // Array: the element kind
};

struct Field
{
	QString key;
	Kind kind;
	bool optional = false; // missing in some array items, or null
};

struct Type
{
	QString name;
	QList<Field> fields;
};

const QStringList kLanguages = { QStringLiteral("typescript"), QStringLiteral("typescriptreact"), QStringLiteral("javascript"), QStringLiteral("python"),
	QStringLiteral("go"), QStringLiteral("rust"), QStringLiteral("csharp"), QStringLiteral("java"), QStringLiteral("kotlin"), QStringLiteral("cpp"),
	QStringLiteral("swift") };

QStringList words(const QString &key)
{
	static const QRegularExpression split(QStringLiteral("[^A-Za-z0-9]+|(?<=[a-z0-9])(?=[A-Z])"));
	QStringList parts = key.split(split, Qt::SkipEmptyParts);
	if (parts.isEmpty()) {
		parts << QStringLiteral("field");
	}
	return parts;
}

QString pascal(const QString &key)
{
	QString out;
	for (const QString &w : words(key)) {
		out += w.left(1).toUpper() + w.mid(1);
	}
	if (out.at(0).isDigit()) {
		out.prepend(QLatin1Char('_'));
	}
	return out;
}

QString camel(const QString &key)
{
	QString p = pascal(key);
	return p.left(1).toLower() + p.mid(1);
}

QString snake(const QString &key)
{
	QStringList parts = words(key);
	for (QString &w : parts) {
		w = w.toLower();
	}
	QString out = parts.join(QLatin1Char('_'));
	return out.at(0).isDigit() ? QLatin1Char('_') + out : out;
}

bool isIdentifier(const QString &key)
{
	static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
	return re.match(key).hasMatch();
}

class Builder
{
public:
	QList<Type> types;

	Kind kindOf(const QJsonValue &value, const QString &key)
	{
		Kind k;
		switch (value.type()) {
		case QJsonValue::String:
			k.base = Base::String;
			break;
		case QJsonValue::Bool:
			k.base = Base::Bool;
			break;
		case QJsonValue::Double: {
			const double d = value.toDouble();
			k.base = d == double(qint64(d)) && !QString::number(d).contains(QLatin1Char('.')) ? Base::Int : Base::Double;
			break;
		}
		case QJsonValue::Object:
			k.base = Base::Object;
			k.type = addType(key, { value.toObject() });
			break;
		case QJsonValue::Array: {
			k.base = Base::Array;
			const QJsonArray array = value.toArray();
			QList<QJsonObject> objects;
			Kind item;
			for (const QJsonValue &v : array) {
				if (v.isObject()) {
					objects << v.toObject();
				} else if (!v.isNull()) {
					const Kind e = kindOf(v, key);
					// Ints and doubles mixed: doubles.
					item = item.base == Base::Unknown || (item.base == Base::Int && e.base == Base::Double) ? e : item;
				}
			}
			if (!objects.isEmpty()) {
				item.base = Base::Object;
				item.type = addType(singular(key), objects);
			}
			k.item = std::make_shared<Kind>(item);
			break;
		}
		default:
			break;
		}
		return k;
	}

	// One type for all sample objects: keys missing from some become optional.
	QString addType(const QString &key, const QList<QJsonObject> &objects)
	{
		QString name = pascal(key);
		for (int n = 2; std::any_of(types.begin(), types.end(), [&](const Type &t) { return t.name == name; }); ++n) {
			name = pascal(key) + QString::number(n);
		}
		const int index = int(types.size());
		types << Type { name, {} };
		QStringList keys;
		for (const QJsonObject &o : objects) {
			for (const QString &k : o.keys()) {
				if (!keys.contains(k)) {
					keys << k;
				}
			}
		}
		QList<Field> fields;
		for (const QString &k : std::as_const(keys)) {
			Field f;
			f.key = k;
			QList<QJsonObject> nested;
			for (const QJsonObject &o : objects) {
				const QJsonValue v = o.value(k);
				if (!o.contains(k) || v.isNull()) {
					f.optional = true;
				} else if (v.isObject()) {
					nested << v.toObject();
				} else if (f.kind.base == Base::Unknown || (f.kind.base == Base::Int && v.isDouble())) {
					f.kind = kindOf(v, k);
				}
			}
			if (!nested.isEmpty()) {
				f.kind.base = Base::Object;
				f.kind.type = addType(k, nested);
			}
			fields << f;
		}
		types[index].fields = fields;
		return name;
	}

private:
	static QString singular(const QString &key)
	{
		if (key.endsWith(QLatin1String("ies"))) {
			return key.chopped(3) + QLatin1Char('y');
		}
		if (key.endsWith(QLatin1Char('s')) && !key.endsWith(QLatin1String("ss"))) {
			return key.chopped(1);
		}
		return key + QStringLiteral("Item");
	}
};

// Scalar type names: string, integer, floating point, boolean, unknown.
struct Scalars
{
	const char *language;
	const char *names[5];
};

const Scalars kScalars[] = {
	{ "typescript", { "string", "number", "number", "boolean", "unknown" } },
	{ "python", { "str", "int", "float", "bool", "Any" } },
	{ "go", { "string", "int64", "float64", "bool", "any" } },
	{ "rust", { "String", "i64", "f64", "bool", "serde_json::Value" } },
	{ "csharp", { "string", "long", "double", "bool", "object" } },
	{ "java", { "String", "long", "double", "boolean", "Object" } },
	{ "kotlin", { "String", "Long", "Double", "Boolean", "Any" } },
	{ "swift", { "String", "Int", "Double", "Bool", "String" } },
	{ "cpp", { "std::string", "int64_t", "double", "bool", "std::any" } },
};

QString scalar(const QString &lang, int which)
{
	const QString key = lang.startsWith(QLatin1String("typescript")) || lang == QLatin1String("javascript") ? QStringLiteral("typescript") : lang;
	for (const Scalars &s : kScalars) {
		if (key == QLatin1String(s.language)) {
			return QString::fromLatin1(s.names[which]);
		}
	}
	return QStringLiteral("string");
}

QString typeName(const Kind &k, const QString &lang)
{
	switch (k.base) {
	case Base::String:
		return scalar(lang, 0);
	case Base::Int:
		return scalar(lang, 1);
	case Base::Double:
		return scalar(lang, 2);
	case Base::Bool:
		return scalar(lang, 3);
	case Base::Object:
		return k.type;
	case Base::Array: {
		const QString item = k.item ? typeName(*k.item, lang) : scalar(lang, 4);
		if (lang.startsWith(QLatin1String("typescript")) || lang == QLatin1String("javascript")) {
			return item + QStringLiteral("[]");
		}
		if (lang == QLatin1String("python")) {
			return QStringLiteral("list[%1]").arg(item);
		}
		if (lang == QLatin1String("go")) {
			return QStringLiteral("[]") + item;
		}
		if (lang == QLatin1String("rust")) {
			return QStringLiteral("Vec<%1>").arg(item);
		}
		if (lang == QLatin1String("cpp")) {
			return QStringLiteral("std::vector<%1>").arg(item);
		}
		if (lang == QLatin1String("swift")) {
			return QStringLiteral("[%1]").arg(item);
		}
		if (lang == QLatin1String("java")) {
			QString boxed = item;
			boxed.replace(QLatin1String("long"), QLatin1String("Long")).replace(QLatin1String("double"), QLatin1String("Double")).replace(QLatin1String("boolean"), QLatin1String("Boolean"));
			return QStringLiteral("List<%1>").arg(boxed);
		}
		return QStringLiteral("List<%1>").arg(item);
	}
	case Base::Unknown:
		break;
	}
	return scalar(lang, 4);
}

QString render(const QList<Type> &types, const QString &lang)
{
	QStringList out;
	// Nested types first, so every type is declared before it is used.
	for (int i = int(types.size()) - 1; i >= 0; --i) {
		const Type &t = types.at(i);
		QStringList lines;
		if (lang.startsWith(QLatin1String("typescript")) || lang == QLatin1String("javascript")) {
			lines << QStringLiteral("export interface %1 {").arg(t.name);
			for (const Field &f : t.fields) {
				const QString key = isIdentifier(f.key) ? f.key : QStringLiteral("\"%1\"").arg(f.key);
				lines << QStringLiteral("\t%1%2: %3;").arg(key, f.optional ? QStringLiteral("?") : QString(), typeName(f.kind, lang));
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("python")) {
			lines << QStringLiteral("@dataclass") << QStringLiteral("class %1:").arg(t.name);
			QList<Field> ordered;
			for (const Field &f : t.fields) {
				if (!f.optional) {
					ordered << f;
				}
			}
			for (const Field &f : t.fields) {
				if (f.optional) {
					ordered << f;
				}
			}
			for (const Field &f : std::as_const(ordered)) {
				const QString type = typeName(f.kind, lang);
				lines << (f.optional ? QStringLiteral("\t%1: Optional[%2] = None").arg(snake(f.key), type) : QStringLiteral("\t%1: %2").arg(snake(f.key), type));
			}
			if (t.fields.isEmpty()) {
				lines << QStringLiteral("\tpass");
			}
		} else if (lang == QLatin1String("go")) {
			lines << QStringLiteral("type %1 struct {").arg(t.name);
			for (const Field &f : t.fields) {
				const QString type = (f.optional && f.kind.base != Base::Array && f.kind.base != Base::Unknown ? QStringLiteral("*") : QString()) + typeName(f.kind, lang);
				lines << QStringLiteral("\t%1 %2 `json:\"%3%4\"`").arg(pascal(f.key), type, f.key, f.optional ? QStringLiteral(",omitempty") : QString());
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("rust")) {
			lines << QStringLiteral("#[derive(Debug, Clone, Serialize, Deserialize)]") << QStringLiteral("pub struct %1 {").arg(t.name);
			for (const Field &f : t.fields) {
				if (snake(f.key) != f.key) {
					lines << QStringLiteral("\t#[serde(rename = \"%1\")]").arg(f.key);
				}
				const QString type = typeName(f.kind, lang);
				lines << QStringLiteral("\tpub %1: %2,").arg(snake(f.key), f.optional ? QStringLiteral("Option<%1>").arg(type) : type);
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("csharp")) {
			lines << QStringLiteral("public class %1").arg(t.name) << QStringLiteral("{");
			for (const Field &f : t.fields) {
				if (pascal(f.key) != f.key) {
					lines << QStringLiteral("\t[JsonPropertyName(\"%1\")]").arg(f.key);
				}
				lines << QStringLiteral("\tpublic %1%2 %3 { get; set; }").arg(typeName(f.kind, lang), f.optional ? QStringLiteral("?") : QString(), pascal(f.key));
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("java")) {
			lines << QStringLiteral("public class %1 {").arg(t.name);
			for (const Field &f : t.fields) {
				QString type = typeName(f.kind, lang);
				if (f.optional) {
					type.replace(QLatin1String("long"), QLatin1String("Long")).replace(QLatin1String("double"), QLatin1String("Double")).replace(QLatin1String("boolean"), QLatin1String("Boolean"));
				}
				lines << QStringLiteral("\tpublic %1 %2;").arg(type, camel(f.key));
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("kotlin")) {
			lines << QStringLiteral("data class %1(").arg(t.name);
			for (const Field &f : t.fields) {
				lines << QStringLiteral("\tval %1: %2%3,").arg(camel(f.key), typeName(f.kind, lang), f.optional ? QStringLiteral("? = null") : QString());
			}
			lines << QStringLiteral(")");
		} else if (lang == QLatin1String("swift")) {
			lines << QStringLiteral("struct %1: Codable {").arg(t.name);
			for (const Field &f : t.fields) {
				lines << QStringLiteral("\tlet %1: %2%3").arg(camel(f.key), typeName(f.kind, lang), f.optional ? QStringLiteral("?") : QString());
			}
			lines << QStringLiteral("}");
		} else if (lang == QLatin1String("cpp")) {
			lines << QStringLiteral("struct %1 {").arg(t.name);
			for (const Field &f : t.fields) {
				const QString type = typeName(f.kind, lang);
				lines << QStringLiteral("\t%1 %2;").arg(f.optional ? QStringLiteral("std::optional<%1>").arg(type) : type, snake(f.key));
			}
			lines << QStringLiteral("};");
		}
		out << lines.join(QLatin1Char('\n'));
	}
	QString code = out.join(QStringLiteral("\n\n"));
	if (lang == QLatin1String("python")) {
		code.prepend(QStringLiteral("from dataclasses import dataclass\nfrom typing import Any, Optional\n\n"));
		code.replace(QStringLiteral("\n\n@dataclass"), QStringLiteral("\n\n\n@dataclass"));
	} else if (lang == QLatin1String("rust")) {
		code.prepend(QStringLiteral("use serde::{Deserialize, Serialize};\n\n"));
	} else if (lang == QLatin1String("cpp")) {
		code.prepend(QStringLiteral("#include <any>\n#include <cstdint>\n#include <optional>\n#include <string>\n#include <vector>\n\n"));
	}
	return code + QLatin1Char('\n');
}

} // namespace

bool supports(const QString &languageId)
{
	return kLanguages.contains(languageId);
}

bool looksLikeJson(const QString &text)
{
	const QString t = text.trimmed();
	if (!(t.startsWith(QLatin1Char('{')) || t.startsWith(QLatin1Char('['))) || t.size() > 2 * 1024 * 1024) {
		return false;
	}
	QJsonParseError error;
	const QJsonDocument doc = QJsonDocument::fromJson(t.toUtf8(), &error);
	if (error.error != QJsonParseError::NoError) {
		return false;
	}
	if (doc.isObject()) {
		return !doc.object().isEmpty();
	}
	const QJsonArray array = doc.array();
	return !array.isEmpty() && array.first().isObject();
}

QString convert(const QString &text, const QString &languageId, const QString &rootName)
{
	if (!supports(languageId) || !looksLikeJson(text)) {
		return {};
	}
	const QJsonDocument doc = QJsonDocument::fromJson(text.trimmed().toUtf8());
	Builder builder;
	if (doc.isObject()) {
		builder.addType(rootName, { doc.object() });
	} else {
		QList<QJsonObject> objects;
		for (const QJsonValue &v : doc.array()) {
			if (v.isObject()) {
				objects << v.toObject();
			}
		}
		builder.addType(rootName, objects);
	}
	return render(builder.types, languageId);
}

} // namespace JsonToCode
