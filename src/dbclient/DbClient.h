#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariant>

#include <functional>
#include <memory>

// A PostgreSQL or MySQL / MariaDB server, as saved in databases.json (never the password:
// that one is in the system keychain, see Secrets).
struct DbConnectionInfo {
	QString id;       // stays the same when the connection is renamed
	QString kind;     // "postgres" or "mysql"
	QString name;
	QString host;     // empty: the local socket
	int port = 0;     // 0: the default port
	QString user;
	QString database;

	QJsonObject toJson() const;
	static DbConnectionInfo fromJson(const QJsonObject &o);
	QString secretName() const { return QStringLiteral("RYTE database ") + id; }
	QString label() const; // "name (user@host/db)"
	QString tool() const { return kind == QLatin1String("mysql") ? QStringLiteral("mysql") : QStringLiteral("psql"); }

	static QList<DbConnectionInfo> loadAll();
	static bool saveAll(const QList<DbConnectionInfo> &all);
};

struct DbResult {
	QStringList columns;
	QList<QVariantList> rows; // an invalid QVariant is SQL NULL
	QString status;           // "UPDATE 3", "Done"
	QString error;
	bool truncated = false;   // more rows than kMaxRows came back
	qint64 elapsedMs = 0;
};

// Runs SQL through the database's own command-line client (psql, or mysql / mariadb), so the
// client's authentication (SCRAM, TLS, ~/.pgpass, option files) all work and no driver has to
// be built into RYTE. The password goes in a file only this user can read, for the lifetime
// of the connection; it never appears on a command line.
class DbClient : public QObject
{
	Q_OBJECT

public:
	static constexpr int kMaxRows = 10000;

	DbClient(const DbConnectionInfo &info, const QString &password, QObject *parent = nullptr);
	~DbClient() override;

	const DbConnectionInfo &info() const { return m_info; }
	static QString findTool(const QString &kind); // full path, empty when not installed
	// Runs one batch of SQL; the result is the last statement's. Calls are queued.
	void run(const QString &sql, std::function<void(const DbResult &)> done);
	void cancel(); // the running query and the queued ones
	bool isBusy() const { return m_process != nullptr; }
	void waitForIdle(int msecs); // blocks until the queued queries ran (a save before the tab closes)

	// What the schema tree shows: schema, table, table type, column, data type (one row a column).
	QString schemaSql() const;
	QString primaryKeySql(const QString &schema, const QString &table) const;
	QString quoteIdentifier(const QString &name) const;
	QString quoteLiteral(const QVariant &value) const; // NULL for an invalid QVariant

	// Readers of the clients' output, public for the tests.
	static DbResult parsePsqlCsv(const QString &out);
	static DbResult parseMysqlXml(const QByteArray &out);
	// [from, to) of each ';'-separated statement, skipping ';' in strings, comments and $$ bodies.
	static QList<QPair<int, int>> splitStatements(const QString &sql, bool mysql);
	static QString statementAt(const QString &text, int position, bool mysql); // the statement around position
	static const QString &nullMarker();

private:
	struct Job {
		QString sql;
		std::function<void(const DbResult &)> done;
	};
	void startNext();
	void writeCredentials(const QString &password);

	DbConnectionInfo m_info;
	QString m_tool;
	QTemporaryDir m_dir;
	QList<Job> m_queue;
	QProcess *m_process = nullptr;
};
