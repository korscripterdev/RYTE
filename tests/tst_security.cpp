#include "security/CodeRules.h"
#include "security/Dependencies.h"
#include "security/SecretScanner.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

namespace {

// Test keys are put together at run time so this file itself holds nothing that looks like one.
QString fake(const char *prefix, int length, QChar fill = QLatin1Char('A'))
{
	QString s = QString::fromLatin1(prefix);
	const QString alphabet = QStringLiteral("Q7xK2mP9vL4nR8wT3yB6cZ1dF5gH0jS");
	for (int i = 0; s.size() < length; ++i) {
		s += fill == QLatin1Char('A') ? alphabet.at(i % alphabet.size()) : fill;
	}
	return s;
}

QStringList rules(const QList<SecretScanner::Finding> &findings)
{
	QStringList out;
	for (const auto &f : findings) {
		out << f.rule;
	}
	return out;
}

} // namespace

class TestSecurity : public QObject
{
	Q_OBJECT

private slots:
	void providerKeys_data()
	{
		QTest::addColumn<QString>("line");
		QTest::addColumn<QString>("rule");
		QTest::newRow("aws") << QStringLiteral("key = \"%1\"").arg(fake("AKIA", 20).toUpper()) << QStringLiteral("aws-access-key");
		QTest::newRow("github") << QStringLiteral("token: %1").arg(fake("ghp_", 40)) << QStringLiteral("github-token");
		QTest::newRow("gitlab") << QStringLiteral("GL=%1").arg(fake("glpat-", 26)) << QStringLiteral("gitlab-token");
		QTest::newRow("slack") << QStringLiteral("x = '%1'").arg(fake("xoxb-", 30)) << QStringLiteral("slack-token");
		QTest::newRow("stripe") << QStringLiteral("stripe.api_key = \"%1\"").arg(fake("sk_live_", 32)) << QStringLiteral("stripe-key");
		QTest::newRow("google") << QStringLiteral("const k = \"%1\";").arg(fake("AIza", 39)) << QStringLiteral("google-api-key");
		QTest::newRow("anthropic") << QStringLiteral("ANTHROPIC = '%1'").arg(fake("sk-ant-", 60)) << QStringLiteral("anthropic-key");
		QTest::newRow("openai") << QStringLiteral("client = OpenAI(api_key=\"%1\")").arg(fake("sk-proj-", 60)) << QStringLiteral("openai-key");
		QTest::newRow("private key") << QStringLiteral("-----BEGIN RSA PRIVATE KEY-----") << QStringLiteral("private-key");
		QTest::newRow("url password") << QStringLiteral("DB=postgres://app:%1@db:5432/x").arg(fake("", 14)) << QStringLiteral("url-password");
	}

	void providerKeys()
	{
		QFETCH(QString, line);
		QFETCH(QString, rule);
		const QList<SecretScanner::Finding> found = SecretScanner::scan(line);
		QVERIFY2(rules(found).contains(rule), qPrintable(rules(found).join(QLatin1Char(',')) + QStringLiteral(" in ") + line));
		for (const auto &f : found) {
			QCOMPARE(line.mid(f.column, f.length), f.value); // the range is the secret itself
		}
	}

	void anthropicIsNotAlsoOpenAI()
	{
		const QList<SecretScanner::Finding> found = SecretScanner::scan(QStringLiteral("k = '%1'").arg(fake("sk-ant-", 60)));
		QCOMPARE(found.size(), 1);
	}

	void namedSecrets()
	{
		const QString random = fake("", 24);
		const QList<SecretScanner::Finding> found = SecretScanner::scan(QStringLiteral("DB_PASSWORD=%1\nconfig = {\"client_secret\": \"%2\"}").arg(random, random));
		QCOMPARE(found.size(), 2);
		QCOMPARE(found.at(0).line, 0);
		QCOMPARE(found.at(0).variable, QStringLiteral("DB_PASSWORD"));
		QCOMPARE(found.at(1).line, 1);
		QCOMPARE(found.at(1).variable, QStringLiteral("client_secret"));
		QCOMPARE(found.at(1).rule, QStringLiteral("generic-secret"));
	}

