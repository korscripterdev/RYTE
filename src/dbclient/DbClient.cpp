#include "dbclient/DbClient.h"

#include "data/CsvData.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QXmlStreamReader>

#include <memory>

namespace {

// Printed by psql between statements, so each statement's output can be told apart.
const QString kEnd = QStringLiteral("~~ryte-statement-end~~");

QString connectionsFile()
{
	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("databases.json"));
}

} // namespace

const QString &DbClient::nullMarker()
{
	static const QString marker = QStringLiteral("\\N");
	return marker;
}

QJsonObject DbConnectionInfo::toJson() const
{
	return QJsonObject { { QStringLiteral("id"), id }, { QStringLiteral("kind"), kind }, { QStringLiteral("name"), name },
		{ QStringLiteral("host"), host }, { QStringLiteral("port"), port }, { QStringLiteral("user"), user },
		{ QStringLiteral("database"), database } };
}

DbConnectionInfo DbConnectionInfo::fromJson(const QJsonObject &o)
{
	DbConnectionInfo c;
	c.id = o.value(QStringLiteral("id")).toString();
	c.kind = o.value(QStringLiteral("kind")).toString(QStringLiteral("postgres"));
	c.name = o.value(QStringLiteral("name")).toString();
	c.host = o.value(QStringLiteral("host")).toString();
	c.port = o.value(QStringLiteral("port")).toInt();
	c.user = o.value(QStringLiteral("user")).toString();
	c.database = o.value(QStringLiteral("database")).toString();
	if (c.id.isEmpty()) {
		c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	return c;
}

QString DbConnectionInfo::label() const
{
	QString where = user.isEmpty() ? QString() : user + QLatin1Char('@');
	where += host.isEmpty() ? QStringLiteral("localhost") : host;
	if (port > 0) {
		where += QLatin1Char(':') + QString::number(port);
	}
	if (!database.isEmpty()) {
		where += QLatin1Char('/') + database;
	}
	return name.isEmpty() ? where : QStringLiteral("%1 (%2)").arg(name, where);
}

QList<DbConnectionInfo> DbConnectionInfo::loadAll()
{
	QFile f(connectionsFile());
	QList<DbConnectionInfo> out;
	if (f.open(QIODevice::ReadOnly)) {
		for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
			out.append(fromJson(v.toObject()));
		}
	}
	return out;
}

bool DbConnectionInfo::saveAll(const QList<DbConnectionInfo> &all)
{
	QDir().mkpath(QFileInfo(connectionsFile()).absolutePath());
	QJsonArray array;
	for (const DbConnectionInfo &c : all) {
		array.append(c.toJson());
	}
	QSaveFile f(connectionsFile());
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(array).toJson()) >= 0 && f.commit();
}

QString DbClient::findTool(const QString &kind)
{
	QStringList names;
	if (kind == QLatin1String("mysql")) {
		names = { QStringLiteral("mysql"), QStringLiteral("mariadb") };
	} else {
		names = { QStringLiteral("psql") };
	}
	// Homebrew's keg-only clients (libpq, mysql-client) are not on PATH by default.
	const QStringList extra { QStringLiteral("/opt/homebrew/opt/libpq/bin"), QStringLiteral("/usr/local/opt/libpq/bin"),
		QStringLiteral("/opt/homebrew/opt/mysql-client/bin"), QStringLiteral("/usr/local/opt/mysql-client/bin"),
		QStringLiteral("/Applications/Postgres.app/Contents/Versions/latest/bin") };
	for (const QString &name : names) {
		QString path = QStandardPaths::findExecutable(name);
		if (path.isEmpty()) {
			path = QStandardPaths::findExecutable(name, extra);
		}
		if (!path.isEmpty()) {
			return path;
		}
	}
	return {};
}

DbClient::DbClient(const DbConnectionInfo &info, const QString &password, QObject *parent)
	: QObject(parent)
	, m_info(info)
	, m_tool(findTool(info.kind))
{
	writeCredentials(password);
}

