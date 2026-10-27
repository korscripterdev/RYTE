#include "security/SecretScanner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>

#include <cmath>

namespace SecretScanner {

namespace {

struct Rule
{
	const char *id;
	const char *name; // translated in "SecretScanner"
	QRegularExpression pattern;
	int group;        // the capture that is the secret (0: the whole match)
};

const QList<Rule> &rules()
{
	// More specific shapes first: an Anthropic key would also look like an OpenAI one.
	static const QList<Rule> list = {
		{ "private-key", QT_TRANSLATE_NOOP("SecretScanner", "Private key"),
			QRegularExpression(QStringLiteral("-----BEGIN (?:RSA |EC |DSA |OPENSSH |PGP |ENCRYPTED )?PRIVATE KEY(?: BLOCK)?-----")), 0 },
		{ "aws-access-key", QT_TRANSLATE_NOOP("SecretScanner", "AWS access key"), QRegularExpression(QStringLiteral("\\b((?:AKIA|ASIA)[0-9A-Z]{16})\\b")), 1 },
		{ "aws-secret-key", QT_TRANSLATE_NOOP("SecretScanner", "AWS secret key"),
			QRegularExpression(QStringLiteral("(?i)aws.{0,20}?(?:secret|key).{0,20}?['\"]([A-Za-z0-9/+=]{40})['\"]")), 1 },
		{ "github-token", QT_TRANSLATE_NOOP("SecretScanner", "GitHub token"),
			QRegularExpression(QStringLiteral("\\b(gh[pousr]_[A-Za-z0-9]{36,255}|github_pat_[A-Za-z0-9_]{60,255})\\b")), 1 },
		{ "gitlab-token", QT_TRANSLATE_NOOP("SecretScanner", "GitLab token"), QRegularExpression(QStringLiteral("\\b(glpat-[A-Za-z0-9_-]{20,})\\b")), 1 },
		{ "slack-token", QT_TRANSLATE_NOOP("SecretScanner", "Slack token"), QRegularExpression(QStringLiteral("\\b(xox[abprs]-[A-Za-z0-9-]{10,})\\b")), 1 },
		{ "slack-webhook", QT_TRANSLATE_NOOP("SecretScanner", "Slack webhook"),
			QRegularExpression(QStringLiteral("(https://hooks\\.slack\\.com/services/[A-Za-z0-9_/]{20,})")), 1 },
		{ "stripe-key", QT_TRANSLATE_NOOP("SecretScanner", "Stripe key"), QRegularExpression(QStringLiteral("\\b((?:sk|rk)_(?:live|test)_[A-Za-z0-9]{16,})\\b")), 1 },
		{ "google-api-key", QT_TRANSLATE_NOOP("SecretScanner", "Google API key"), QRegularExpression(QStringLiteral("\\b(AIza[0-9A-Za-z_-]{35})(?![0-9A-Za-z_-])")), 1 },
		{ "anthropic-key", QT_TRANSLATE_NOOP("SecretScanner", "Anthropic API key"), QRegularExpression(QStringLiteral("\\b(sk-ant-[A-Za-z0-9_-]{20,})")), 1 },
		{ "openai-key", QT_TRANSLATE_NOOP("SecretScanner", "OpenAI API key"), QRegularExpression(QStringLiteral("\\b(sk-(?:proj-|svcacct-)?[A-Za-z0-9_-]{32,})")), 1 },
		{ "npm-token", QT_TRANSLATE_NOOP("SecretScanner", "npm token"), QRegularExpression(QStringLiteral("\\b(npm_[A-Za-z0-9]{36})\\b")), 1 },
		{ "pypi-token", QT_TRANSLATE_NOOP("SecretScanner", "PyPI token"), QRegularExpression(QStringLiteral("\\b(pypi-AgEIcHlwaS5vcmc[A-Za-z0-9_-]{50,})")), 1 },
		{ "jwt", QT_TRANSLATE_NOOP("SecretScanner", "JSON Web Token"),
			QRegularExpression(QStringLiteral("\\b(eyJ[A-Za-z0-9_-]{10,}\\.eyJ[A-Za-z0-9_-]{10,}\\.[A-Za-z0-9_-]{10,})")), 1 },
		{ "url-password", QT_TRANSLATE_NOOP("SecretScanner", "Password in a URL"),
			QRegularExpression(QStringLiteral("[A-Za-z][A-Za-z0-9+.-]*://[^\\s:/@'\"]+:([^\\s@/'\"]{3,})@")), 1 },
	};
	return list;
}

// password = "…", "apiKey": "…", client_secret: '…'
const QRegularExpression &assignment()
{
	static const QRegularExpression re(QStringLiteral(
		"(?i)\\b([A-Za-z0-9_.-]*(?:password|passwd|pwd|secret|token|api[_-]?key|apikey|access[_-]?key|private[_-]?key|auth[_-]?key|credential)[A-Za-z0-9_.-]*)['\"]?"
		"\\s*(?::=|==|=>|=|:)\\s*['\"]([^'\"\\s]{8,})['\"]"));
	return re;
}

// .env style: API_TOKEN=abc123… (no quotes)
const QRegularExpression &envAssignment()
{
	static const QRegularExpression re(QStringLiteral(
		"^\\s*(?:export\\s+)?([A-Za-z0-9_]*(?:PASSWORD|PASSWD|SECRET|TOKEN|API_KEY|APIKEY|ACCESS_KEY|PRIVATE_KEY|CREDENTIAL)[A-Za-z0-9_]*)\\s*=\\s*([^\\s'\"#]{8,})\\s*$"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

bool looksLikePlaceholder(const QString &value)
{
	static const QStringList hints = { QStringLiteral("your"), QStringLiteral("example"), QStringLiteral("changeme"), QStringLiteral("change_me"),
		QStringLiteral("xxx"), QStringLiteral("placeholder"), QStringLiteral("dummy"), QStringLiteral("redacted"), QStringLiteral("<"), QStringLiteral("${"),
		QStringLiteral("{{"), QStringLiteral("$("), QStringLiteral("process.env"), QStringLiteral("os.environ"), QStringLiteral("getenv"), QStringLiteral("***"),
		QStringLiteral("•"), QStringLiteral("password"), QStringLiteral("secret"), QStringLiteral("token") };
	const QString lower = value.toLower();
	for (const QString &h : hints) {
		if (lower.contains(h)) {
			return true;
		}
	}
	// A run of one character ("aaaaaaaa", "00000000") is not a secret.
	return QString(value).remove(value.at(0)).isEmpty();
}

QString variableBefore(const QString &line, int column)
{
	static const QRegularExpression name(QStringLiteral("([A-Za-z_][A-Za-z0-9_.-]*)['\"]?\\s*(?::=|=>|=|:)\\s*['\"]?$"));
	const QRegularExpressionMatch m = name.match(line.left(column));
	return m.hasMatch() ? m.captured(1) : QString();
}

} // namespace

double entropy(const QString &text)
{
	if (text.isEmpty()) {
		return 0;
	}
	QHash<QChar, int> counts;
	for (const QChar c : text) {
		counts[c]++;
	}
	double bits = 0;
	for (int n : std::as_const(counts)) {
		const double p = double(n) / text.size();
		bits -= p * std::log2(p);
	}
	return bits;
}

QList<Finding> scan(const QString &text)
{
	QList<Finding> out;
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (int ln = 0; ln < lines.size(); ++ln) {
		const QString &line = lines.at(ln);
		if (line.size() > 4000 || line.contains(QLatin1String("ryte:ignore-secret"))) {
			continue; // minified or marked as not a secret
		}
		QList<QPair<int, int>> taken; // columns already reported on this line
		const auto overlaps = [&taken](int start, int end) {
			for (const auto &t : std::as_const(taken)) {
				if (start < t.second && end > t.first) {
					return true;
				}
			}
			return false;
		};
		const auto add = [&](const char *id, const char *name, int column, const QString &value, const QString &variable) {
			taken << qMakePair(column, column + int(value.size()));
			out << Finding { ln, column, int(value.size()), QString::fromLatin1(id), QCoreApplication::translate("SecretScanner", name), value,
				variable.isEmpty() ? variableBefore(line, column) : variable };
		};
		for (const Rule &rule : rules()) {
			auto it = rule.pattern.globalMatch(line);
			while (it.hasNext()) {
				const QRegularExpressionMatch m = it.next();
				const int start = int(m.capturedStart(rule.group));
				const QString value = m.captured(rule.group);
				if (overlaps(start, start + int(value.size()))) {
					continue;
				}
				if (QLatin1String(rule.id) == QLatin1String("url-password") && looksLikePlaceholder(value)) {
					continue;
				}
				add(rule.id, rule.name, start, value, QString());
			}
		}
		// Named values: only random-looking ones, so "password = 'hunter2hunter2'" in a test fixture
		// with a dictionary word still shows, but labels and placeholders don't.
		for (const QRegularExpression *re : { &assignment(), &envAssignment() }) {
			auto it = re->globalMatch(line);
			while (it.hasNext()) {
				const QRegularExpressionMatch m = it.next();
				const QString value = m.captured(2);
				const int start = int(m.capturedStart(2));
				if (overlaps(start, start + int(value.size())) || looksLikePlaceholder(value) || entropy(value) < 3.0) {
					continue;
				}
				add("generic-secret", QT_TRANSLATE_NOOP("SecretScanner", "Hard-coded secret"), start, value, m.captured(1));
			}
		}
	}
	return out;
}

QStringList scanDiff(const QString &diff, const QStringList &ignoreGlobs)
{
	static const QRegularExpression hunk(QStringLiteral("^@@ -\\d+(?:,\\d+)? \\+(\\d+)"));
	QStringList out;
	QString file;
	int line = 0;
	for (const QString &l : diff.split(QLatin1Char('\n'))) {
		if (l.startsWith(QLatin1String("+++ "))) {
			file = l.mid(4).startsWith(QLatin1String("b/")) ? l.mid(6) : QString();
			continue;
		}
		if (const QRegularExpressionMatch m = hunk.match(l); m.hasMatch()) {
			line = m.captured(1).toInt();
			continue;
		}
		if (!l.startsWith(QLatin1Char('+')) || file.isEmpty()) {
			continue;
		}
		if (!isIgnored(file, ignoreGlobs)) {
			for (const Finding &f : scan(l.mid(1))) {
				out << QStringLiteral("%1:%2  %3").arg(file).arg(line).arg(f.name);
			}
		}
		++line;
	}
	return out;
}

QStringList ignoreGlobs(const QString &root)
{
	QStringList globs;
	QFile f(root + QStringLiteral("/.ryte/secrets-ignore"));
	if (!f.open(QIODevice::ReadOnly)) {
		return globs;
	}
	for (const QByteArray &raw : f.readAll().split('\n')) {
		const QString line = QString::fromUtf8(raw).trimmed();
		if (!line.isEmpty() && !line.startsWith(QLatin1Char('#'))) {
			globs << line;
		}
	}
	return globs;
}

bool isIgnored(const QString &relativePath, const QStringList &globs)
{
	for (const QString &glob : globs) {
		// "tests/**" or "*.snap": a glob matches the whole path or, without a slash, the file name.
		const QString pattern = QRegularExpression::wildcardToRegularExpression(glob, QRegularExpression::UnanchoredWildcardConversion);
		const QRegularExpression re(QStringLiteral("^") + pattern + QStringLiteral("$"));
		const QString target = glob.contains(QLatin1Char('/')) ? relativePath : relativePath.section(QLatin1Char('/'), -1);
		if (re.match(target).hasMatch() || (glob.endsWith(QLatin1String("/**")) && relativePath.startsWith(glob.chopped(2)))) {
			return true;
		}
	}
	return false;
}

QString masked(const QString &value)
{
	return QString(qMin(int(value.size()), 24), QChar(0x2022));
}

} // namespace SecretScanner
