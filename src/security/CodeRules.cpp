#include "security/CodeRules.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace CodeRules {

namespace {

struct Rule
{
	const char *id;
	QStringList languages; // empty: every language
	QRegularExpression pattern;
	const char *title;
	const char *why;
	const char *fix; // code, not translated
	QRegularExpression unless = QRegularExpression(); // not when the line also matches this
	QRegularExpression only = QRegularExpression();   // only when the line also matches this
};

const QStringList kJs { QStringLiteral("javascript"), QStringLiteral("typescript"), QStringLiteral("javascriptreact"), QStringLiteral("typescriptreact"),
	QStringLiteral("vue"), QStringLiteral("svelte"), QStringLiteral("html") };
const QStringList kPython { QStringLiteral("python") };
const QStringList kC { QStringLiteral("c"), QStringLiteral("cpp"), QStringLiteral("objective-c"), QStringLiteral("objective-cpp") };

QRegularExpression re(const char *pattern, bool caseless = false)
{
	return QRegularExpression(QString::fromLatin1(pattern), caseless ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
}

const QList<Rule> &rules()
{
	static const QList<Rule> list = {
		{ "python-sql-string", kPython,
			re("\\.execute(?:many)?\\(\\s*(?:f[\"']|[\"'][^\"']*\\b(?:select|insert|update|delete)\\b[^\"']*[\"']\\s*(?:\\+|%|\\.format))", true),
			QT_TRANSLATE_NOOP("CodeRules", "SQL built from strings"),
			QT_TRANSLATE_NOOP("CodeRules", "Values put into the SQL text can change the query (SQL injection)."),
			"cursor.execute(\"SELECT * FROM users WHERE id = %s\", (user_id,))" },
		{ "js-sql-string", kJs,
			re("\\.(?:query|execute|raw)\\(\\s*(?:`[^`]*\\$\\{|[\"'][^\"']*\\b(?:select|insert|update|delete)\\b[^\"']*[\"']\\s*\\+)", true),
			QT_TRANSLATE_NOOP("CodeRules", "SQL built from strings"),
			QT_TRANSLATE_NOOP("CodeRules", "Values put into the SQL text can change the query (SQL injection)."),
			"db.query(\"SELECT * FROM users WHERE id = $1\", [userId])" },
		{ "java-sql-string", { QStringLiteral("java"), QStringLiteral("kotlin") },
			re("\\.(?:executeQuery|executeUpdate|execute)\\(\\s*\"[^\"]*\"\\s*\\+"),
			QT_TRANSLATE_NOOP("CodeRules", "SQL built from strings"),
			QT_TRANSLATE_NOOP("CodeRules", "Values put into the SQL text can change the query (SQL injection)."),
			"PreparedStatement s = c.prepareStatement(\"SELECT * FROM users WHERE id = ?\"); s.setInt(1, id);" },
		{ "python-eval", kPython, re("(?<![.\\w])(?:eval|exec)\\s*\\("),
			QT_TRANSLATE_NOOP("CodeRules", "eval / exec"),
			QT_TRANSLATE_NOOP("CodeRules", "Running text as code runs whatever an attacker manages to put in it."),
			"ast.literal_eval(text)" },
		{ "js-eval", kJs, re("(?<![.\\w])eval\\s*\\(|\\bnew\\s+Function\\s*\\("),
			QT_TRANSLATE_NOOP("CodeRules", "eval / new Function"),
			QT_TRANSLATE_NOOP("CodeRules", "Running text as code runs whatever an attacker manages to put in it."),
			"JSON.parse(text)" },
		{ "python-pickle", kPython, re("\\b(?:c?[Pp]ickle|dill)\\.loads?\\("),
			QT_TRANSLATE_NOOP("CodeRules", "Unpickling data"),
			QT_TRANSLATE_NOOP("CodeRules", "Loading a pickle can run any code the data asks for; never load one from an untrusted source."),
			"json.loads(data)" },
		{ "python-yaml-load", kPython, re("\\byaml\\.(?:load|load_all)\\("),
			QT_TRANSLATE_NOOP("CodeRules", "yaml.load without the safe loader"),
			QT_TRANSLATE_NOOP("CodeRules", "The full loader can build arbitrary Python objects from the document."),
			"yaml.safe_load(text)", re("SafeLoader|CSafeLoader") },
		{ "python-shell-true", kPython, re("\\bshell\\s*=\\s*True\\b"),
			QT_TRANSLATE_NOOP("CodeRules", "shell=True"),
			QT_TRANSLATE_NOOP("CodeRules", "The command goes through the shell, so a value with ; or $( ) in it runs other commands."),
			"subprocess.run([\"git\", \"log\", name])" },
		{ "python-os-system", kPython, re("\\bos\\.(?:system|popen)\\s*\\("),
			QT_TRANSLATE_NOOP("CodeRules", "os.system / os.popen"),
			QT_TRANSLATE_NOOP("CodeRules", "The command goes through the shell, so a value with ; or $( ) in it runs other commands."),
			"subprocess.run([\"git\", \"log\", name])" },
		{ "js-inner-html", kJs, re("\\.(?:inner|outer)HTML\\s*\\+?=(?!=)|\\bdangerouslySetInnerHTML\\b|\\bdocument\\.write(?:ln)?\\s*\\("),
			QT_TRANSLATE_NOOP("CodeRules", "HTML from a string"),
			QT_TRANSLATE_NOOP("CodeRules", "Text that reaches the page as HTML can run script in it (cross-site scripting)."),
			"element.textContent = text" },
		{ "c-unsafe-copy", kC, re("\\b(?:strcpy|strcat|gets|sprintf|vsprintf)\\s*\\("),
			QT_TRANSLATE_NOOP("CodeRules", "Unbounded string function"),
			QT_TRANSLATE_NOOP("CodeRules", "It writes past the end of the buffer when the text is longer than expected (buffer overflow)."),
			"snprintf(buffer, sizeof buffer, \"%s\", text)" },
		{ "weak-password-hash", {},
			re("hashlib\\.(?:md5|sha1)\\b|createHash\\(\\s*['\"](?:md5|sha1)['\"]|MessageDigest\\.getInstance\\(\\s*\"(?:MD5|SHA-?1)\"|\\b(?:md5|sha1)\\s*\\(", true),
			QT_TRANSLATE_NOOP("CodeRules", "Fast hash for a password"),
			QT_TRANSLATE_NOOP("CodeRules", "MD5 and SHA-1 are fast to brute-force; stolen password hashes are cracked quickly."),
			"argon2.PasswordHasher().hash(password)", QRegularExpression(),
			re("pass(?:word|wd)?\\b|pwd", true) },
		{ "tls-verify-off", {},
			re("\\bverify\\s*=\\s*False\\b|rejectUnauthorized\\s*:\\s*false|InsecureSkipVerify\\s*:\\s*true|NODE_TLS_REJECT_UNAUTHORIZED\\s*=\\s*['\"]?0|"
			   "CURLOPT_SSL_VERIFY(?:PEER|HOST)\\s*,\\s*(?:0|false)|ServerCertificateValidationCallback\\s*=.*=>\\s*true|setHostnameVerifier\\(.*ALLOW_ALL"),
			QT_TRANSLATE_NOOP("CodeRules", "Certificate checks turned off"),
			QT_TRANSLATE_NOOP("CodeRules", "Without checking the certificate anyone on the network can read and change the traffic."),
			"requests.get(url, verify=\"/path/to/ca.pem\")" },
	};
	return list;
}

bool isComment(const QString &line)
{
	const QString t = line.trimmed();
	return t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1String("//")) || t.startsWith(QLatin1Char('*')) || t.startsWith(QLatin1String("/*"))
		|| t.startsWith(QLatin1String("--"));
}

} // namespace