DbClient::~DbClient()
{
	m_queue.clear();
	if (m_process) {
		m_process->disconnect(this);
		m_process->kill();
		m_process->waitForFinished(2000);
	}
}

void DbClient::writeCredentials(const QString &password)
{
	if (password.isEmpty() || !m_dir.isValid()) {
		return; // the client's own files (~/.pgpass, ~/.my.cnf) or no password at all
	}
	QFile f(m_info.kind == QLatin1String("mysql") ? m_dir.filePath(QStringLiteral("my.cnf")) : m_dir.filePath(QStringLiteral("pgpass")));
	if (!f.open(QIODevice::WriteOnly)) {
		return;
	}
	f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // both clients refuse a file others can read
	if (m_info.kind == QLatin1String("mysql")) {
		QString escaped = password;
		escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""));
		f.write("[client]\npassword=\"" + escaped.toUtf8() + "\"\n");
	} else {
		QString escaped = password;
		escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char(':'), QLatin1String("\\:"));
		f.write("*:*:*:*:" + escaped.toUtf8() + "\n"); // only this connection reads the file
	}
}

QList<QPair<int, int>> DbClient::splitStatements(const QString &sql, bool mysql)
{
	QList<QPair<int, int>> out;
	int start = 0;
	const int n = int(sql.size());
	int i = 0;
	while (i < n) {
		const QChar c = sql.at(i);
		const QChar next = i + 1 < n ? sql.at(i + 1) : QChar();
		if (c == QLatin1Char('\'') || c == QLatin1Char('"') || (mysql && c == QLatin1Char('`'))) {
			// A quoted string or name: a doubled quote stays inside, and so does a backslash escape in MySQL.
			++i;
			while (i < n) {
				if (mysql && sql.at(i) == QLatin1Char('\\')) {
					i += 2;
					continue;
				}
				if (sql.at(i) == c) {
					if (i + 1 < n && sql.at(i + 1) == c) {
						i += 2;
						continue;
					}
					break;
				}
				++i;
			}
			++i;
		} else if (c == QLatin1Char('-') && next == QLatin1Char('-')) {
			i = int(sql.indexOf(QLatin1Char('\n'), i));
			i = i < 0 ? n : i + 1;
		} else if (mysql && c == QLatin1Char('#')) {
			i = int(sql.indexOf(QLatin1Char('\n'), i));
			i = i < 0 ? n : i + 1;
		} else if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
			i = int(sql.indexOf(QLatin1String("*/"), i + 2));
			i = i < 0 ? n : i + 2;
		} else if (!mysql && c == QLatin1Char('$')) {
			// PostgreSQL dollar quoting: $$ … $$ or $tag$ … $tag$ (function bodies hold ';').
			int j = i + 1;
			while (j < n && (sql.at(j).isLetterOrNumber() || sql.at(j) == QLatin1Char('_'))) {
				++j;
			}
			if (j < n && sql.at(j) == QLatin1Char('$') && !(j > i + 1 && sql.at(i + 1).isDigit())) {
				const QString tag = sql.mid(i, j - i + 1);
				const int end = int(sql.indexOf(tag, j + 1));
				i = end < 0 ? n : end + int(tag.size());
			} else {
				++i;
			}
		} else if (c == QLatin1Char(';')) {
			out.append({ start, i });
			start = ++i;
		} else {
			++i;
		}
	}
	out.append({ start, n });
	return out;
}

