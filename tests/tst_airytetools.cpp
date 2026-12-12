// RYTE's tools as the AI chat calls them: text tools and reading executables.
#include "ai/AiRyteTools.h"
#include "studio/home/HackProject.h"

#include <QFile>
#include <QTest>

class TestAiRyteTools : public QObject
{
	Q_OBJECT

private slots:
	void hackableFindsPrograms()
	{
		QTemporaryDir dir;
		const auto write = [&](const QString &rel, const QByteArray &data) {
			const QString path = dir.filePath(rel);
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(data);
		};
		write(QStringLiteral("bin/tool"), QByteArray("\x7f" "ELF\x02\x01\x01\x00", 8) + QByteArray(64, '\0')); // by header, no suffix
		write(QStringLiteral("app.exe"), QByteArray("MZ") + QByteArray(62, '\0'));
		write(QStringLiteral("lib/a.jar"), "PK");
		write(QStringLiteral("notes.txt"), "just text");
		write(QStringLiteral(".git/objects/x"), QByteArray("\x7f" "ELF\x02\x01\x01\x00", 8));
		write(QStringLiteral("node_modules/m/b.exe"), QByteArray("MZ") + QByteArray(62, '\0'));
		const QStringList found = HackProject::scanBinaries(dir.path());
		QStringList names;
		for (const QString &p : found) names << QDir(dir.path()).relativeFilePath(p);
		QCOMPARE(names, (QStringList { "app.exe", "bin/tool", "lib/a.jar" }));
		QVERIFY(HackProject::scanBinaries(QString()).isEmpty());
	}

	void registry()
	{
		QStringList names;
		for (const QJsonValue &v : AiRyteTools::definitions()) {
			const QJsonObject d = v.toObject();
			names << d.value("name").toString();
			QCOMPARE(d.value("inputSchema").toObject().value("type").toString(), QString("object"));
			QVERIFY(!d.value("description").toString().isEmpty());
		}
		QCOMPARE(names, (QStringList { "text_tool", "binary_inspect" }));
		QString out, error;
		QVERIFY(AiRyteTools::run("text_tool", { { "tool", "Base64 Decode" }, { "text", "aGVsbG8=" } }, QString(), &out, &error));
		QCOMPARE(out, QString("hello"));
		QVERIFY(!AiRyteTools::run("record_window", {}, QString(), &out, &error)); // needs a window: not in the registry
		out.clear();
		QVERIFY(AiRyteTools::run("binary_inspect", { { "what", "info" } }, "/no/such/file", &out, &error));
		QVERIFY(error.startsWith("Cannot read"));
	}
	void textTools()
	{
		QString error;
		QCOMPARE(AiRyteTools::textTool(QStringLiteral("base64 decode"), QStringLiteral("aGVsbG8gUllURQ=="), &error), QStringLiteral("hello RYTE"));
		QCOMPARE(AiRyteTools::textTool(QStringLiteral("Hex Encode"), QStringLiteral("AB"), &error), QStringLiteral("41 42"));
		QCOMPARE(AiRyteTools::textTool(QStringLiteral("SHA-256 Hash"), QStringLiteral("abc"), &error),
			QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
		const QString jwt = AiRyteTools::textTool(QStringLiteral("Decode JWT"),
			QStringLiteral("eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxMjMiLCJuYW1lIjoiUllURSJ9.sig"), &error);
		QVERIFY2(jwt.contains(QStringLiteral("\"name\"")) && jwt.contains(QStringLiteral("RYTE")), qPrintable(jwt + error));
		error.clear();
		QVERIFY(AiRyteTools::textTool(QStringLiteral("No Such Tool"), QStringLiteral("x"), &error).isEmpty());
		QVERIFY(error.contains(QStringLiteral("Base64 Decode"))); // the list of names comes back
		error.clear();
		QVERIFY(AiRyteTools::textTool(QStringLiteral("Add Prefix to Lines…"), QStringLiteral("a"), &error).isEmpty()); // it asks for a value
		QVERIFY(error.contains(QStringLiteral("asks the user")));
		QVERIFY(AiRyteTools::textToolNames().size() > 100);
	}

	void binaries()
	{
		QFile f(QStringLiteral("/bin/ls"));
		if (!f.open(QIODevice::ReadOnly)) QSKIP("no /bin/ls here");
		const QByteArray data = f.readAll();
		QString error;
		const QString info = AiRyteTools::binaryInfo(data, &error);
		QVERIFY2(error.isEmpty() && info.contains(QStringLiteral("sections:")), qPrintable(error));
		QVERIFY(!AiRyteTools::binaryStrings(data, 5, 50).isEmpty());
		error.clear();
		QVERIFY(AiRyteTools::binaryInfo(QByteArray("not a binary"), &error).isEmpty());
		QVERIFY(!error.isEmpty());
#ifdef RYTE_HAS_DISASM
		error.clear();
		const QString code = AiRyteTools::disassemble(data, QString(), 10, &error);
		QVERIFY2(error.isEmpty() && code.count(QLatin1Char('\n')) >= 5, qPrintable(error));
		error.clear();
		QVERIFY(AiRyteTools::disassemble(data, QStringLiteral("0xZZ"), 10, &error).isEmpty());
		QVERIFY(!error.isEmpty());
#endif
	}
};

QTEST_GUILESS_MAIN(TestAiRyteTools)
#include "tst_airytetools.moc"
