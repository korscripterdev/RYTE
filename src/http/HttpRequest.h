#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

// One request of a .http / .rest file (the format of VS Code's REST Client): blocks separated
// by "###", "@name = value" variables used as {{name}}, then "METHOD URL", header lines, an
// empty line and the body.
struct HttpRequest
{
	QString name;   // "### name" or "# @name name"
	QString method = QStringLiteral("GET");
	QString url;
	QList<QPair<QString, QString>> headers;
	QByteArray body;
	int line = 0;   // where the request line is
	QString error;  // why the block could not be read
	// The request around a line of the file's text; variables and {{$timestamp}}, {{$uuid}},
	// {{$randomInt a b}}, {{$processEnv NAME}}, {{$dotenv NAME}} are filled in.
	static HttpRequest at(const QString &text, int line, const QString &filePath);
	QString toCurl() const;
	static QString fromCurl(const QString &command); // a curl command line as a .http request
};
