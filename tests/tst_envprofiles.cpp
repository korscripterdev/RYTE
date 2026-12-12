// .env profiles: parsing, which files count as profiles, the merge of .env and .env.<profile>.
#include "core/EnvProfiles.h"
#include "http/HttpRequest.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestEnvProfiles : public QObject
{
	Q_OBJECT

	static void write(const QString &path, const QByteArray &text)
	{
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(text);
	}

private slots:
	void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

	void parse()
	{
		const auto v = EnvProfiles::parse(QStringLiteral("# comment\nexport A=1\nB = two words # note\nC=\"x # y\\nz\"\nD='single'\nbroken\n=nokey\nURL=http://h/#frag\n"));
		QCOMPARE(v.value(QStringLiteral("A")), QStringLiteral("1"));
		QCOMPARE(v.value(QStringLiteral("B")), QStringLiteral("two words"));
		QCOMPARE(v.value(QStringLiteral("C")), QStringLiteral("x # y\nz"));
		QCOMPARE(v.value(QStringLiteral("D")), QStringLiteral("single"));
		QCOMPARE(v.value(QStringLiteral("URL")), QStringLiteral("http://h/#frag")); // # without a space before it stays
		QCOMPARE(v.size(), 5);
	}

	void profilesAndMerge()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral(".env")), "BASE=1\nAPI=base\n");
		write(dir.filePath(QStringLiteral(".env.dev")), "API=dev\n");
		write(dir.filePath(QStringLiteral(".env.prod")), "API=prod\n");
		write(dir.filePath(QStringLiteral(".env.example")), "API=\n");
		QCOMPARE(EnvProfiles::profiles(dir.path()), (QStringList { QStringLiteral("dev"), QStringLiteral("prod") }));
		const auto v = EnvProfiles::variables(dir.path(), QStringLiteral("dev"));
		QCOMPARE(v.value(QStringLiteral("API")), QStringLiteral("dev"));
		QCOMPARE(v.value(QStringLiteral("BASE")), QStringLiteral("1"));
		QVERIFY(EnvProfiles::variables(dir.path(), QString()).isEmpty());
		QVERIFY(EnvProfiles::risky(QStringLiteral("prod")) && EnvProfiles::risky(QStringLiteral("Production")) && !EnvProfiles::risky(QStringLiteral("staging")));
		EnvProfiles::setActive(dir.path(), QStringLiteral("prod"));
		QCOMPARE(EnvProfiles::active(dir.path()), QStringLiteral("prod"));
		// .http requests: {{$dotenv API}} follows the chosen profile, also from a subfolder.
		QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("api")));
		const QString http = dir.filePath(QStringLiteral("api/r.http"));
		QCOMPARE(HttpRequest::at(QStringLiteral("GET https://{{$dotenv API}}/x\n"), 0, http).url, QStringLiteral("https://prod/x"));
		EnvProfiles::setActive(dir.path(), QStringLiteral("dev"));
		QCOMPARE(HttpRequest::at(QStringLiteral("GET https://{{$dotenv API}}/x\n"), 0, http).url, QStringLiteral("https://dev/x"));
		EnvProfiles::setActive(dir.path(), QStringLiteral("prod"));
		QFile::remove(dir.filePath(QStringLiteral(".env.prod")));
		QCOMPARE(EnvProfiles::active(dir.path()), QString()); // a deleted profile is no longer active
		EnvProfiles::setActive(dir.path(), QString());
	}
};

QTEST_GUILESS_MAIN(TestEnvProfiles)
#include "tst_envprofiles.moc"