QString DbClient::statementAt(const QString &text, int position, bool mysql)
{
	const QList<QPair<int, int>> parts = splitStatements(text, mysql);
	// The statement the cursor is in; right after a ';' (or in the blank space after it), the one before.
	for (int k = 0; k < parts.size(); ++k) {
		const auto [from, to] = parts.at(k);
		if (position <= to) {
			const QString s = text.mid(from, to - from).trimmed();
			if (!s.isEmpty() || k == 0) {
				const QString before = text.mid(from, qMax(0, position - from));
				if (before.trimmed().isEmpty() && k > 0) {
					const auto [pf, pt] = parts.at(k - 1);
					return text.mid(pf, pt - pf).trimmed();
				}
				return s;
			}
			if (k > 0) {
				const auto [pf, pt] = parts.at(k - 1);
				return text.mid(pf, pt - pf).trimmed();
			}
		}
	}
	return {};
}

DbResult DbClient::parsePsqlCsv(const QString &out)
{
	DbResult r;
	// One chunk per statement; the result shown is the last one with rows, else the last.
	QStringList chunks = out.split(kEnd + QLatin1Char('\n'));
	if (chunks.size() > 1 && chunks.last().trimmed().isEmpty()) {
		chunks.removeLast();
	}
	QStringList statuses;
	for (const QString &chunk : std::as_const(chunks)) {
		const QString text = chunk.endsWith(QLatin1Char('\n')) ? chunk.chopped(1) : chunk;
		if (text.isEmpty()) {
			continue;
		}
		static const QRegularExpression tagRe(QStringLiteral("^[A-Z][A-Z ]*(?: \\d+)*$"));
		if (!text.contains(QLatin1Char('\n')) && tagRe.match(text).hasMatch()) {
			statuses << text; // a command tag ("UPDATE 3", "CREATE TABLE")
			continue;
		}
		const CsvData csv = CsvData::parse(text, QLatin1Char(','), kMaxRows + 2);
		if (csv.rows.isEmpty()) {
			continue;
		}
		r.columns.clear();
		r.rows.clear();
		for (const CsvData::Field &f : csv.rows.first()) {
			r.columns << f.text;
		}
		for (qsizetype row = 1; row < csv.rows.size(); ++row) {
			if (r.rows.size() >= kMaxRows) {
				r.truncated = true;
				break;
			}
			QVariantList values;
			for (const CsvData::Field &f : csv.rows.at(row)) {
				// psql writes NULL as the marker unquoted; an empty quoted string stays "".
				const bool isNull = f.text == nullMarker() && text.mid(f.start, f.end - f.start) == nullMarker();
				values << (isNull ? QVariant() : QVariant(f.text));
			}
			r.rows << values;
		}
		statuses << QStringLiteral("SELECT %1").arg(csv.rows.size() - 1);
	}
	r.status = statuses.join(QStringLiteral(" · "));
	return r;
}

DbResult DbClient::parseMysqlXml(const QByteArray &out)
{
	// <resultset statement="…"><row><field name="id">1</field><field name="x" xsi:nil="true" /></row></resultset>
	DbResult r;
	QXmlStreamReader x(out);
	DbResult current;
	bool inSet = false;
	int sets = 0;
	while (!x.atEnd()) {
		x.readNext();
		if (x.isStartElement()) {
			if (x.name() == QLatin1String("resultset")) {
				current = DbResult();
				inSet = true;
			} else if (x.name() == QLatin1String("row") && inSet) {
				if (current.rows.size() >= kMaxRows) {
					current.truncated = true;
					x.skipCurrentElement();
					continue;
				}
				current.rows.append(QVariantList());
			} else if (x.name() == QLatin1String("field") && inSet && !current.rows.isEmpty()) {
				const QString name = x.attributes().value(QLatin1String("name")).toString();
				const bool nil = x.attributes().value(QLatin1String("http://www.w3.org/2001/XMLSchema-instance"), QLatin1String("nil")) == QLatin1String("true")
					|| x.attributes().value(QLatin1String("xsi:nil")) == QLatin1String("true");
				const QString value = x.readElementText();
				if (current.rows.size() == 1 && !current.columns.contains(name)) {
					current.columns << name;
				}
				current.rows.last() << (nil ? QVariant() : QVariant(value));
			}
		} else if (x.isEndElement() && x.name() == QLatin1String("resultset")) {
			inSet = false;
			++sets;
			r = current;
		}
	}
	if (x.hasError() && sets == 0) {
		r.error = x.errorString();
	}
	r.status = r.columns.isEmpty() ? QStringLiteral("OK") : QStringLiteral("SELECT %1").arg(r.rows.size());
	return r;
}