	void notSecrets_data()
	{
		QTest::addColumn<QString>("text");
		QTest::newRow("label") << QStringLiteral("password = \"Password:\"");
		QTest::newRow("placeholder") << QStringLiteral("API_KEY=your-api-key-here");
		QTest::newRow("env read") << QStringLiteral("token = os.environ[\"GITHUB_TOKEN\"]");
		QTest::newRow("template") << QStringLiteral("secret: \"${{ secrets.DEPLOY_KEY }}\"");
		QTest::newRow("low entropy") << QStringLiteral("password = \"aaaaaaaaaaaa\"");
		QTest::newRow("short") << QStringLiteral("pwd = \"abc\"");
		QTest::newRow("ignored line") << QStringLiteral("key = \"%1\" // ryte:ignore-secret").arg(fake("AKIA", 20).toUpper());
		QTest::newRow("url placeholder") << QStringLiteral("postgres://user:password@localhost/db");
		QTest::newRow("prose") << QStringLiteral("The token is checked before the secret key is used.");
	}

	void notSecrets()
	{
		QFETCH(QString, text);
		const QList<SecretScanner::Finding> found = SecretScanner::scan(text);
		QVERIFY2(found.isEmpty(), qPrintable(rules(found).join(QLatin1Char(','))));
	}

	void diffAddedLinesOnly()
	{
		const QString key = fake("ghp_", 40);
		const QString diff = QStringLiteral("diff --git a/app.py b/app.py\n--- a/app.py\n+++ b/app.py\n@@ -10,0 +11,2 @@ def main():\n+x = 1\n+TOKEN = \"%1\"\n"
											"diff --git a/old.py b/old.py\n--- a/old.py\n+++ /dev/null\n@@ -1 +0,0 @@\n-TOKEN = \"%1\"\n"
											"diff --git a/tests/k.py b/tests/k.py\n+++ b/tests/k.py\n@@ -0,0 +1 @@\n+K = \"%1\"\n").arg(key);
		const QStringList found = SecretScanner::scanDiff(diff, { QStringLiteral("tests/**") });
		QCOMPARE(found.size(), 1); // removed lines and ignored paths don't count
		QVERIFY2(found.first().startsWith(QLatin1String("app.py:12")), qPrintable(found.first()));
	}

	void entropy()
	{
		QVERIFY(SecretScanner::entropy(QStringLiteral("aaaaaaaa")) < 0.1);
		QVERIFY(SecretScanner::entropy(fake("", 32)) > 3.5);
	}

	void ignoreGlobs()
	{
		const QStringList globs { QStringLiteral("tests/**"), QStringLiteral("*.snap"), QStringLiteral("docs/example.env") };
		QVERIFY(SecretScanner::isIgnored(QStringLiteral("tests/fixtures/keys.py"), globs));
		QVERIFY(SecretScanner::isIgnored(QStringLiteral("src/__snapshots__/a.snap"), globs));
		QVERIFY(SecretScanner::isIgnored(QStringLiteral("docs/example.env"), globs));
		QVERIFY(!SecretScanner::isIgnored(QStringLiteral("src/config.py"), globs));
	}
	// ---- Built-in code rules -----------------------------------------------------------------