QStringList ruleIds()
{
	QStringList out;
	for (const Rule &r : rules()) {
		out << QString::fromLatin1(r.id);
	}
	return out;
}

QList<Finding> scan(const QString &text, const QString &languageId, const QStringList &disabledRules)
{
	QList<const Rule *> active;
	for (const Rule &r : rules()) {
		if ((r.languages.isEmpty() || r.languages.contains(languageId)) && !disabledRules.contains(QString::fromLatin1(r.id))) {
			active << &r;
		}
	}
	QList<Finding> out;
	if (active.isEmpty()) {
		return out;
	}
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (int ln = 0; ln < lines.size(); ++ln) {
		const QString &line = lines.at(ln);
		if (line.size() > 2000 || isComment(line) || line.contains(QLatin1String("ryte:ignore-security"))) {
			continue;
		}
		for (const Rule *r : std::as_const(active)) {
			const QRegularExpressionMatch m = r->pattern.match(line);
			if (!m.hasMatch() || (r->unless.isValid() && !r->unless.pattern().isEmpty() && r->unless.match(line).hasMatch())
				|| (!r->only.pattern().isEmpty() && !r->only.match(line).hasMatch())) {
				continue;
			}
			out << Finding { ln, int(m.capturedStart()), int(m.capturedLength()), QString::fromLatin1(r->id), QCoreApplication::translate("CodeRules", r->title),
				QCoreApplication::translate("CodeRules", r->why), QString::fromLatin1(r->fix) };
		}
	}
	return out;
}

} // namespace CodeRules
