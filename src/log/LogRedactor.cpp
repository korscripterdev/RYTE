#include "log/LogRedactor.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>

#include <algorithm>

namespace Log {

namespace {

// Absolute paths inside free text: C:\… or C:/…, \\server\share\…, and /… with two or more parts.
const QRegularExpression &pathPattern()
{
	static const QRegularExpression re(QStringLiteral(R"((?:[A-Za-z]:[\\/]|\\\\[^\s\\/"'<>]+[\\/])[^\s"'<>|*?]*|(?<=^|[\s"'(\[=,])/[^\s"'<>()\[\]/]+/[^\s"'<>()\[\]]*)"));
	return re;
}

const QList<QPair<QRegularExpression, QString>> &secretPatterns()
{
	static const QList<QPair<QRegularExpression, QString>> list {
		{ QRegularExpression(QStringLiteral(R"(-----BEGIN [A-Z ]*PRIVATE KEY-----[\s\S]*?(-----END [A-Z ]*PRIVATE KEY-----|$))")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"((?i)\b(bearer|basic|token)\s+[A-Za-z0-9._~+/=-]{8,})")), QStringLiteral("\\1 [secret]") },
		{ QRegularExpression(QStringLiteral(R"((?i)\b(pass(?:word|wd)?|pwd|secret|token|access[_-]?token|refresh[_-]?token|api[_-]?key|apikey|access[_-]?key|client[_-]?secret|private[_-]?key|authorization|auth)(\s*[=:]\s*)("[^"]*"|'[^']*'|[^\s&,;"']+))")),
			QStringLiteral("\\1\\2[secret]") },
		{ QRegularExpression(QStringLiteral(R"(://[^/\s:@]+:[^/\s@]+@)")), QStringLiteral("://[secret]@") },
		{ QRegularExpression(QStringLiteral(R"(\b(sk|pk|rk)-[A-Za-z0-9_-]{16,})")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"(\bAIza[0-9A-Za-z_-]{20,})")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"(\bgh[pousr]_[A-Za-z0-9]{20,})")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"(\b(xai|nvapi|gsk|hf)[-_][A-Za-z0-9_-]{16,})")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"(\bAKIA[0-9A-Z]{16}\b)")), QStringLiteral("[secret]") },
		{ QRegularExpression(QStringLiteral(R"(\beyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,})")), QStringLiteral("[secret]") }, // JWT
	};
	return list;
}

} // namespace

QString Redactor::shortHash(const QString &s)
{
	// The same project, workspace and folders come back all the time.
	static thread_local QHash<QString, QString> cache;
	const auto it = cache.constFind(s);
	if (it != cache.cend()) return it.value();
	const QString h = QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex().left(8));
	if (cache.size() > 4096) cache.clear();
	cache.insert(s, h);
	return h;
}