	void codeRules_data()
	{
		QTest::addColumn<QString>("language");
		QTest::addColumn<QString>("line");
		QTest::addColumn<QString>("rule"); // empty: nothing to report
		QTest::newRow("py sql f-string") << "python" << "cur.execute(f\"SELECT * FROM t WHERE id = {uid}\")" << "python-sql-string";
		QTest::newRow("py sql concat") << "python" << "cur.execute(\"DELETE FROM t WHERE id=\" + uid)" << "python-sql-string";
		QTest::newRow("py sql params") << "python" << "cur.execute(\"SELECT * FROM t WHERE id = %s\", (uid,))" << "";
		QTest::newRow("js sql template") << "typescript" << "await db.query(`SELECT * FROM t WHERE id = ${id}`)" << "js-sql-string";
		QTest::newRow("js sql params") << "javascript" << "db.query(\"SELECT 1 WHERE id = $1\", [id])" << "";
		QTest::newRow("java sql") << "java" << "st.executeQuery(\"SELECT * FROM t WHERE n='\" + name + \"'\");" << "java-sql-string";
		QTest::newRow("py eval") << "python" << "value = eval(text)" << "python-eval";
		QTest::newRow("py method eval") << "python" << "model.eval()" << "";
		QTest::newRow("js new Function") << "javascript" << "const f = new Function(\"a\", body);" << "js-eval";
		QTest::newRow("pickle") << "python" << "obj = pickle.loads(data)" << "python-pickle";
		QTest::newRow("yaml load") << "python" << "cfg = yaml.load(f)" << "python-yaml-load";
		QTest::newRow("yaml safe loader") << "python" << "cfg = yaml.load(f, Loader=yaml.SafeLoader)" << "";
		QTest::newRow("shell true") << "python" << "subprocess.run(cmd, shell=True)" << "python-shell-true";
		QTest::newRow("os.system") << "python" << "os.system(\"rm -rf \" + path)" << "python-os-system";
		QTest::newRow("innerHTML") << "javascript" << "el.innerHTML = html;" << "js-inner-html";
		QTest::newRow("innerHTML compare") << "javascript" << "if (el.innerHTML === '') {}" << "";
		QTest::newRow("react") << "typescriptreact" << "<div dangerouslySetInnerHTML={{ __html: x }} />" << "js-inner-html";
		QTest::newRow("strcpy") << "c" << "strcpy(dst, src);" << "c-unsafe-copy";
		QTest::newRow("strncpy") << "c" << "strncpy(dst, src, n);" << "";
		QTest::newRow("md5 password") << "python" << "h = hashlib.md5(password.encode()).hexdigest()" << "weak-password-hash";
		QTest::newRow("md5 checksum") << "python" << "h = hashlib.md5(data).hexdigest()" << "";
		QTest::newRow("requests verify") << "python" << "requests.get(url, verify=False)" << "tls-verify-off";
		QTest::newRow("node tls") << "javascript" << "https.request({ rejectUnauthorized: false })" << "tls-verify-off";
		QTest::newRow("go tls") << "go" << "tls.Config{InsecureSkipVerify: true}" << "tls-verify-off";
		QTest::newRow("comment") << "python" << "# eval(text) is not used here" << "";
		QTest::newRow("ignored") << "python" << "eval(expr)  # ryte:ignore-security" << "";
		QTest::newRow("other language") << "go" << "eval(x)" << "";
	}

	void codeRules()
	{
		QFETCH(QString, language);
		QFETCH(QString, line);
		QFETCH(QString, rule);
		const QList<CodeRules::Finding> found = CodeRules::scan(line, language);
		QStringList ids;
		for (const auto &f : found) {
			ids << f.rule;
			QVERIFY(!f.title.isEmpty() && !f.why.isEmpty() && !f.fix.isEmpty());
		}
		if (rule.isEmpty()) {
			QVERIFY2(ids.isEmpty(), qPrintable(ids.join(QLatin1Char(','))));
		} else {
			QVERIFY2(ids.contains(rule), qPrintable(ids.join(QLatin1Char(','))));
		}
	}

	void codeRulesCanBeTurnedOff()
	{
		QVERIFY(CodeRules::scan(QStringLiteral("eval(x)"), QStringLiteral("python"), { QStringLiteral("python-eval") }).isEmpty());
		QVERIFY(CodeRules::ruleIds().contains(QStringLiteral("tls-verify-off")));
	}
	// ---- Lock files and OSV -------------------------------------------------------------------

	static QStringList specs(const QList<Dependencies::Package> &packages)
	{
		QStringList out;
		for (const auto &p : packages) {
			out << p.ecosystem + QLatin1Char(':') + p.name + QLatin1Char('@') + p.version;
		}
		return out;
	}

