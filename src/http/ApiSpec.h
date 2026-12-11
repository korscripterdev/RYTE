#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>

// What an API description says: OpenAPI 3 / Swagger 2 operations (JSON or YAML) and GraphQL
// operations from an introspection answer, each with an example request and response.
namespace ApiSpec {

struct Param
{
	QString name;
	QString in; // path, query, header
	QString example;
	bool required = false;
};

struct Operation
{
	QString method; // GET, POST … ("QUERY" / "MUTATION" for GraphQL)
	QString path;   // /users/{id}; the field name for GraphQL
	QString summary;
	QString tag;
	QList<Param> params;
	QByteArray body;         // example request body (JSON); the query text for GraphQL
	int status = 200;        // the first success response
	QByteArray response;     // its example (JSON), empty when none
};

struct Spec
{
	QString title;
	QString server; // base URL from servers[0] / host + basePath
	QList<Operation> operations;
	QString error;
};

Spec parseOpenApi(const QString &text);
// From the data of `query { __schema { … } }` (the standard introspection query).
Spec parseGraphQl(const QJsonObject &introspection);
QString introspectionQuery();

// An example value for a JSON schema ($ref into components / definitions followed).
QJsonValue example(const QJsonValue &schema, const QJsonObject &root, int depth = 0);

// "/users/{id}" matches "/users/7".
bool matchPath(const QString &pattern, const QString &path);
// The URL for an operation: server + path with path parameters and query parameters filled.
QString url(const QString &server, const Operation &op);

} // namespace ApiSpec