void Redactor::configure(const Rules &rules)
{
	m_rules = rules;
	std::sort(m_rules.homeFolders.begin(), m_rules.homeFolders.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
	m_extra.clear();
	for (const QString &p : rules.extraPatterns) {
		QRegularExpression re(p);
		if (re.isValid() && !p.isEmpty()) m_extra << re;
	}
	QStringList escaped;
	for (const QString &n : rules.projectNames) {
		if (n.trimmed().size() >= 3) escaped << QRegularExpression::escape(n.trimmed());
	}
	std::sort(escaped.begin(), escaped.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
	m_projects = escaped.isEmpty() ? QRegularExpression() : QRegularExpression(QStringLiteral("\\b(") + escaped.join(QLatin1Char('|')) + QStringLiteral(")\\b"));
}

bool Redactor::isSecretKey(const QString &key)
{
	static const QRegularExpression re(QStringLiteral(
		R"((?i)^(.*pass(word|wd)?|.*secret.*|.*token|.*api[_-]?key|apikey|.*access[_-]?key|.*private[_-]?key|authorization|auth|cookie|set-cookie|.*session[_-]?id|.*credential.*|signature|x-api-key|x-goog-api-key|pin|otp)$)"));
	return re.match(key).hasMatch();
}

QString Redactor::secretText(const QString &s)
{
	if (s.size() < 8) return s;
	// One pass with every pattern first: most text has no secret, and then nothing more runs.
	static const QRegularExpression any = [] {
		QStringList parts;
		for (const auto &p : secretPatterns()) parts << QStringLiteral("(?:") + p.first.pattern() + QLatin1Char(')');
		QRegularExpression re(parts.join(QLatin1Char('|')));
		re.optimize();
		return re;
	}();
	if (!any.match(s).hasMatch()) return s;
	QString out = s;
	for (const auto &p : secretPatterns()) out.replace(p.first, p.second);
	return out;
}

QJsonObject Redactor::describeSecret(const QString &value)
{
	QJsonObject o;
	o.insert(QStringLiteral("length"), value.size());
	bool ascii = true, hex = !value.isEmpty(), b64 = !value.isEmpty(), whitespace = false;
	for (const QChar c : value) {
		if (c.unicode() > 0x7e || c.unicode() < 0x20) ascii = false;
		if (c.isSpace()) whitespace = true;
		if (!(c.isDigit() || (c.toLower() >= QLatin1Char('a') && c.toLower() <= QLatin1Char('f')))) hex = false;
		if (!(c.isLetterOrNumber() || c == QLatin1Char('+') || c == QLatin1Char('/') || c == QLatin1Char('=') || c == QLatin1Char('-') || c == QLatin1Char('_'))) b64 = false;
	}
	o.insert(QStringLiteral("encoding"), hex ? QStringLiteral("hex") : b64 ? QStringLiteral("base64-like") : ascii ? QStringLiteral("ascii") : QStringLiteral("unicode"));
	o.insert(QStringLiteral("whitespace"), whitespace);
	QString format = QStringLiteral("unknown");
	static const QList<QPair<QString, QString>> prefixes { { QStringLiteral("sk-ant-"), QStringLiteral("anthropic key") }, { QStringLiteral("sk-"), QStringLiteral("sk- key") },
		{ QStringLiteral("AIza"), QStringLiteral("google key") }, { QStringLiteral("ghp_"), QStringLiteral("github token") }, { QStringLiteral("github_pat_"), QStringLiteral("github token") },
		{ QStringLiteral("xai-"), QStringLiteral("xai key") }, { QStringLiteral("nvapi-"), QStringLiteral("nvidia key") }, { QStringLiteral("eyJ"), QStringLiteral("JWT") },
		{ QStringLiteral("-----BEGIN"), QStringLiteral("PEM") } };
	for (const auto &p : prefixes) {
		if (value.startsWith(p.first)) {
			format = p.second;
			break;
		}
	}
	o.insert(QStringLiteral("format"), format);
	return o;
}

QString Redactor::maskIp(const QString &text)
{
	static const QRegularExpression v4(QStringLiteral(R"(\b(25[0-5]|2[0-4]\d|1?\d?\d)\.(25[0-5]|2[0-4]\d|1?\d?\d)\.(25[0-5]|2[0-4]\d|1?\d?\d)\.(25[0-5]|2[0-4]\d|1?\d?\d)\b)"));
	static const QRegularExpression v6(QStringLiteral(R"(\b([0-9A-Fa-f]{1,4})(:[0-9A-Fa-f]{0,4}){3,7}\b)"));
	QString out;
	out.reserve(text.size());
	int last = 0;
	auto it = v4.globalMatch(text);
	while (it.hasNext()) {
		const auto m = it.next();
		out += text.mid(last, m.capturedStart() - last);
		const QString ip = m.captured(0);
		out += ip == QLatin1String("127.0.0.1") || ip == QLatin1String("0.0.0.0") ? ip : m.captured(1) + QLatin1Char('.') + m.captured(2) + QStringLiteral(".x.x");
		last = m.capturedEnd();
	}
	out += text.mid(last);
	QString out6;
	last = 0;
	auto it6 = v6.globalMatch(out);
	while (it6.hasNext()) {
		const auto m = it6.next();
		out6 += out.mid(last, m.capturedStart() - last) + m.captured(1) + QStringLiteral(":x:x");
		last = m.capturedEnd();
	}
	return out6 + out.mid(last);
}

QString Redactor::path(const QString &p) const
{
	QString clean = QDir::fromNativeSeparators(p);
	for (const QString &home : m_rules.homeFolders) {
		const QString h = QDir::fromNativeSeparators(home);
		if (!h.isEmpty() && clean.startsWith(h, Qt::CaseInsensitive) && (clean.size() == h.size() || clean.at(h.size()) == QLatin1Char('/'))) {
			clean = QStringLiteral("<home>") + clean.mid(h.size());
			break;
		}
	}
	if (!m_rules.hashPaths) return clean;
	// Keep the file name (useful) and hide the folders above it.
	const int slash = clean.lastIndexOf(QLatin1Char('/'));
	if (slash <= 0) return clean;
	const QString folder = clean.left(slash);
	const QString name = clean.mid(slash + 1);
	if (folder.startsWith(QLatin1String("<home>"))) {
		return QStringLiteral("<home>/<path:") + shortHash(folder) + QStringLiteral(">/") + name;
	}
	return QStringLiteral("<path:") + shortHash(folder) + QStringLiteral(">/") + name;
}

QString Redactor::text(const QString &s) const
{
	if (s.isEmpty()) return s;
	// Cheap looks first: each rule runs only when the text has what it is about.
	bool slash = false, dot = false, colon = false, digit = false, at = false;
	for (const QChar c : s) {
		const char16_t u = c.unicode();
		if (u == '/' || u == '\\') slash = true;
		else if (u == '.') dot = true;
		else if (u == '@') at = true;
		else if (u == ':') colon = true;
		else if (u >= '0' && u <= '9') digit = true;
	}
	const bool user = m_rules.userName.size() >= 3 && s.contains(m_rules.userName, Qt::CaseInsensitive);
	bool project = false;
	for (const QString &n : m_rules.projectNames) {
		if (n.trimmed().size() >= 3 && s.contains(n.trimmed())) {
			project = true;
			break;
		}
	}
	const bool ips = m_rules.maskIps && digit && (dot || colon);
	const bool mails = at && dot;
	if (!slash && !user && !project && !ips && !mails && m_extra.isEmpty()) return s;
	QString out = s;
	// Paths first (they contain the user name), then what is left.
	QString withPaths;
	int last = 0;
	auto it = slash ? pathPattern().globalMatch(out) : QRegularExpressionMatchIterator();
	bool any = false;
	while (slash && it.hasNext()) {
		const auto m = it.next();
		const QString found = m.captured(0);
		if (found.startsWith(QLatin1String("//"))) continue;
		any = true;
		withPaths += out.mid(last, m.capturedStart() - last) + path(found);
		last = m.capturedEnd();
	}
	if (any) out = withPaths + out.mid(last);
	for (const QString &home : m_rules.homeFolders) {
		if (!home.isEmpty() && slash) {
			out.replace(home, QStringLiteral("<home>"), Qt::CaseInsensitive);
			out.replace(QDir::toNativeSeparators(home), QStringLiteral("<home>"), Qt::CaseInsensitive);
		}
	}
	if (user) {
		static thread_local QString cachedUser;
		static thread_local QRegularExpression userRe;
		if (cachedUser != m_rules.userName) {
			cachedUser = m_rules.userName;
			userRe = QRegularExpression(QStringLiteral("\\b") + QRegularExpression::escape(m_rules.userName) + QStringLiteral("\\b"), QRegularExpression::CaseInsensitiveOption);
		}
		out.replace(userRe, QStringLiteral("<user>"));
	}
	if (project && m_projects.isValid() && !m_projects.pattern().isEmpty()) {
		QString replaced;
		int at = 0;
		auto pm = m_projects.globalMatch(out);
		while (pm.hasNext()) {
			const auto m = pm.next();
			replaced += out.mid(at, m.capturedStart() - at) + QStringLiteral("<project:") + shortHash(m.captured(0)) + QLatin1Char('>');
			at = m.capturedEnd();
		}
		out = replaced + out.mid(at);
	}
	if (ips) out = maskIp(out);
	if (mails) {
		// E-mail addresses: a short hash keeps one address recognizable across the log.
		static const QRegularExpression mail(QStringLiteral(R"([A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,})"));
		QString replaced;
		int from = 0;
		auto mm = mail.globalMatch(out);
		while (mm.hasNext()) {
			const auto m = mm.next();
			replaced += out.mid(from, m.capturedStart() - from) + QStringLiteral("<email:") + shortHash(m.captured(0).toLower()) + QLatin1Char('>');
			from = m.capturedEnd();
		}
		if (from > 0) out = replaced + out.mid(from);
	}
	for (const QRegularExpression &re : m_extra) out.replace(re, QStringLiteral("***"));
	return out;
}

QJsonValue Redactor::secretValue(const QJsonValue &v, const QString &key)
{
	if (!key.isEmpty() && isSecretKey(key) && !v.isObject()) {
		return v.isNull() || (v.isString() && v.toString().isEmpty()) ? v : QJsonValue(QStringLiteral("[secret]"));
	}
	if (v.isString()) return secretText(v.toString());
	if (v.isObject()) return secretObject(v.toObject());
	if (v.isArray()) {
		QJsonArray a;
		for (const QJsonValue &x : v.toArray()) a.append(secretValue(x, QString()));
		return a;
	}
	return v;
}

QJsonObject Redactor::secretObject(const QJsonObject &o)
{
	QJsonObject out;
	for (auto it = o.begin(); it != o.end(); ++it) out.insert(it.key(), secretValue(it.value(), it.key()));
	return out;
}

void Redactor::stripSecrets(Event &e) const
{
	e.message = secretText(e.message);
	if (!e.data.isEmpty()) e.data = secretObject(e.data);
	for (QString &frame : e.stack) frame = secretText(frame);
}

QJsonValue Redactor::value(const QJsonValue &v, const QString &key) const
{
	const QString k = key.toLower();
	if (v.isString()) {
		const QString s = v.toString();
		if (k == QLatin1String("user") || k == QLatin1String("username") || k == QLatin1String("email") || k == QLatin1String("host") || k == QLatin1String("hostname")) {
			return s.isEmpty() ? QJsonValue(s) : QJsonValue(QStringLiteral("<") + k + QLatin1Char(':') + shortHash(s) + QLatin1Char('>'));
		}
		if (k == QLatin1String("project") || k == QLatin1String("workspace") || k == QLatin1String("projectname")) {
			return s.isEmpty() ? QJsonValue(s) : QJsonValue(QStringLiteral("<project:") + shortHash(s) + QLatin1Char('>'));
		}
		if ((k.endsWith(QLatin1String("path")) || k == QLatin1String("file") || k == QLatin1String("folder") || k == QLatin1String("cwd") || k == QLatin1String("root"))
			&& (QDir::isAbsolutePath(s) || s.startsWith(QLatin1Char('~')))) {
			return path(s);
		}
		return text(s);
	}
	if (v.isObject()) return object(v.toObject());
	if (v.isArray()) {
		QJsonArray a;
		for (const QJsonValue &x : v.toArray()) a.append(value(x, key));
		return a;
	}
	return v;
}

QJsonObject Redactor::object(const QJsonObject &o) const
{
	QJsonObject out;
	for (auto it = o.begin(); it != o.end(); ++it) {
		const QString k = it.key().toLower();
		// Request and response bodies, headers and personal fields leave the general log entirely.
		if (k == QLatin1String("body") || k == QLatin1String("requestbody") || k == QLatin1String("responsebody") || k == QLatin1String("headers")
			|| k == QLatin1String("prompt") || k == QLatin1String("content") || k == QLatin1String("environment") || k == QLatin1String("env")) {
			out.insert(it.key(), QStringLiteral("[removed]"));
			continue;
		}
		out.insert(it.key(), value(it.value(), it.key()));
	}
	return out;
}

Event Redactor::general(const Event &e) const
{
	Event g = e;
	g.message = text(e.message);
	if (!e.project.isEmpty()) g.project = QStringLiteral("<project:") + shortHash(e.project) + QLatin1Char('>');
	if (!e.workspace.isEmpty()) g.workspace = QStringLiteral("<workspace:") + shortHash(e.workspace) + QLatin1Char('>');
	if (!e.data.isEmpty()) g.data = object(e.data);
	for (QString &frame : g.stack) frame = text(frame);
	g.threadName = text(e.threadName);
	g.module = text(e.module);
	g.errorCode = text(e.errorCode);
	return g;
}

} // namespace Log