	void npmLockV3()
	{
		const QString text = QStringLiteral("{\n \"lockfileVersion\": 3,\n \"packages\": {\n  \"\": {\"dependencies\": {\"lodash\": \"^4\"}},\n"
											"  \"node_modules/lodash\": {\"version\": \"4.17.20\"},\n"
											"  \"node_modules/@babel/core\": {\"version\": \"7.0.0\"},\n"
											"  \"node_modules/a/node_modules/lodash\": {\"version\": \"3.10.1\"},\n"
											"  \"packages/app\": {\"version\": \"1.0.0\"}\n }\n}");
		const QList<Dependencies::Package> p = Dependencies::parseLockText(QStringLiteral("package-lock.json"), text);
		QCOMPARE(specs(p).size(), 3);
		QVERIFY(specs(p).contains(QStringLiteral("npm:lodash@4.17.20")));
		QVERIFY(specs(p).contains(QStringLiteral("npm:@babel/core@7.0.0")));
		QVERIFY(specs(p).contains(QStringLiteral("npm:lodash@3.10.1")));
		for (const auto &pkg : p) {
			if (pkg.version == QLatin1String("4.17.20")) {
				QCOMPARE(pkg.line, 4);
			}
		}
	}

	void pnpmLock()
	{
		const QString v6 = QStringLiteral("lockfileVersion: '6.0'\npackages:\n\n  /lodash@4.17.21:\n    resolution: {}\n  /@types/node@20.1.0:\n    dev: true\n"
										  "  /react-dom@18.2.0(react@18.2.0):\n    dev: false\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("pnpm-lock.yaml"), v6)),
			(QStringList { QStringLiteral("npm:lodash@4.17.21"), QStringLiteral("npm:@types/node@20.1.0"), QStringLiteral("npm:react-dom@18.2.0") }));
		const QString v9 = QStringLiteral("lockfileVersion: '9.0'\nimporters:\n  .:\n    dependencies:\n      x:\n        version: 1.0.0\npackages:\n\n  '@scope/x@1.0.0':\n    resolution: {}\n  y@2.0.0:\n    resolution: {}\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("pnpm-lock.yaml"), v9)), (QStringList { QStringLiteral("npm:@scope/x@1.0.0"), QStringLiteral("npm:y@2.0.0") }));
	}

	void yarnLock()
	{
		const QString classic = QStringLiteral("# yarn lockfile v1\n\n\"@babel/code-frame@^7.0.0\", \"@babel/code-frame@^7.10.4\":\n  version \"7.12.13\"\n  resolved \"x\"\n\nleft-pad@^1.3.0:\n  version \"1.3.0\"\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("yarn.lock"), classic)),
			(QStringList { QStringLiteral("npm:@babel/code-frame@7.12.13"), QStringLiteral("npm:left-pad@1.3.0") }));
		const QString berry = QStringLiteral("__metadata:\n  version: 6\n\n\"lodash@npm:^4.17.0\":\n  version: 4.17.21\n  resolution: \"lodash@npm:4.17.21\"\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("yarn.lock"), berry)), QStringList { QStringLiteral("npm:lodash@4.17.21") });
	}

	void pythonLocks()
	{
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("requirements.txt"), QStringLiteral("# comment\nDjango==3.2.0\nrequests[socks] == 2.25.0 ; python_version > '3'\nflask>=2\n"))),
			(QStringList { QStringLiteral("PyPI:django@3.2.0"), QStringLiteral("PyPI:requests@2.25.0") }));
		const QString poetry = QStringLiteral("[[package]]\nname = \"Jinja2\"\nversion = \"2.11.2\"\n\n[package.dependencies]\nMarkupSafe = \">=0.23\"\n\n[[package]]\nname = \"markupsafe\"\nversion = \"1.1.1\"\n\n[metadata]\ncontent-hash = \"x\"\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("poetry.lock"), poetry)), (QStringList { QStringLiteral("PyPI:jinja2@2.11.2"), QStringLiteral("PyPI:markupsafe@1.1.1") }));
	}

