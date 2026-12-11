// The logic behind the API workbench, code map, load test, translation editor, cron manager
// and dependency report: YAML, OpenAPI, cron schedules, manifests, translation files.
#include "codemap/CodeMap.h"
#include "core/Yaml.h"
#include "cron/Cron.h"
#include "http/ApiSpec.h"
#include "loadtest/LoadTest.h"
#include "sbom/Sbom.h"
#include "translate/TranslationFiles.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TestDevKits : public QObject
{
	Q_OBJECT

private:
	static void writeFile(const QString &path, const QByteArray &bytes)
	{
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(bytes);
	}

private slots:
	void yaml()
	{
		QString error;
		const QJsonObject o = Yaml::parse(QStringLiteral(
			"# comment\n"
			"name: demo  # trailing\n"
			"version: 1.5\n"
			"quoted: \"a: b # not a comment\"\n"
			"single: 'it''s'\n"
			"empty:\n"
			"list:\n"
			"  - one\n"
			"  - two: 2\n"
			"    three: true\n"
			"same:\n"
			"- x\n"
			"- y\n"
			"flow: [1, \"two\", {k: v}]\n"
			"text: |\n"
			"  line one\n"
			"  line two\n"
			"folded: >-\n"
			"  a\n"
			"  b\n"
			"nested:\n"
			"  deeper:\n"
			"    leaf: null\n"), &error).toObject();
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QCOMPARE(o.value(QLatin1String("name")).toString(), QStringLiteral("demo"));
		QCOMPARE(o.value(QLatin1String("version")).toDouble(), 1.5);
		QCOMPARE(o.value(QLatin1String("quoted")).toString(), QStringLiteral("a: b # not a comment"));
		QCOMPARE(o.value(QLatin1String("single")).toString(), QStringLiteral("it's"));
		QVERIFY(o.value(QLatin1String("empty")).isNull());
		const QJsonArray list = o.value(QLatin1String("list")).toArray();
		QCOMPARE(list.size(), 2);
		QCOMPARE(list.at(0).toString(), QStringLiteral("one"));
		QCOMPARE(list.at(1).toObject().value(QLatin1String("two")).toDouble(), 2.0);
		QCOMPARE(list.at(1).toObject().value(QLatin1String("three")).toBool(), true);
		QCOMPARE(o.value(QLatin1String("same")).toArray().size(), 2);
		const QJsonArray flow = o.value(QLatin1String("flow")).toArray();
		QCOMPARE(flow.size(), 3);
		QCOMPARE(flow.at(1).toString(), QStringLiteral("two"));
		QCOMPARE(flow.at(2).toObject().value(QLatin1String("k")).toString(), QStringLiteral("v"));
		QCOMPARE(o.value(QLatin1String("text")).toString(), QStringLiteral("line one\nline two\n"));
		QCOMPARE(o.value(QLatin1String("folded")).toString(), QStringLiteral("a b"));
		QVERIFY(o.value(QLatin1String("nested")).toObject().value(QLatin1String("deeper")).toObject().contains(QLatin1String("leaf")));
	}

	void openApi()
	{
		const ApiSpec::Spec spec = ApiSpec::parseOpenApi(QStringLiteral(
			"openapi: 3.0.0\n"
			"info:\n  title: Pets\n"
			"servers:\n  - url: https://api.example.com/v1/\n"
			"paths:\n"
			"  /pets/{id}:\n"
			"    get:\n"
			"      summary: One pet\n"
			"      parameters:\n"
			"        - name: id\n          in: path\n          schema: {type: integer, example: 7}\n"
			"        - name: verbose\n          in: query\n          required: true\n          schema: {type: boolean}\n"
			"      responses:\n"
			"        '200':\n"
			"          content:\n"
			"            application/json:\n"
			"              schema:\n                $ref: '#/components/schemas/Pet'\n"
			"    delete:\n"
			"      responses:\n        '204':\n          description: gone\n"
			"  /pets:\n"
			"    post:\n"
			"      requestBody:\n"
			"        content:\n"
			"          application/json:\n"
			"            example: {name: Rex}\n"
			"      responses:\n        '201':\n          description: made\n"
			"components:\n"
			"  schemas:\n"
			"    Pet:\n"
			"      type: object\n"
			"      properties:\n"
			"        id: {type: integer}\n"
			"        name: {type: string, example: Tom}\n"
			"        tags: {type: array, items: {type: string}}\n"));
		QVERIFY2(spec.error.isEmpty(), qPrintable(spec.error));
		QCOMPARE(spec.title, QStringLiteral("Pets"));
		QCOMPARE(spec.server, QStringLiteral("https://api.example.com/v1"));
		QCOMPARE(spec.operations.size(), 3);
		const ApiSpec::Operation &get = spec.operations.at(0).path == QLatin1String("/pets/{id}") && spec.operations.at(0).method == QLatin1String("GET") ? spec.operations.at(0) : spec.operations.at(1);
		QCOMPARE(get.method, QStringLiteral("GET"));
		QCOMPARE(ApiSpec::url(spec.server, get), QStringLiteral("https://api.example.com/v1/pets/7?verbose=true"));
		const QJsonObject pet = QJsonDocument::fromJson(get.response).object();
		QCOMPARE(pet.value(QLatin1String("name")).toString(), QStringLiteral("Tom"));
		QCOMPARE(pet.value(QLatin1String("tags")).toArray().first().toString(), QStringLiteral("string"));
		bool sawPost = false;
		for (const ApiSpec::Operation &op : spec.operations) {
			if (op.method == QLatin1String("POST")) {
				sawPost = true;
				QCOMPARE(op.status, 201);
				QCOMPARE(QJsonDocument::fromJson(op.body).object().value(QLatin1String("name")).toString(), QStringLiteral("Rex"));
			}
		}
		QVERIFY(sawPost);
		QVERIFY(ApiSpec::matchPath(QStringLiteral("/pets/{id}"), QStringLiteral("/pets/9?x=1")));
		QVERIFY(!ApiSpec::matchPath(QStringLiteral("/pets/{id}"), QStringLiteral("/pets")));
		QVERIFY(!ApiSpec::parseOpenApi(QStringLiteral("a: 1")).error.isEmpty());
	}

	void graphQl()
	{
		const QJsonObject data = QJsonDocument::fromJson("{\"__schema\":{\"queryType\":{\"name\":\"Query\"},\"mutationType\":null,\"types\":[\n" "{\"kind\":\"OBJECT\",\"name\":\"Query\",\"fields\":[{\"name\":\"user\",\"description\":\"One user\",\"args\":[{\"name\":\"id\",\"type\":{\"kind\":\"NON_NULL\",\"name\":null,\"ofType\":{\"kind\":\"SCALAR\",\"name\":\"ID\"}}}],\n" "\"type\":{\"kind\":\"OBJECT\",\"name\":\"User\",\"ofType\":null}}]},\n" "{\"kind\":\"OBJECT\",\"name\":\"User\",\"fields\":[{\"name\":\"id\",\"args\":[],\"type\":{\"kind\":\"SCALAR\",\"name\":\"ID\",\"ofType\":null}},\n" "{\"name\":\"name\",\"args\":[],\"type\":{\"kind\":\"SCALAR\",\"name\":\"String\",\"ofType\":null}}]}]}}").object();
		const ApiSpec::Spec spec = ApiSpec::parseGraphQl(data);
		QCOMPARE(spec.operations.size(), 1);
		QCOMPARE(spec.operations.first().method, QStringLiteral("QUERY"));
		QCOMPARE(QString::fromUtf8(spec.operations.first().body), QStringLiteral("query {\n  user(id: ) { id name }\n}\n"));
	}

	void cron()
	{
		const QDateTime from(QDate(2026, 12, 11), QTime(10, 30, 15)); // a Friday
		Cron::Schedule s = Cron::parse(QStringLiteral("0 9 * * mon"));
		QVERIFY(s.valid());
		QList<QDateTime> n = Cron::next(s, from, 2);
		QCOMPARE(n.size(), 2);
		QCOMPARE(n.at(0), QDateTime(QDate(2026, 12, 14), QTime(9, 0)));
		QCOMPARE(n.at(1), QDateTime(QDate(2026, 12, 21), QTime(9, 0)));
		s = Cron::parse(QStringLiteral("*/15 * * * *"));
		QCOMPARE(Cron::next(s, from, 1).first(), QDateTime(QDate(2026, 12, 11), QTime(10, 45)));
		// Day of month OR weekday when both are given.
		s = Cron::parse(QStringLiteral("0 0 1 * 0"));
		QCOMPARE(Cron::next(s, from, 1).first(), QDateTime(QDate(2026, 12, 13), QTime(0, 0)));
		s = Cron::parse(QStringLiteral("30 4 29 2 *"));
		QCOMPARE(Cron::next(s, from, 1).first(), QDateTime(QDate(2028, 2, 29), QTime(4, 30)));
		QVERIFY(Cron::parse(QStringLiteral("@daily")).valid());
		QVERIFY(Cron::parse(QStringLiteral("0 0 * * 7")).weekdays.testBit(0));
		QVERIFY(Cron::parse(QStringLiteral("@reboot")).reboot);
		QVERIFY(!Cron::parse(QStringLiteral("61 * * * *")).valid());
		QVERIFY(!Cron::parse(QStringLiteral("* * *")).valid());
		QCOMPARE(Cron::describe(Cron::parse(QStringLiteral("*/5 * * * *"))), QStringLiteral("Every 5 minute(s)"));
		QVERIFY(Cron::describe(Cron::parse(QStringLiteral("0 9 * * 1-5"))).startsWith(QStringLiteral("At 09:00, on ")));

		const QString tab = QStringLiteral("# backups\nMAILTO=me\n0 3 * * *   /usr/bin/backup --all\n@reboot  start.sh\n");
		QList<Cron::Line> lines = Cron::parseCrontab(tab);
		QCOMPARE(lines.size(), 4);
		QVERIFY(!lines.at(0).entry && !lines.at(1).entry);
		QCOMPARE(lines.at(2).schedule, QStringLiteral("0 3 * * *"));
		QCOMPARE(lines.at(2).command, QStringLiteral("/usr/bin/backup --all"));
		QCOMPARE(lines.at(3).schedule, QStringLiteral("@reboot"));
		lines[2] = Cron::entry(QStringLiteral("0 4 * * *"), lines.at(2).command);
		QCOMPARE(Cron::writeCrontab(lines), QStringLiteral("# backups\nMAILTO=me\n0 4 * * * /usr/bin/backup --all\n@reboot start.sh\n"));
	}

	void manifests()
	{
		QList<Sbom::Package> p = Sbom::fromPackageJson("{\"dependencies\":{\"react\":\"^18.2.0\"},\"devDependencies\":{\"vite\":\"^5\"}}",
			"{\"packages\":{\"node_modules/react\":{\"version\":\"18.3.1\",\"license\":\"MIT\"}}}");
		QCOMPARE(p.size(), 2);
		QCOMPARE(p.at(0).version, QStringLiteral("18.3.1"));
		QCOMPARE(p.at(0).license, QStringLiteral("MIT"));
		QVERIFY(p.at(1).dev);
		p = Sbom::fromRequirements(QStringLiteral("# x\nrequests==2.31.0\nflask>=2\n-r other.txt\nnumpy[extra] ; python_version>'3'\n"));
		QCOMPARE(p.size(), 3);
		QCOMPARE(p.at(0).version, QStringLiteral("2.31.0"));
		QCOMPARE(p.at(1).version, QStringLiteral(">=2"));
		QCOMPARE(p.at(2).name, QStringLiteral("numpy"));
		p = Sbom::fromPyproject(QStringLiteral("[project]\nname = \"x\"\ndependencies = [\n  \"httpx>=0.27\",\n  'rich',\n]\n[tool.poetry.dependencies]\npython = \"^3.11\"\npydantic = \"^2\"\n"));
		QCOMPARE(p.size(), 3);
		QCOMPARE(p.at(2).name, QStringLiteral("pydantic"));
		p = Sbom::fromCargo(QStringLiteral("[package]\nname = \"me\"\n[dependencies]\nserde = { version = \"1.0\", features = [\"derive\"] }\nrand = \"0.8\"\n[dev-dependencies]\ntempfile = \"3\"\n"),
			QStringLiteral("[[package]]\nname = \"serde\"\nversion = \"1.0.200\"\n"));
		QCOMPARE(p.size(), 3);
		QCOMPARE(p.at(0).version, QStringLiteral("1.0.200"));
		QCOMPARE(p.at(1).version, QStringLiteral("0.8"));
		QVERIFY(p.at(2).dev);
		p = Sbom::fromGoMod(QStringLiteral("module x\nrequire (\n\tgithub.com/pkg/errors v0.9.1\n\tgolang.org/x/text v0.14.0 // indirect\n)\nrequire github.com/a/b v1.0.0\n"));
		QCOMPARE(p.size(), 3);
		QVERIFY(p.at(1).dev);
		p = Sbom::fromVcpkg("{\"dependencies\":[\"fmt\",{\"name\":\"zlib\"}],\"overrides\":[{\"name\":\"fmt\",\"version\":\"10.2.1\"}]}");
		QCOMPARE(p.size(), 2);
		QCOMPARE(p.at(0).version, QStringLiteral("10.2.1"));
		p = Sbom::fromCMake(QStringLiteral("FetchContent_Declare(json\n  GIT_REPOSITORY https://github.com/nlohmann/json.git\n  GIT_TAG v3.11.3)\n"));
		QCOMPARE(p.size(), 1);
		QCOMPARE(p.at(0).version, QStringLiteral("v3.11.3"));

		Sbom::Package npm { QStringLiteral("@scope/pkg"), QStringLiteral("1.0.0"), QStringLiteral("npm") };
		QCOMPARE(Sbom::registryUrl(npm), QStringLiteral("https://registry.npmjs.org/@scope/pkg/latest"));
		Sbom::readRegistry(npm, "{\"version\":\"1.2.0\",\"license\":\"ISC\"}");
		QCOMPARE(npm.latest, QStringLiteral("1.2.0"));
		QCOMPARE(npm.license, QStringLiteral("ISC"));
		QVERIFY(Sbom::outdated(npm));
		Sbom::Package go { QStringLiteral("github.com/BurntSushi/toml"), QStringLiteral("v1.0.0"), QStringLiteral("Go") };
		QCOMPARE(Sbom::registryUrl(go), QStringLiteral("https://proxy.golang.org/github.com/!burnt!sushi/toml/@latest"));

		QList<Sbom::Package> all { npm, Sbom::Package { QStringLiteral("x"), QString(), QStringLiteral("PyPI") }, go };
		QList<int> indexes;
		const QJsonArray queries = QJsonDocument::fromJson(Sbom::osvQuery(all, &indexes)).object().value(QLatin1String("queries")).toArray();
		QCOMPARE(indexes, (QList<int> { 0, 2 }));
		QCOMPARE(queries.at(1).toObject().value(QLatin1String("version")).toString(), QStringLiteral("v1.0.0"));
		Sbom::readOsv(all, indexes, "{\"results\":[{\"vulns\":[{\"id\":\"GHSA-1\"}]},{}]}");
		QCOMPARE(all.at(0).vulnerabilities, QStringList { QStringLiteral("GHSA-1") });
		QVERIFY(all.at(2).vulnerabilities.isEmpty());
		const QJsonObject bom = QJsonDocument::fromJson(Sbom::cycloneDx(all, QStringLiteral("demo"))).object();
		QCOMPARE(bom.value(QLatin1String("bomFormat")).toString(), QStringLiteral("CycloneDX"));
		QCOMPARE(bom.value(QLatin1String("components")).toArray().first().toObject().value(QLatin1String("purl")).toString(), QStringLiteral("pkg:npm/@scope/pkg@1.0.0"));
	}

	void translationJson()
	{
		QTemporaryDir dir;
		const QByteArray en = "{\n\t\"Open\": \"Open\",\n\t\"menu\": {\n\t\t\"file\": \"File\"\n\t},\n\t\"items\": [\n\t\t\"%n item\",\n\t\t\"%n items\"\n\t]\n}\n";
		const QByteArray ko = "{\n\t\"Open\": \"열기\"\n}\n";
		writeFile(dir.filePath(QStringLiteral("en.json")), en);
		writeFile(dir.filePath(QStringLiteral("ko.json")), ko);
		Translations::Set set = Translations::open(dir.filePath(QStringLiteral("ko.json")));
		QVERIFY2(set.error.isEmpty(), qPrintable(set.error));
		QCOMPARE(set.files.size(), 2);
		QCOMPARE(set.files.at(set.reference).language, QStringLiteral("en"));
		QCOMPARE(set.keys.size(), 3);
		// Unchanged files are written back byte for byte.
		QCOMPARE(Translations::write(set.files.at(set.reference)), en);
		Translations::File &k = set.files[set.reference == 0 ? 1 : 0];
		QCOMPARE(k.language, QStringLiteral("ko"));
		const QString fileKey = set.keys.at(1);
		QVERIFY(Translations::missing(k, fileKey));
		QCOMPARE(set.source(fileKey), QStringLiteral("File"));
		k.values.insert(fileKey, QStringLiteral("파일 \"F\""));
		k.changed.insert(fileKey);
		QString error;
		QVERIFY(Translations::save(k, &error));
		QFile saved(dir.filePath(QStringLiteral("ko.json")));
		QVERIFY(saved.open(QIODevice::ReadOnly));
		QCOMPARE(saved.readAll(), QByteArray("{\n\t\"Open\": \"열기\",\n\t\"menu\": {\n\t\t\"file\": \"파일 \\\"F\\\"\"\n\t}\n}\n"));
	}

	void translationPoAndTs()
	{
		QTemporaryDir dir;
		writeFile(dir.filePath(QStringLiteral("ko.po")),
			"msgid \"\"\nmsgstr \"Language: ko\\n\"\n\n#: a.c:1\n#, fuzzy, c-format\nmsgid \"Hello\"\nmsgstr \"\"\n\nmsgctxt \"menu\"\nmsgid \"Open\"\nmsgstr \"\"\n\"열기\"\n");
		Translations::File po = Translations::read(dir.filePath(QStringLiteral("ko.po")));
		QCOMPARE(po.language, QStringLiteral("ko"));
		QCOMPARE(po.keys.size(), 2);
		QCOMPARE(po.values.value(po.keys.at(1)), QStringLiteral("열기"));
		QVERIFY(Translations::missing(po, po.keys.at(0)));
		po.values.insert(po.keys.at(0), QStringLiteral("안녕"));
		po.changed.insert(po.keys.at(0));
		QCOMPARE(QString::fromUtf8(Translations::write(po)),
			QStringLiteral("msgid \"\"\nmsgstr \"Language: ko\\n\"\n\n#: a.c:1\n#, c-format\nmsgid \"Hello\"\nmsgstr \"안녕\"\n\nmsgctxt \"menu\"\nmsgid \"Open\"\nmsgstr \"\"\n\"열기\"\n"));

		writeFile(dir.filePath(QStringLiteral("app_ja.ts")),
			"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" language=\"ja\">\n<context>\n    <name>Main</name>\n    <message>\n        <source>Save</source>\n        <translation type=\"unfinished\"></translation>\n    </message>\n</context>\n</TS>\n");
		Translations::File ts = Translations::read(dir.filePath(QStringLiteral("app_ja.ts")));
		QCOMPARE(ts.language, QStringLiteral("ja"));
		QCOMPARE(ts.keys.size(), 1);
		QCOMPARE(ts.sources.value(ts.keys.first()), QStringLiteral("Save"));
		ts.values.insert(ts.keys.first(), QStringLiteral("保存"));
		ts.changed.insert(ts.keys.first());
		const QString out = QString::fromUtf8(Translations::write(ts));
		QVERIFY2(out.contains(QStringLiteral("<translation>保存</translation>")), qPrintable(out));
	}

	void codeMap()
	{
		CodeMap::Map map;
		const QSet<QString> files { QStringLiteral("src/a.cpp"), QStringLiteral("src/a.h"), QStringLiteral("app/main.py"), QStringLiteral("app/util.py") };
		CodeMap::addFile(map, QStringLiteral("src/a.h"), QStringLiteral(
			"class Base {};\n"
			"template<class T> void f(T x) { }\n"
			"class Widget final : public Base, private Other<int> {\n"
			"public:\n"
			"    void paintEvent(QPaintEvent *e) override { }\n"
			"};\n"), files);
		CodeMap::addFile(map, QStringLiteral("src/a.cpp"), QStringLiteral(
			"#include \"a.h\"\n"
			"// if (fake) { }\n"
			"int Widget::size(int a) const\n"
			"{\n"
			"    if (a > 0 && a < 10) { return helper(a); }\n"
			"    for (;;) { }\n"
			"    return \"}\" == 0;\n"
			"}\n"
			"static int helper(int a) { return a; }\n"
			"static int unused() { return 1; }\n"), files);
		CodeMap::addFile(map, QStringLiteral("app/main.py"), QStringLiteral(
			"from . import util\n"
			"class Shape(Base, metaclass=Meta):\n"
			"    def area(self):\n"
			"        if self.w and self.h:\n"
			"            return util.mul(self.w, self.h)\n"
			"def main():\n"
			"    pass\n"), files);
		QCOMPARE(map.imports.value(QStringLiteral("src/a.cpp")), QStringList { QStringLiteral("src/a.h") });
		QCOMPARE(map.imports.value(QStringLiteral("app/main.py")), QStringList { QStringLiteral("app/util.py") });
		QStringList classes;
		for (const CodeMap::ClassInfo &c : map.classes) {
			classes << c.name + QLatin1Char(':') + c.bases.join(QLatin1Char(','));
		}
		QCOMPARE(classes, (QStringList { QStringLiteral("Base:"), QStringLiteral("Widget:Base,Other"), QStringLiteral("Shape:Base") }));
		QHash<QString, CodeMap::Function> fns;
		for (const CodeMap::Function &f : map.functions) {
			fns.insert(f.name, f);
		}
		QVERIFY2(fns.contains(QStringLiteral("Widget::size")), qPrintable(fns.keys().join(QLatin1Char(' '))));
		QVERIFY(fns.contains(QStringLiteral("Widget::paintEvent")));
		QVERIFY(fns.contains(QStringLiteral("Shape::area")));
		QVERIFY(!fns.contains(QStringLiteral("if")));
		const CodeMap::Function size = fns.value(QStringLiteral("Widget::size"));
		QCOMPARE(size.line, 3);
		QCOMPARE(size.lines, 6);
		QCOMPARE(size.complexity, 4); // 1 + if + && + for
		QCOMPARE(fns.value(QStringLiteral("Shape::area")).complexity, 3); // 1 + if + and
		QHash<QString, int> words { { QStringLiteral("helper"), 2 }, { QStringLiteral("unused"), 1 }, { QStringLiteral("size"), 1 }, { QStringLiteral("paintEvent"), 1 } };
		CodeMap::finish(map, words);
		for (const CodeMap::Function &f : map.functions) {
			fns.insert(f.name, f);
		}
		QVERIFY(fns.value(QStringLiteral("Widget::size")).calls.contains(QStringLiteral("helper")));
		QVERIFY(!CodeMap::possiblyUnused(fns.value(QStringLiteral("helper"))));
		QVERIFY(CodeMap::possiblyUnused(fns.value(QStringLiteral("unused"))));
		QVERIFY(!CodeMap::possiblyUnused(fns.value(QStringLiteral("Widget::paintEvent")))); // override
		QVERIFY(!CodeMap::possiblyUnused(fns.value(QStringLiteral("main"))));
	}

	void loadStats()
	{
		QCOMPARE(LoadTest::percentile({ 10, 20, 30, 40, 50 }, 50), 30.0);
		QCOMPARE(LoadTest::percentile({ 10, 20 }, 90), 19.0);
		const LoadTest::Summary s = LoadTest::summarize({ 30, 10, 20 }, { { 200, 2 }, { 500, 1 } }, 2);
		QCOMPARE(s.requests, 3);
		QCOMPARE(s.errors, 1);
		QCOMPARE(s.p50, 20.0);
		QCOMPARE(s.max, 30.0);
		QCOMPARE(s.mean, 20.0);
	}
};

QTEST_MAIN(TestDevKits)
#include "tst_devkits.moc"
