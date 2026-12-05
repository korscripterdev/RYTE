#pragma once

#include "log/LogTypes.h"

#include <QRegularExpression>
#include <QStringList>

// Makes the General log from the Private one: the same event (same id), with what identifies the
// user or their work replaced. Secrets are never written to either log: both go through
// stripSecrets(). Thread-safe after configure(); the engine calls it on its writer thread only.
namespace Log {

class Redactor
{
public:
	struct Rules {
		QString userName;		   // the login name
		QStringList homeFolders;   // the home folder(s), longest first
		QStringList projectNames;  // workspace and project names to hide
		QStringList extraPatterns; // logging.redaction: regular expressions, each match becomes ***
		bool maskIps = true;
		bool hashPaths = true;
	};

	void configure(const Rules &rules);
	Rules rules() const { return m_rules; }

	// Both logs: values of secret-looking fields and well-known token shapes in text are removed.
	void stripSecrets(Event &e) const;
	// The general log's copy of an event.
	Event general(const Event &e) const;

	// Pieces, also used by tests and the export dialog.
	QString text(const QString &s) const;		 // user, home, paths, IPs, projects, extra rules
	QString path(const QString &path) const;	 // an absolute path → <home>/… or <path:hash>/name
	static QString maskIp(const QString &text);	 // 192.168.1.20 → 192.168.x.x; IPv6 → first group
	static QString secretText(const QString &s); // Bearer …, sk-…, AIza…, password=… → [secret]
	static bool isSecretKey(const QString &key); // password, token, apiKey, authorization, cookie…
	// For authentication logs: what a secret looked like, never the secret itself.
	static QJsonObject describeSecret(const QString &value);
	static QString shortHash(const QString &s); // 8 hex digits, stable across runs

private:
	QJsonValue value(const QJsonValue &v, const QString &key) const;
	QJsonObject object(const QJsonObject &o) const;
	static QJsonValue secretValue(const QJsonValue &v, const QString &key);
	static QJsonObject secretObject(const QJsonObject &o);

	Rules m_rules;
	QList<QRegularExpression> m_extra;
	QRegularExpression m_projects;
};

} // namespace Log
