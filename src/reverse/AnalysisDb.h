#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>

// What the user learned about a binary in the reversing workspace: names, comments, function
// prototypes and C types. Kept as JSON beside the binary ("<file>.ryteidb"), or in RYTE's data
// folder when that folder can't be written, so the work is there the next time the file opens.
namespace AnalysisDb {

// Bytes changed by the user, as runs: the original bytes and what replaced them.
struct Patch {
	QByteArray original;
	QByteArray bytes;
	bool operator==(const Patch &) const = default;
};

struct Db {
	QHash<quint64, QString> names;		// address → name the user gave
	QHash<quint64, QString> comments;	// address → comment
	QHash<quint64, QString> prototypes; // function address → "int f(char *s)"
	QString types;						// C declarations (structs, typedefs, enums) as typed
	QMap<quint64, Patch> patches;		// address → run of patched bytes, never overlapping or touching
	QList<quint64> breakpoints;			// for the debugger
	QString arch;						// the CPU picked by hand, empty for the detected one
	QString sha256;						// of the binary when last saved
	bool isEmpty() const { return names.isEmpty() && comments.isEmpty() && prototypes.isEmpty() && types.trimmed().isEmpty() && arch.isEmpty() && patches.isEmpty()
			&& breakpoints.isEmpty(); }
};

QByteArray toJson(const Db &db);
// Unknown keys and malformed entries are skipped; error is set when the text isn't a database.
Db fromJson(const QByteArray &json, QString *error);

// Writes bytes at address over `current` (what is there now); bytes put back to their original drop out.
void patch(Db &db, quint64 address, const QByteArray &current, const QByteArray &bytes);
// The bytes at address before any patch, given what is there now.
QByteArray original(const Db &db, quint64 address, const QByteArray &current);
bool isPatched(const Db &db, quint64 address, int size);

QString sidecarPath(const QString &binary);
// The fallback beside RYTE's other data, keyed by the binary's content.
QString dataPath(const QString &sha256);
QString hashOf(const QByteArray &data);

// The database for a binary and where it was found (empty when there is none yet).
Db load(const QString &binary, const QString &sha256, QString *path, QString *error);
// Writes beside the binary, or to the data folder when that fails; path is where it went.
bool save(const Db &db, const QString &binary, QString *path, QString *error);

} // namespace AnalysisDb
