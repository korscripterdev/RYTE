#include "websec/ExposeScan.h"
#include "websec/InjectScan.h"
#include "websec/MisconfigScan.h"
#include "websec/SqlScan.h"
#include "websec/XssScan.h"

#include <QNetworkCookie>
#include <QTest>
#include <QUrl>

using namespace Xss;

class TestWebSec : public QObject
{
	Q_OBJECT

private slots:
	void mutationsCoverEveryParam()
	{
		const QUrl url(QStringLiteral("https://example.test/p?a=1&b=2"));
		const QStringList probes { QStringLiteral("<MARK>"), QStringLiteral("x=MARK") };
		const auto muts = buildMutations(url, probes);
		QCOMPARE(muts.size(), 4); // 2 params x 2 probes

		// Every mutation keeps the other params untouched and only replaces its own.
		for (const auto &m : muts) {
			QVERIFY(m.payload.contains(m.marker));       // marker substituted in
			QVERIFY(!m.payload.contains("MARK"));         // template placeholder gone
			QVERIFY(m.url.query().contains(m.marker));    // injected into the URL
			QVERIFY(m.param == QLatin1String("a") || m.param == QLatin1String("b"));
		}
		// Markers are unique so reflections can be told apart.
		QSet<QString> markers;
		for (const auto &m : muts) markers.insert(m.marker);
		QCOMPARE(markers.size(), muts.size());
	}

	void noQueryNoMutations()
	{
		QVERIFY(buildMutations(QUrl(QStringLiteral("https://example.test/p")), probes()).isEmpty());
	}

	void classifyDetectsUnescapedReflection()
	{
		const QString marker = QStringLiteral("rx0z");
		const QString payload = QStringLiteral("<%1>").arg(marker); // "<rx0z>"
		// Payload echoed verbatim -> vulnerable.
		QCOMPARE(classify(QStringLiteral("<p><rx0z></p>"), marker, payload), Verdict::Vulnerable);
		// Brackets entity-encoded, marker survives -> escaped (safe).
		QCOMPARE(classify(QStringLiteral("<p>&lt;rx0z&gt;</p>"), marker, payload), Verdict::Escaped);
		// Marker absent -> not reflected.
		QCOMPARE(classify(QStringLiteral("<p>nothing here</p>"), marker, payload), Verdict::NotReflected);
	}

	void sqlErrorSignatureDetected()
	{
		QVERIFY(Sql::looksLikeSqlError(QStringLiteral("Warning: mysql_fetch_array() expects parameter 1")));
		QVERIFY(Sql::looksLikeSqlError(QStringLiteral("You have an error in your SQL syntax near ''")));
		QVERIFY(Sql::looksLikeSqlError(QStringLiteral("ORA-00933: SQL command not properly ended")));
		QVERIFY(!Sql::looksLikeSqlError(QStringLiteral("<html>Welcome back, user 5</html>")));
	}

	void sqlBooleanHeuristic()
	{
		// TRUE page ~ baseline, FALSE page much shorter -> blind SQLi.
		QVERIFY(Sql::booleanDiffers(10000, 10010, 400));
		// All three similar -> not injectable.
		QVERIFY(!Sql::booleanDiffers(10000, 10010, 9990));
		// TRUE itself far from baseline -> inconclusive, not flagged.
		QVERIFY(!Sql::booleanDiffers(10000, 4000, 400));
	}

	void sqlPayloadsBreakTheQuote()
	{
		QCOMPARE(Sql::errorPayload(QStringLiteral("5")), QStringLiteral("5'"));
		QVERIFY(Sql::truePayload(QStringLiteral("5")).contains(QLatin1String("OR '1'='1")));
		QVERIFY(Sql::falsePayload(QStringLiteral("5")).contains(QLatin1String("AND '1'='2")));
	}

	void cookieFlagsFlaggedWhenMissing()
	{
		QNetworkCookie bare("sid", "abc"); // no flags set
		const auto issues = Expose::cookieIssues(bare);
		QVERIFY(issues.contains(Expose::Kind::CookieNoHttpOnly));
		QVERIFY(issues.contains(Expose::Kind::CookieNoSecure));
		QVERIFY(issues.contains(Expose::Kind::CookieNoSameSite));

		QNetworkCookie safe("sid", "abc");
		safe.setHttpOnly(true);
		safe.setSecure(true);
		safe.setSameSitePolicy(QNetworkCookie::SameSite::Strict);
		QVERIFY(Expose::cookieIssues(safe).isEmpty());
	}

	void serialsAndUrlSecrets()
	{
		QVERIFY(Expose::findSerials(QStringLiteral("key: ABCD-1234-EFGH-5678 ok")).contains("ABCD-1234-EFGH-5678"));
		QVERIFY(Expose::findSerials(QStringLiteral("just some words here")).isEmpty());
		// Unlabelled dashed tokens (minified JS, asset hashes) must NOT be flagged — the noise the
		// Google scan produced.
		QVERIFY(Expose::findSerials(QStringLiteral("var a=\"chunk-a1b2-c3d4-e5f6\"; .btn-primary-large{}")).isEmpty());

		const auto params = Expose::sensitiveUrlParams(QUrl(QStringLiteral("https://x.test/p?session_token=abcdef123&page=2")));
		QVERIFY(params.contains("session_token"));
		QVERIFY(!params.contains("page"));
	}

	void injectionDetectors()
	{
		QVERIFY(Inject::isPasswdLeak(QStringLiteral("root:x:0:0:root:/root:/bin/bash\n")));
		QVERIFY(!Inject::isPasswdLeak(QStringLiteral("welcome home")));
		QVERIFY(Inject::isCommandOutput(QStringLiteral("uid=0(root) gid=0(root) groups=0(root)")));
		QVERIFY(!Inject::isCommandOutput(QStringLiteral("user id: 5")));
		QVERIFY(Inject::isOpenRedirect(QStringLiteral("https://ryte-redirect.invalid/")));
		QVERIFY(!Inject::isOpenRedirect(QStringLiteral("https://example.com/home")));
	}

	void misconfigChecks()
	{
		QSet<QString> present { QStringLiteral("content-type"), QStringLiteral("x-frame-options") };
		const auto missing = Misconfig::missingSecurityHeaders(present, true);
		QVERIFY(missing.contains("Content-Security-Policy"));
		QVERIFY(missing.contains("Strict-Transport-Security")); // https
		QVERIFY(!missing.contains("X-Frame-Options"));          // present
		QVERIFY(!Misconfig::missingSecurityHeaders(present, false).contains("Strict-Transport-Security")); // http: n/a

		QVERIFY(Misconfig::corsReflectsOrigin(QStringLiteral("https://ryte-cors.invalid"), Misconfig::probeOrigin()));
		QVERIFY(Misconfig::corsWildcardWithCreds(QStringLiteral("*"), QStringLiteral("true")));
		QVERIFY(!Misconfig::corsWildcardWithCreds(QStringLiteral("*"), QStringLiteral("")));

		QVERIFY(Misconfig::sensitiveFileLooksReal(QStringLiteral("/.git/HEAD"), QStringLiteral("ref: refs/heads/main\n")));
		QVERIFY(!Misconfig::sensitiveFileLooksReal(QStringLiteral("/.git/HEAD"), QStringLiteral("<!DOCTYPE html><html>404</html>")));
	}
};

QTEST_MAIN(TestWebSec)
#include "tst_websec.moc"
