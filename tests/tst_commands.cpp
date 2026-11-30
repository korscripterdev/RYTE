// The text side of the RYTE Command System: parsing, names, resolving, suggestions and macros.
#include "core/CommandLine.h"

#include <QFile>
#include <QTest>
#include <QXmlStreamReader>

class TestCommands : public QObject
{
	Q_OBJECT

private slots:
	void parsesQuotesNamesAndNamedArguments()
	{
		const CommandLine::Call c = CommandLine::parse(QStringLiteral("command.input 23 \"Hello, World!\" 'it''s' path=\"/a b/c\" Enabled=true"));
		QCOMPARE(c.name, QStringLiteral("INPUT"));
		QCOMPARE(c.args, (QStringList { QStringLiteral("23"), QStringLiteral("Hello, World!"), QStringLiteral("its") }));
		QCOMPARE(c.named.value(QStringLiteral("path")), QStringLiteral("/a b/c"));
		QCOMPARE(c.named.value(QStringLiteral("enabled")), QStringLiteral("true"));
		QVERIFY(c.error.isEmpty());

		const CommandLine::Call escaped = CommandLine::parse(QStringLiteral("ECHO \"say \\\"hi\\\" \\\\ ok\""));
		QCOMPARE(escaped.args.value(0), QStringLiteral("say \"hi\" \\ ok"));
		QVERIFY(!CommandLine::parse(QStringLiteral("ECHO \"open")).error.isEmpty());
		// Unicode stays as typed.
		QCOMPARE(CommandLine::parse(QStringLiteral("COMMAND.SEARCH \"파일 저장\" 日本")).args, (QStringList { QStringLiteral("파일 저장"), QStringLiteral("日本") }));
		QVERIFY(CommandLine::parse(QStringLiteral("   ")).name.isEmpty());
	}

	void namesCommandsFromUntranslatedIds()
	{
		QCOMPARE(CommandLine::slug(QStringLiteral("Save All…")), QStringLiteral("SAVE_ALL"));
		QCOMPARE(CommandLine::canonicalName(QStringLiteral("Save All"), QStringLiteral("FILE")), QStringLiteral("FILE.SAVE_ALL"));
		QCOMPARE(CommandLine::canonicalName(QStringLiteral("Git: Pull (Rebase)"), QStringLiteral("GIT")), QStringLiteral("GIT.PULL_REBASE"));
		QCOMPARE(CommandLine::canonicalName(QStringLiteral("Studio: Designer Studio"), QStringLiteral("VIEW")), QStringLiteral("STUDIO.DESIGNER_STUDIO"));
		QCOMPARE(CommandLine::canonicalName(QStringLiteral("Toggle Word Wrap"), QString()), QStringLiteral("GENERAL.TOGGLE_WORD_WRAP"));
		// Extensions live under their own id: two can't claim the same name.
		QCOMPARE(CommandLine::canonicalName(QStringLiteral("hello.run"), QString(), QStringLiteral("pub.hello")), QStringLiteral("EXT.PUB_HELLO.HELLO.RUN"));
		QVERIFY(CommandLine::canonicalName(QStringLiteral("hello.run"), QString(), QStringLiteral("other.ext")) != CommandLine::canonicalName(QStringLiteral("hello.run"), QString(), QStringLiteral("pub.hello")));
	}

	void resolvesShortNamesAndSuggests()
	{
		const QStringList names { QStringLiteral("FILE.SAVE"), QStringLiteral("FILE.SAVE_ALL"), QStringLiteral("EDIT.UNDO"), QStringLiteral("GIT.PULL"), QStringLiteral("GIT.PUSH") };
		QCOMPARE(CommandLine::resolve(QStringLiteral("command.file.save"), names), QStringLiteral("FILE.SAVE"));
		QCOMPARE(CommandLine::resolve(QStringLiteral("undo"), names), QStringLiteral("EDIT.UNDO")); // the end of a name
		QCOMPARE(CommandLine::resolve(QStringLiteral("SAVE_ALL"), names), QStringLiteral("FILE.SAVE_ALL"));
		QCOMPARE(CommandLine::resolve(QStringLiteral("EDIT.UN"), names), QStringLiteral("EDIT.UNDO")); // the start of a name
		QStringList ambiguous;
		QVERIFY(CommandLine::resolve(QStringLiteral("GIT.PU"), names, &ambiguous).isEmpty());
		QCOMPARE(ambiguous.size(), 2);
		QVERIFY(CommandLine::resolve(QStringLiteral("NOPE"), names).isEmpty());
		QCOMPARE(CommandLine::suggestions(QStringLiteral("FILE.SAEV"), names).value(0), QStringLiteral("FILE.SAVE"));
		QVERIFY(CommandLine::suggestions(QStringLiteral("ZZZZZZZZ"), names).isEmpty());
		QCOMPARE(CommandLine::complete(QStringLiteral("FILE.S"), names), (QStringList { QStringLiteral("FILE.SAVE"), QStringLiteral("FILE.SAVE_ALL") }));
		QCOMPARE(CommandLine::complete(QStringLiteral("pu"), names), (QStringList { QStringLiteral("GIT.PULL"), QStringLiteral("GIT.PUSH") }));
	}