QString DbClient::schemaSql() const
{
	const QString where = m_info.kind == QLatin1String("mysql")
		? QStringLiteral("c.table_schema = DATABASE()")
		: QStringLiteral("c.table_schema NOT IN ('pg_catalog', 'information_schema') AND c.table_schema NOT LIKE 'pg_toast%'");
	return QStringLiteral("SELECT c.table_schema, c.table_name, t.table_type, c.column_name, c.data_type "
						  "FROM information_schema.columns c JOIN information_schema.tables t "
						  "ON t.table_schema = c.table_schema AND t.table_name = c.table_name "
						  "WHERE %1 ORDER BY c.table_schema, c.table_name, c.ordinal_position")
		.arg(where);
}

QString DbClient::primaryKeySql(const QString &schema, const QString &table) const
{
	return QStringLiteral("SELECT k.column_name FROM information_schema.table_constraints t "
						  "JOIN information_schema.key_column_usage k ON k.constraint_name = t.constraint_name "
						  "AND k.table_schema = t.table_schema AND k.table_name = t.table_name "
						  "WHERE t.constraint_type = 'PRIMARY KEY' AND t.table_schema = %1 AND t.table_name = %2 "
						  "ORDER BY k.ordinal_position")
		.arg(quoteLiteral(schema), quoteLiteral(table));
}

QString DbClient::quoteIdentifier(const QString &name) const
{
	if (m_info.kind == QLatin1String("mysql")) {
		return QLatin1Char('`') + QString(name).replace(QLatin1Char('`'), QLatin1String("``")) + QLatin1Char('`');
	}
	return QLatin1Char('"') + QString(name).replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
}

QString DbClient::quoteLiteral(const QVariant &value) const
{
	if (!value.isValid()) {
		return QStringLiteral("NULL");
	}
	QString s = value.toString();
	s.replace(QLatin1Char('\''), QLatin1String("''"));
	if (m_info.kind == QLatin1String("mysql")) {
		s.replace(QLatin1Char('\\'), QLatin1String("\\\\")); // MySQL reads backslash escapes in strings
	}
	return QLatin1Char('\'') + s + QLatin1Char('\'');
}

void DbClient::run(const QString &sql, std::function<void(const DbResult &)> done)
{
	m_queue.append({ sql, std::move(done) });
	startNext();
}

void DbClient::cancel()
{
	const QList<Job> queued = m_queue;
	m_queue.clear();
	DbResult cancelled;
	cancelled.error = tr("Cancelled");
	for (const Job &job : queued) {
		job.done(cancelled);
	}
	if (m_process) {
		m_process->kill(); // finished() reports the running one
	}
}

void DbClient::waitForIdle(int msecs)
{
	QElapsedTimer timer;
	timer.start();
	while (m_process && timer.elapsed() < msecs) {
		m_process->waitForFinished(int(msecs - timer.elapsed())); // finished() runs the callback and starts the next
	}
}