	void cargoGoComposer()
	{
		const QString cargo = QStringLiteral("[[package]]\nname = \"myapp\"\nversion = \"0.1.0\"\n\n[[package]]\nname = \"smallvec\"\nversion = \"1.6.0\"\nsource = \"registry+https://github.com/rust-lang/crates.io-index\"\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("Cargo.lock"), cargo)), QStringList { QStringLiteral("crates.io:smallvec@1.6.0") });
		const QString gosum = QStringLiteral("golang.org/x/net v0.7.0 h1:abc=\ngolang.org/x/net v0.7.0/go.mod h1:def=\ngithub.com/a/b v1.2.3+incompatible h1:x=\n");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("go.sum"), gosum)), (QStringList { QStringLiteral("Go:golang.org/x/net@0.7.0"), QStringLiteral("Go:github.com/a/b@1.2.3") }));
		const QString composer = QStringLiteral("{\"packages\": [{\"name\": \"guzzlehttp/guzzle\", \"version\": \"v7.4.0\"}], \"packages-dev\": []}");
		QCOMPARE(specs(Dependencies::parseLockText(QStringLiteral("composer.lock"), composer)), QStringList { QStringLiteral("Packagist:guzzlehttp/guzzle@7.4.0") });
	}

	void osvRecord()
	{
		const QJsonObject osv {
			{ "id", "GHSA-xxxx-yyyy-zzzz" }, { "aliases", QJsonArray { "CVE-2021-23337" } }, { "summary", "Command injection in lodash" },
			{ "database_specific", QJsonObject { { "severity", "HIGH" } } },
			{ "affected", QJsonArray {
				QJsonObject { { "package", QJsonObject { { "ecosystem", "npm" }, { "name", "lodash" } } },
					{ "ranges", QJsonArray { QJsonObject { { "type", "SEMVER" }, { "events", QJsonArray { QJsonObject { { "introduced", "0" } }, QJsonObject { { "fixed", "4.17.21" } } } } } } } },
				QJsonObject { { "package", QJsonObject { { "ecosystem", "npm" }, { "name", "lodash-es" } } },
					{ "ranges", QJsonArray { QJsonObject { { "events", QJsonArray { QJsonObject { { "fixed", "4.17.99" } } } } } } } } } },
			{ "references", QJsonArray { QJsonObject { { "type", "WEB" }, { "url", "https://a" } }, QJsonObject { { "type", "ADVISORY" }, { "url", "https://b" } } } },
		};
		const Dependencies::Vulnerability v = Dependencies::parseVulnerability(osv, QStringLiteral("npm"), QStringLiteral("lodash"));
		QCOMPARE(v.id, QStringLiteral("GHSA-xxxx-yyyy-zzzz"));
		QCOMPARE(v.aliases, QStringList { QStringLiteral("CVE-2021-23337") });
		QCOMPARE(v.severity, QStringLiteral("high"));
		QCOMPARE(v.fixedVersions, QStringList { QStringLiteral("4.17.21") }); // not lodash-es's
		QCOMPARE(v.url, QStringLiteral("https://b"));
		QVERIFY(Dependencies::severityRank(QStringLiteral("critical")) > Dependencies::severityRank(QStringLiteral("moderate")));
		const Dependencies::Vulnerability bare = Dependencies::parseVulnerability(QJsonObject { { "id", "PYSEC-1" }, { "details", "First line\nmore" } }, QStringLiteral("PyPI"), QStringLiteral("x"));
		QCOMPARE(bare.summary, QStringLiteral("First line"));
		QVERIFY(bare.severity.isEmpty());
		QCOMPARE(bare.url, QStringLiteral("https://osv.dev/vulnerability/PYSEC-1"));
	}
};

QTEST_GUILESS_MAIN(TestSecurity)
#include "tst_security.moc"
