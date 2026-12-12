#include "http/ApiSpec.h"

#include "core/Yaml.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QUrlQuery>
#include <cmath>
#include <limits>

namespace ApiSpec {

namespace {

QJsonValue resolve(const QJsonValue &v, const QJsonObject &root)
{
	QJsonValue cur = v;
	for (int guard = 0; guard < 16 && cur.isObject() && cur.toObject().contains(QLatin1String("$ref")); ++guard) {
		const QString ref = cur.toObject().value(QLatin1String("$ref")).toString();
		if (!ref.startsWith(QLatin1String("#/"))) {
			return QJsonValue();
		}
		QJsonValue node = root;
		for (const QString &part : ref.mid(2).split(QLatin1Char('/'))) {
			node = node.toObject().value(QString(part).replace(QLatin1String("~1"), QLatin1String("/")).replace(QLatin1String("~0"), QLatin1String("~")));
		}
		cur = node;
	}
	return cur;
}

QByteArray toJson(const QJsonValue &v)
{
	if (v.isUndefined() || v.isNull()) {
		return {};
	}
	if (v.isObject()) {
		return QJsonDocument(v.toObject()).toJson(QJsonDocument::Indented);
	}
	if (v.isArray()) {
		return QJsonDocument(v.toArray()).toJson(QJsonDocument::Indented);
	}
	// A bare value: wrap and cut the brackets off.
	const QByteArray a = QJsonDocument(QJsonArray { v }).toJson(QJsonDocument::Compact);
	return a.mid(1, a.size() - 2);
}

// The example of a media-type object: example, the first of examples, else one from the schema.
QJsonValue mediaExample(const QJsonObject &media, const QJsonObject &root)
{
	if (media.contains(QLatin1String("example"))) {
		return media.value(QLatin1String("example"));
	}
	const QJsonObject examples = media.value(QLatin1String("examples")).toObject();
	if (!examples.isEmpty()) {
		const QJsonObject first = resolve(examples.begin().value(), root).toObject();
		if (first.contains(QLatin1String("value"))) {
			return first.value(QLatin1String("value"));
		}
	}
	return example(media.value(QLatin1String("schema")), root);
}

QJsonObject jsonContent(const QJsonObject &content)
{
	for (auto it = content.begin(); it != content.end(); ++it) {
		if (it.key().contains(QLatin1String("json"))) {
			return it.value().toObject();
		}
	}
	return content.isEmpty() ? QJsonObject() : content.begin().value().toObject();
}

QString scalarText(const QJsonValue &v)
{
	if (v.isString()) {
		return v.toString();
	}
	if (v.isDouble()) {
		return QString::number(v.toDouble());
	}
	if (v.isBool()) {
		return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	}
	return {};
}

} // namespace

QJsonValue example(const QJsonValue &schemaValue, const QJsonObject &root, int depth)
{
	const QJsonObject s = resolve(schemaValue, root).toObject();
	if (s.isEmpty() || depth > 8) {
		return QJsonValue();
	}
	if (s.contains(QLatin1String("example"))) {
		return s.value(QLatin1String("example"));
	}
	if (s.contains(QLatin1String("default"))) {
		return s.value(QLatin1String("default"));
	}
	const QJsonArray enumValues = s.value(QLatin1String("enum")).toArray();
	if (!enumValues.isEmpty()) {
		return enumValues.first();
	}
	for (const char *key : { "allOf", "oneOf", "anyOf" }) {
		const QJsonArray parts = s.value(QLatin1String(key)).toArray();
		if (parts.isEmpty()) {
			continue;
		}
		if (QLatin1String(key) != QLatin1String("allOf")) {
			return example(parts.first(), root, depth + 1);
		}
		QJsonObject merged;
		for (const QJsonValue &p : parts) {
			const QJsonObject o = example(p, root, depth + 1).toObject();
			for (auto it = o.begin(); it != o.end(); ++it) {
				merged.insert(it.key(), it.value());
			}
		}
		return merged;
	}
	QString type = s.value(QLatin1String("type")).toString();
	if (s.value(QLatin1String("type")).isArray()) {
		const QJsonArray types = s.value(QLatin1String("type")).toArray();
		type = types.isEmpty() ? QString() : types.first().toString();
	}
	if (type.isEmpty() && s.contains(QLatin1String("properties"))) {
		type = QStringLiteral("object");
	}
	if (type == QLatin1String("object")) {
		QJsonObject o;
		const QJsonObject props = s.value(QLatin1String("properties")).toObject();
		for (auto it = props.begin(); it != props.end(); ++it) {
			o.insert(it.key(), example(it.value(), root, depth + 1));
		}
		return o;
	}
	if (type == QLatin1String("array")) {
		const QJsonValue item = example(s.value(QLatin1String("items")), root, depth + 1);
		QJsonArray values;
		const int count=qBound(0,s.value("minItems").toInt(1),64);
		const int maximum=s.value("maxItems").toInt(count);
		for(int i=0;i<qMin(count,maximum);++i)values.append(item);
		return values;
	}
	if (type == QLatin1String("integer") || type == QLatin1String("number")) {
		const bool integer=type==QLatin1String("integer");double minimum=s.value("minimum").toDouble(-1e12),maximum=s.value("maximum").toDouble(1e12);
		if(s.value("exclusiveMinimum").isDouble())minimum=integer?std::floor(s.value("exclusiveMinimum").toDouble())+1:std::nextafter(s.value("exclusiveMinimum").toDouble(),std::numeric_limits<double>::infinity());
		else if(s.value("exclusiveMinimum").toBool())minimum=integer?std::floor(minimum)+1:std::nextafter(minimum,std::numeric_limits<double>::infinity());
		if(s.value("exclusiveMaximum").isDouble())maximum=integer?std::ceil(s.value("exclusiveMaximum").toDouble())-1:std::nextafter(s.value("exclusiveMaximum").toDouble(),-std::numeric_limits<double>::infinity());
		else if(s.value("exclusiveMaximum").toBool())maximum=integer?std::ceil(maximum)-1:std::nextafter(maximum,-std::numeric_limits<double>::infinity());
		if(integer){minimum=std::ceil(minimum);maximum=std::floor(maximum);}if(minimum>maximum)return QJsonValue();
		double value=qBound(minimum,0.0,maximum);const double multiple=s.value("multipleOf").toDouble();if(multiple>0){value=std::ceil(value/multiple)*multiple;if(value>maximum)value=std::floor(maximum/multiple)*multiple;if(value<minimum)return QJsonValue();}
		return value;
	}
	if (type == QLatin1String("boolean")) {
		return true;
	}
	if (type == QLatin1String("string")) {
		const QString format = s.value(QLatin1String("format")).toString();
		if (format == QLatin1String("date-time")) {
			return QStringLiteral("2024-01-01T00:00:00Z");
		}
		if (format == QLatin1String("date")) {
			return QStringLiteral("2024-01-01");
		}
		if (format == QLatin1String("email")) {
			return QStringLiteral("user@example.com");
		}
		if (format == QLatin1String("uuid")) {
			return QStringLiteral("00000000-0000-0000-0000-000000000000");
		}
		return QStringLiteral("string");
	}
	return QJsonValue();
}

Spec parseOpenApi(const QString &text)
{
	Spec spec;
	QJsonObject root;
	const QString trimmed = text.trimmed();
	if (trimmed.startsWith(QLatin1Char('{'))) {
		QJsonParseError err;
		root = QJsonDocument::fromJson(trimmed.toUtf8(), &err).object();
		if (err.error != QJsonParseError::NoError) {
			spec.error = err.errorString();
			return spec;
		}
	} else {
		QString error;
		root = Yaml::parse(text, &error).toObject();
		if (!error.isEmpty()) {
			spec.error = error;
			if (root.isEmpty()) {
				return spec;
			}
		}
	}
	if (!root.contains(QLatin1String("openapi")) && !root.contains(QLatin1String("swagger"))) {
		spec.error = QStringLiteral("not an OpenAPI or Swagger document");
		return spec;
	}
	spec.title = root.value(QLatin1String("info")).toObject().value(QLatin1String("title")).toString();
	const QJsonArray servers = root.value(QLatin1String("servers")).toArray();
	if (!servers.isEmpty()) {
		spec.server = servers.first().toObject().value(QLatin1String("url")).toString();
	} else if (root.contains(QLatin1String("host"))) {
		const QJsonArray schemes = root.value(QLatin1String("schemes")).toArray();
		spec.server = (schemes.isEmpty() ? QStringLiteral("https") : schemes.first().toString()) + QStringLiteral("://")
			+ root.value(QLatin1String("host")).toString() + root.value(QLatin1String("basePath")).toString();
	}
	if (spec.server.endsWith(QLatin1Char('/'))) {
		spec.server.chop(1);
	}

	const QJsonObject paths = root.value(QLatin1String("paths")).toObject();
	static const QStringList methods { QStringLiteral("get"), QStringLiteral("post"), QStringLiteral("put"), QStringLiteral("patch"), QStringLiteral("delete"), QStringLiteral("head"), QStringLiteral("options") };
	for (auto p = paths.begin(); p != paths.end(); ++p) {
		const QJsonObject item = resolve(p.value(), root).toObject();
		const QJsonArray shared = item.value(QLatin1String("parameters")).toArray();
		for (const QString &m : methods) {
			if (!item.contains(m)) {
				continue;
			}
			const QJsonObject o = item.value(m).toObject();
			Operation op;
			op.method = m.toUpper();
			op.path = p.key();
			op.summary = o.value(QLatin1String("summary")).toString();
			if (op.summary.isEmpty()) {
				op.summary = o.value(QLatin1String("operationId")).toString();
			}
			const QJsonArray tags = o.value(QLatin1String("tags")).toArray();
			op.tag = tags.isEmpty() ? QString() : tags.first().toString();
			QJsonArray params = shared;
			for (const QJsonValue &v : o.value(QLatin1String("parameters")).toArray()) {
				params.append(v);
			}
			for (const QJsonValue &v : params) {
				const QJsonObject po = resolve(v, root).toObject();
				const QString in = po.value(QLatin1String("in")).toString();
				if (in == QLatin1String("body")) { // Swagger 2
					op.body = toJson(example(po.value(QLatin1String("schema")), root));
					continue;
				}
				Param param;
				param.name = po.value(QLatin1String("name")).toString();
				param.in = in;
				param.required = po.value(QLatin1String("required")).toBool() || in == QLatin1String("path");
				QJsonValue ex = po.value(QLatin1String("example"));
				if (ex.isUndefined()) {
					ex = example(po.contains(QLatin1String("schema")) ? po.value(QLatin1String("schema")) : QJsonValue(po), root);
				}
				param.example = scalarText(ex);
				op.params << param;
			}
			const QJsonObject requestBody = resolve(o.value(QLatin1String("requestBody")), root).toObject();
			if (!requestBody.isEmpty()) {
				op.body = toJson(mediaExample(jsonContent(requestBody.value(QLatin1String("content")).toObject()), root));
			}
			const QJsonObject responses = o.value(QLatin1String("responses")).toObject();
			for (auto r = responses.begin(); r != responses.end(); ++r) {
				if (!r.key().startsWith(QLatin1Char('2'))) {
					continue;
				}
				op.status = r.key().toInt();
				const QJsonObject resp = resolve(r.value(), root).toObject();
				if (resp.contains(QLatin1String("content"))) {
					op.response = toJson(mediaExample(jsonContent(resp.value(QLatin1String("content")).toObject()), root));
				} else if (resp.contains(QLatin1String("schema"))) { // Swagger 2
					const QJsonObject examples = resp.value(QLatin1String("examples")).toObject();
					op.response = toJson(examples.isEmpty() ? example(resp.value(QLatin1String("schema")), root) : examples.begin().value());
				}
				break;
			}
			spec.operations << op;
		}
	}
	return spec;
}

QString introspectionQuery()
{
	return QStringLiteral(
		"query IntrospectionQuery { __schema { queryType { name } mutationType { name } "
		"types { kind name fields { name description args { name type { ...T } } type { ...T } } } } } "
		"fragment T on __Type { kind name ofType { kind name ofType { kind name ofType { kind name } } } }");
}

namespace {

// The named type under NON_NULL / LIST wrappers, and its GraphQL spelling (e.g. "[ID!]!").
QJsonObject namedType(const QJsonObject &t)
{
	QJsonObject cur = t;
	while (cur.value(QLatin1String("name")).isNull() && cur.contains(QLatin1String("ofType"))) {
		cur = cur.value(QLatin1String("ofType")).toObject();
	}
	return cur;
}

QString selection(const QHash<QString, QJsonObject> &types, const QString &typeName, int depth)
{
	const QJsonObject type = types.value(typeName);
	QStringList fields;
	for (const QJsonValue &f : type.value(QLatin1String("fields")).toArray()) {
		const QJsonObject fo = f.toObject();
		const QJsonObject t = namedType(fo.value(QLatin1String("type")).toObject());
		const QString kind = t.value(QLatin1String("kind")).toString();
		if (!fo.value(QLatin1String("args")).toArray().isEmpty()) {
			continue;
		}
		if (kind == QLatin1String("SCALAR") || kind == QLatin1String("ENUM")) {
			fields << fo.value(QLatin1String("name")).toString();
		} else if (depth < 1 && kind == QLatin1String("OBJECT")) {
			const QString inner = selection(types, t.value(QLatin1String("name")).toString(), depth + 1);
			if (!inner.isEmpty()) {
				fields << fo.value(QLatin1String("name")).toString() + QLatin1Char(' ') + inner;
			}
		}
	}
	return fields.isEmpty() ? QString() : QStringLiteral("{ ") + fields.join(QLatin1Char(' ')) + QStringLiteral(" }");
}

} // namespace

Spec parseGraphQl(const QJsonObject &data)
{
	Spec spec;
	const QJsonObject schema = data.value(QLatin1String("__schema")).toObject();
	if (schema.isEmpty()) {
		spec.error = QStringLiteral("the answer has no __schema");
		return spec;
	}
	QHash<QString, QJsonObject> types;
	for (const QJsonValue &t : schema.value(QLatin1String("types")).toArray()) {
		types.insert(t.toObject().value(QLatin1String("name")).toString(), t.toObject());
	}
	const QList<QPair<QString, QString>> roots {
		{ QStringLiteral("QUERY"), schema.value(QLatin1String("queryType")).toObject().value(QLatin1String("name")).toString() },
		{ QStringLiteral("MUTATION"), schema.value(QLatin1String("mutationType")).toObject().value(QLatin1String("name")).toString() },
	};
	for (const auto &r : roots) {
		for (const QJsonValue &f : types.value(r.second).value(QLatin1String("fields")).toArray()) {
			const QJsonObject fo = f.toObject();
			Operation op;
			op.method = r.first;
			op.path = fo.value(QLatin1String("name")).toString();
			op.summary = fo.value(QLatin1String("description")).toString().section(QLatin1Char('\n'), 0, 0);
			QStringList args;
			for (const QJsonValue &a : fo.value(QLatin1String("args")).toArray()) {
				const QJsonObject ao = a.toObject();
				Param p;
				p.name = ao.value(QLatin1String("name")).toString();
				p.in = QStringLiteral("argument");
				p.required = ao.value(QLatin1String("type")).toObject().value(QLatin1String("kind")).toString() == QLatin1String("NON_NULL");
				op.params << p;
				if (p.required) {
					args << p.name + QStringLiteral(": ");
				}
			}
			const QString sel = selection(types, namedType(fo.value(QLatin1String("type")).toObject()).value(QLatin1String("name")).toString(), 0);
			const QString call = op.path + (args.isEmpty() ? QString() : QLatin1Char('(') + args.join(QStringLiteral(", ")) + QLatin1Char(')'));
			op.body = (r.first.toLower() + QStringLiteral(" {\n  ") + call + (sel.isEmpty() ? QString() : QLatin1Char(' ') + sel) + QStringLiteral("\n}\n")).toUtf8();
			spec.operations << op;
		}
	}
	return spec;
}

bool matchPath(const QString &pattern, const QString &path)
{
	const QStringList a = pattern.split(QLatin1Char('/'), Qt::SkipEmptyParts);
	const QStringList b = path.section(QLatin1Char('?'), 0, 0).split(QLatin1Char('/'), Qt::SkipEmptyParts);
	if (a.size() != b.size()) {
		return false;
	}
	for (int i = 0; i < a.size(); ++i) {
		if (!(a.at(i).startsWith(QLatin1Char('{')) && a.at(i).endsWith(QLatin1Char('}'))) && a.at(i) != b.at(i)) {
			return false;
		}
	}
	return true;
}

QString url(const QString &server, const Operation &op)
{
	QString path = op.path;
	QUrlQuery query;
	for (const Param &p : op.params) {
		if (p.in == QLatin1String("path")) {
			path.replace(QLatin1Char('{') + p.name + QLatin1Char('}'), QString::fromUtf8(QUrl::toPercentEncoding(p.example.isEmpty() ? p.name : p.example)));
		} else if (p.in == QLatin1String("query") && p.required) {
			query.addQueryItem(p.name, p.example);
		}
	}
	QString u = server + path;
	if (!query.isEmpty()) {
		u += QLatin1Char('?') + query.toString(QUrl::FullyEncoded);
	}
	return u;
}

} // namespace ApiSpec
