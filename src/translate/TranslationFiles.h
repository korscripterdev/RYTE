#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QSharedPointer>
#include <QString>
#include <QStringList>

// An app's translation files side by side: flat or nested JSON (i18next, RYTE's own), Flutter
// .arb, gettext .po and Qt .ts. Files are written back with their key order, nesting and
// indentation kept, and only the strings changed.
namespace Translations {

enum class Format { Json, Arb, Po, Ts };

struct JsonNode; // the ordered tree of a JSON file

struct File
{
	QString path;
	QString language;
	Format format = Format::Json;
	QStringList keys;                // in file order
	QHash<QString, QString> values;  // key -> translation ("" = missing)
	QHash<QString, QString> sources; // key -> source text (.po msgid, .ts source)
	QSet<QString> readOnly;          // plural forms and other values shown but not edited here
	QSet<QString> changed;
	QString error;

	// What the file was read from, to write it back in the same shape.
	QByteArray original;
	QSharedPointer<JsonNode> json;
};

struct Set
{
	QList<File> files;
	int reference = -1; // the file whose values are the source column (JSON / ARB)
	QStringList keys;   // all keys, the reference file's order first
	QString error;
	QString source(const QString &key) const;
};

File read(const QString &path);
Set open(const QString &path); // a file (with its sibling languages) or a folder

QByteArray write(const File &file);
bool save(File &file, QString *error);

bool missing(const File &file, const QString &key);

} // namespace Translations