void DbClient::startNext()
{
	if (m_process || m_queue.isEmpty()) {
		return;
	}
	const Job job = m_queue.takeFirst();
	if (m_tool.isEmpty()) {
		DbResult r;
		r.error = m_info.kind == QLatin1String("mysql")
			? tr("The mysql (or mariadb) command-line client was not found. Install MySQL or MariaDB's client tools to connect.")
			: tr("psql was not found. Install PostgreSQL's client tools (on macOS: brew install libpq) to connect.");
		job.done(r);
		startNext();
		return;
	}
	const bool mysql = m_info.kind == QLatin1String("mysql");
	QStringList args;
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	if (mysql) {
		if (QFileInfo::exists(m_dir.filePath(QStringLiteral("my.cnf")))) {
			args << QStringLiteral("--defaults-extra-file=") + m_dir.filePath(QStringLiteral("my.cnf")); // must come first
		}
		args << QStringLiteral("--xml") << QStringLiteral("--connect-timeout=10");
		if (!m_info.host.isEmpty()) {
			args << QStringLiteral("-h") << m_info.host;
		}
		if (m_info.port > 0) {
			args << QStringLiteral("-P") << QString::number(m_info.port);
		}
		if (!m_info.user.isEmpty()) {
			args << QStringLiteral("-u") << m_info.user;
		}
		if (!m_info.database.isEmpty()) {
			args << QStringLiteral("-D") << m_info.database;
		}
		args << QStringLiteral("-e") << job.sql;
	} else {
		if (QFileInfo::exists(m_dir.filePath(QStringLiteral("pgpass")))) {
			env.insert(QStringLiteral("PGPASSFILE"), m_dir.filePath(QStringLiteral("pgpass")));
		}
		env.insert(QStringLiteral("PGCONNECT_TIMEOUT"), QStringLiteral("10"));
		env.insert(QStringLiteral("PGAPPNAME"), QStringLiteral("RYTE"));
		args << QStringLiteral("-X") << QStringLiteral("-w") << QStringLiteral("-v") << QStringLiteral("ON_ERROR_STOP=1") << QStringLiteral("--csv")
			 << QStringLiteral("-P") << QStringLiteral("null=") + nullMarker();
		if (!m_info.host.isEmpty()) {
			args << QStringLiteral("-h") << m_info.host;
		}
		if (m_info.port > 0) {
			args << QStringLiteral("-p") << QString::number(m_info.port);
		}
		if (!m_info.user.isEmpty()) {
			args << QStringLiteral("-U") << m_info.user;
		}
		if (!m_info.database.isEmpty()) {
			args << QStringLiteral("-d") << m_info.database;
		}
		// One -c per statement with a marker after each, so the results can be told apart.
		for (const auto &[from, to] : splitStatements(job.sql, false)) {
			const QString statement = job.sql.mid(from, to - from).trimmed();
			if (!statement.isEmpty()) {
				args << QStringLiteral("-c") << statement << QStringLiteral("-c") << QStringLiteral("\\echo ") + kEnd;
			}
		}
	}
	m_process = new QProcess(this);
	m_process->setProcessEnvironment(env);
	auto timer = std::make_shared<QElapsedTimer>();
	timer->start();
	const auto finish = [this, job, timer, mysql] {
		QProcess *p = m_process;
		m_process = nullptr;
		p->deleteLater();
		const QByteArray out = p->readAllStandardOutput();
		const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
		DbResult r = mysql ? parseMysqlXml(out) : parsePsqlCsv(QString::fromUtf8(out));
		if (p->error() == QProcess::FailedToStart) {
			r.error = tr("%1 could not be started: %2").arg(m_tool, p->errorString());
		} else if (p->exitStatus() != QProcess::NormalExit) {
			r.error = tr("Cancelled");
		} else if (p->exitCode() != 0 || (!err.isEmpty() && r.columns.isEmpty() && r.status.isEmpty())) {
			r.error = err.isEmpty() ? tr("%1 ended with exit code %2").arg(QFileInfo(m_tool).fileName()).arg(p->exitCode()) : err;
		}
		r.elapsedMs = timer->elapsed();
		job.done(r);
		startNext();
	};
	connect(m_process, &QProcess::finished, this, finish);
	connect(m_process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			finish();
		}
	});
	m_process->start(m_tool, args);
	m_process->closeWriteChannel(); // never wait for a password prompt
}