	void expandsMacros()
	{
		QString error;
		const QList<CommandLine::Step> steps = CommandLine::expand(QStringLiteral(
			"# build twice\n"
			"COMMAND.BEGIN\n"
			"SET target release\n"
			"REPEAT 2\n"
			"  COMMAND.ECHO \"run $index of ${target}\"\n"
			"END\n"
			"IF $target == release\n"
			"  CALL done\n"
			"ELSE\n"
			"  COMMAND.ECHO never\n"
			"END\n"
			"COMMAND.END\n"
			"FUNCTION done\n"
			"  COMMAND.ECHO finished\n"
			"END\n"),
			{}, &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QStringList lines;
		for (const CommandLine::Step &s : steps) {
			lines << s.line;
		}
		QCOMPARE(lines, (QStringList { QStringLiteral("COMMAND.ECHO \"run 1 of release\""), QStringLiteral("COMMAND.ECHO \"run 2 of release\""), QStringLiteral("COMMAND.ECHO finished") }));
		QCOMPARE(steps.first().lineNumber, 5);
	}

	void stopsBadMacros()
	{
		QString error;
		QVERIFY(CommandLine::expand(QStringLiteral("REPEAT 2\nECHO a\n"), {}, &error).isEmpty());
		QVERIFY(error.contains(QLatin1String("1")));
		error.clear();
		QVERIFY(CommandLine::expand(QStringLiteral("END\n"), {}, &error).isEmpty() && !error.isEmpty());
		error.clear();
		// A loop that would never end is cut off.
		QVERIFY(CommandLine::expand(QStringLiteral("REPEAT 1000000\nECHO a\nEND\n"), {}, &error, 500).isEmpty());
		QVERIFY(!error.isEmpty());
		error.clear();
		QVERIFY(CommandLine::expand(QStringLiteral("FUNCTION f\nCALL f\nEND\nCALL f\n"), {}, &error).isEmpty());
		QVERIFY(!error.isEmpty());
		error.clear();
		QVERIFY(CommandLine::expand(QStringLiteral("CALL missing\n"), {}, &error).isEmpty() && !error.isEmpty());
	}

	void everyLanguageHasTheConsole()
	{
		// The console and its help are translated in full: an untranslated string here fails the build's tests.
		for (const char *lang : { "ko", "ja", "zh_CN", "zh_TW", "es", "fr", "de", "ru", "pt_BR" }) {
			QFile f(QStringLiteral(RYTE_SOURCE_DIR "/translations/ryte_%1.ts").arg(QLatin1String(lang)));
			QVERIFY(f.open(QIODevice::ReadOnly));
			QXmlStreamReader xml(&f);
			QString context;
			int messages = 0;
			while (!xml.atEnd()) {
				xml.readNext();
				if (xml.isStartElement() && xml.name() == QLatin1String("name")) {
					context = xml.readElementText();
				} else if (xml.isStartElement() && xml.name() == QLatin1String("translation")
					&& (context == QLatin1String("CommandSystem") || context == QLatin1String("CommandConsole"))) {
					++messages;
					QVERIFY2(xml.attributes().value(QLatin1String("type")) != QLatin1String("unfinished"), lang);
				}
			}
			QVERIFY2(!xml.hasError(), lang);
			QVERIFY2(messages > 200, lang);
		}
	}
};

QTEST_GUILESS_MAIN(TestCommands)
#include "tst_commands.moc"
