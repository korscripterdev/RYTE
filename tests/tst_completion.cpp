// Tests of the offline completion engine (src/completion): parsing, types, list candidates,
// synthesis rules, predictions, the project index, learning, the C interface, and latency
// percentiles on generated files of 1k, 10k and 100k lines.
#include "completion/integration/ryte_completion_c.h"
#include "completion/prediction/Prediction.h"
#include "completion/runtime/CompletionEngine.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace Completion;

namespace {

// "|" marks the caret.
Request at(const QString &language, QString text, Mode mode = Mode::List)
{
	Request r;
	r.languageId = language;
	r.position = int(text.indexOf(QLatin1Char('|')));
	text.remove(r.position, 1);
	r.text = text;
	r.mode = mode;
	r.filePath = QStringLiteral("/virtual/test.") + language;
	static int version = 0;
	r.version = ++version;
	return r;
}

QStringList labels(const Result &r)
{
	QStringList out;
	for (const Candidate &c : r.candidates) {
		out << c.label;
	}
	return out;
}

QStringList inserts(const Result &r)
{
	QStringList out;
	for (const Candidate &c : r.candidates) {
		out << c.insertText;
	}
	return out;
}

// RYTE_COMPLETION_DUMP=1 prints what the parser and the caret analysis saw (for debugging).
void dump(const Request &r)
{
	if (qEnvironmentVariableIsEmpty("RYTE_COMPLETION_DUMP")) {
		return;
	}
	const LanguageRules &rules = rulesFor(r.languageId);
	const QList<Token> tokens = Lexer(rules).tokenize(r.text);
	const FileModel model = DeclParser(rules).parse(r.text, tokens);
	for (int i = 0; i < model.scopes.size(); ++i) {
		const Scope &s = model.scopes.at(i);
		qInfo("scope %d kind=%d name=%s owner=%s class=%s start=%d end=%d parent=%d", i, int(s.kind), qPrintable(s.name), qPrintable(s.owner),
			qPrintable(s.className), s.start, s.end, s.parent);
	}
	for (int i = 0; i < model.symbols.size(); ++i) {
		const Symbol &s = model.symbols.at(i);
		qInfo("symbol %s kind=%d type=%s container=%s scope=%d pos=%d end=%d", qPrintable(s.name), int(s.kind), qPrintable(s.type),
			qPrintable(s.container), model.symbolScope.at(i), s.position, model.symbolEnd.at(i));
	}
	const TypeResolver types(rules, model, nullptr);
	const CursorContext c = CursorAnalyzer(rules, model, tokens, types).analyze(r.text, r.position);
	qInfo("context place=%d prefix=%s receiver=%s type=%s scope=%d function=%d class=%s expected=%s", int(c.place), qPrintable(c.prefix),
		qPrintable(c.receiver), qPrintable(c.receiverType), c.scope, c.function, qPrintable(c.className), qPrintable(c.expectedType));
}

struct Fixture {
	ProjectIndex index;
	LearningStore learning;
	AdaptivePerformance performance { AdaptivePerformance::Mode::Balanced };
	CompletionEngine engine { &index, &learning, &performance };
	Result run(const Request &r)
	{
		dump(r);
		return engine.complete(r, CompletionEngine::Stage::Full, Cancellation(1000));
	}
};

const char *kCppItems = R"(#include <vector>
#include <string>

struct Item {
	std::string name;
	int count = 0;
	double price;
	bool available() const;
};

class Store {
public:
	explicit Store(int capacity);
	void add(const Item &item);
	int size() const;
private:
	std::vector<Item> m_items;
	int m_capacity;
};
)";

} // namespace

class TestCompletion : public QObject
{
	Q_OBJECT

private slots:
	void lexerPlaces()
	{
		const LanguageRules &rules = rulesFor(QStringLiteral("cpp"));
		const QString text = QStringLiteral("int a = 1; // note\nconst char *s = \"abc");
		const QList<Token> tokens = Lexer(rules).tokenize(text);
		QVERIFY(tokens.size() > 8);
		QCOMPARE(Lexer::placeAt(tokens, text, int(text.indexOf(QStringLiteral("note")))), Lexer::InComment);
		QCOMPARE(Lexer::placeAt(tokens, text, int(text.size())), Lexer::InString); // unterminated
		QCOMPARE(Lexer::placeAt(tokens, text, 2), Lexer::Code);
	}

	void parsesCppDeclarations()
	{
		const LanguageRules &rules = rulesFor(QStringLiteral("cpp"));
		const QString text = QString::fromLatin1(kCppItems) + QStringLiteral("int Store::size() const { int local = 3; for (const auto &it : m_items) { } return local; }\n");
		const QList<Token> tokens = Lexer(rules).tokenize(text);
		const FileModel model = DeclParser(rules).parse(text, tokens);
		QStringList itemMembers;
		for (const Symbol *s : model.membersOf(QStringLiteral("Item"))) {
			itemMembers << s->name;
		}
		QVERIFY2(itemMembers.contains(QStringLiteral("name")) && itemMembers.contains(QStringLiteral("count")) && itemMembers.contains(QStringLiteral("available")),
			qPrintable(itemMembers.join(QLatin1Char(','))));
		const Symbol *items = nullptr;
		const Symbol *add = nullptr;
		for (const Symbol &s : model.symbols) {
			if (s.name == QLatin1String("m_items")) {
				items = &s;
			} else if (s.name == QLatin1String("add")) {
				add = &s;
			}
		}
		QVERIFY(items && add);
		QCOMPARE(items->type, QStringLiteral("std::vector<Item>"));
		QCOMPARE(items->access, Access::Private);
		QCOMPARE(add->access, Access::Public);
		QCOMPARE(add->kind, SymbolKind::Method);
		QCOMPARE(add->params, QStringList { QStringLiteral("const Item &item") });
	}

	void parsesPython()
	{
		const LanguageRules &rules = rulesFor(QStringLiteral("python"));
		const QString text = QStringLiteral("class Repo:\n    def __init__(self, path):\n        self.path = path\n        self.items = []\n\n    def find(self, name):\n        \"\"\"Finds an item.\"\"\"\n        return None\n");
		const FileModel model = DeclParser(rules).parse(text, Lexer(rules).tokenize(text));
		QStringList members;
		for (const Symbol *s : model.membersOf(QStringLiteral("Repo"))) {
			members << s->name;
		}
		QVERIFY2(members.contains(QStringLiteral("path")) && members.contains(QStringLiteral("items")) && members.contains(QStringLiteral("find")),
			qPrintable(members.join(QLatin1Char(','))));
	}

	void localsAreVisibleAfterTheirDeclarationOnly()
	{
		Fixture f;
		const Result r = f.run(at(QStringLiteral("cpp"), QStringLiteral("void f(int total) {\n    int counter = 0;\n    int value = co|\n    int cobalt = 2;\n}\n")));
		const QStringList l = labels(r);
		QVERIFY2(l.contains(QStringLiteral("counter")), qPrintable(l.join(QLatin1Char(','))));
		QVERIFY2(!l.contains(QStringLiteral("cobalt")), "declared after the caret");
	}

	void membersOfDeclaredTypes()
	{
		Fixture f;
		const QString code = QString::fromLatin1(kCppItems) + QStringLiteral("void Store::add(const Item &item) {\n    item.|\n}\n");
		const QStringList l = labels(f.run(at(QStringLiteral("cpp"), code)));
		QVERIFY2(l.contains(QStringLiteral("name")) && l.contains(QStringLiteral("price")) && l.contains(QStringLiteral("available")), qPrintable(l.join(QLatin1Char(','))));
		// Element types of containers: m_items[0]. and a range-for variable.
		const QString loop = QString::fromLatin1(kCppItems) + QStringLiteral("int Store::size() const {\n    for (const auto &it : m_items) {\n        it.pr|\n    }\n}\n");
		QVERIFY(labels(f.run(at(QStringLiteral("cpp"), loop))).contains(QStringLiteral("price")));
		const QString index = QString::fromLatin1(kCppItems) + QStringLiteral("int Store::size() const {\n    m_items[0].|\n}\n");
		QVERIFY(labels(f.run(at(QStringLiteral("cpp"), index))).contains(QStringLiteral("count")));
		// Standard library members.
		const QString vec = QString::fromLatin1(kCppItems) + QStringLiteral("int Store::size() const {\n    m_items.pu|\n}\n");
		QVERIFY(labels(f.run(at(QStringLiteral("cpp"), vec))).contains(QStringLiteral("push_back")));
	}

	void membersOfParameterElements()
	{
		Fixture f;
		const QString code = QStringLiteral("#include <vector>\n\nstruct Item {\n    int count;\n    double price;\n};\n\nvoid total(const std::vector<Item> &items) {\n    items[0].|\n}\n");
		const QStringList l = labels(f.run(at(QStringLiteral("cpp"), code)));
		QVERIFY2(l.contains(QStringLiteral("count")) && l.contains(QStringLiteral("price")), qPrintable(l.join(QLatin1Char(','))));
	}

	void privateMembersStayInside()
	{
		Fixture f;
		const QString code = QString::fromLatin1(kCppItems) + QStringLiteral("void use(Store &store) {\n    store.|\n}\n");
		const QStringList l = labels(f.run(at(QStringLiteral("cpp"), code)));
		QVERIFY2(l.contains(QStringLiteral("add")), qPrintable(l.join(QLatin1Char(','))));
		QVERIFY(!l.contains(QStringLiteral("m_items")));
	}

	void scriptAndPythonTypes()
	{
		Fixture f;
		const QString js = QStringLiteral("class Point {\n  constructor(x, y) {\n    this.x = x;\n    this.y = y;\n  }\n  length() { return 0; }\n}\nconst p = new Point(1, 2);\np.|\n");
		const QStringList l = labels(f.run(at(QStringLiteral("javascript"), js)));
		QVERIFY2(l.contains(QStringLiteral("x")) && l.contains(QStringLiteral("length")), qPrintable(l.join(QLatin1Char(','))));
		const QString py = QStringLiteral("names = ['a', 'b']\nnames.ap|\n");
		QVERIFY(labels(f.run(at(QStringLiteral("python"), py))).contains(QStringLiteral("append")));
		const QString ts = QStringLiteral("let title: string = 'x';\ntitle.toU|\n");
		QVERIFY(labels(f.run(at(QStringLiteral("typescript"), ts))).contains(QStringLiteral("toUpperCase")));
	}

	void expectedTypeRanksCompatibleFirst()
	{
		Fixture f;
		const QString code = QStringLiteral("void f() {\n    QString valueText = \"a\";\n    int valueCount = 2;\n    int total = val|\n}\n");
		const Result r = f.run(at(QStringLiteral("cpp"), code));
		QVERIFY(!r.candidates.isEmpty());
		QCOMPARE(r.candidates.first().label, QStringLiteral("valueCount"));
	}

	void forEachSynthesis_data()
	{
		QTest::addColumn<QString>("language");
		QTest::addColumn<QString>("code");
		QTest::addColumn<QString>("expected");
		QTest::newRow("cpp") << "cpp" << "void f(const std::vector<int> &values) {\n    for|\n}\n" << "for (const auto &value : values) {";
		QTest::newRow("python") << "python" << "def f(users):\n    for|\n" << "for user in users:";
		QTest::newRow("javascript") << "javascript" << "function f() {\n  const entries = [];\n  for|\n}\n" << "for (const entry of entries) {";
		QTest::newRow("go") << "go" << "func f() {\n\tchildren := []string{}\n\tfor|\n}\n" << "for _, child := range children {";
		QTest::newRow("rust") << "rust" << "fn f() {\n    let boxes: Vec<i32> = Vec::new();\n    for|\n}\n" << "for box in &boxes {";
	}

	void forEachSynthesis()
	{
		QFETCH(QString, language);
		QFETCH(QString, code);
		QFETCH(QString, expected);
		Fixture f;
		const QStringList texts = inserts(f.run(at(language, code, Mode::Inline)));
		bool found = false;
		for (const QString &t : texts) {
			found |= t.startsWith(expected);
		}
		QVERIFY2(found, qPrintable(texts.join(QStringLiteral(" || "))));
	}

	void goErrorCheck()
	{
		Fixture f;
		const QString code = QStringLiteral("func load(path string) (int, error) {\n\tdata, err := read(path)\n\t|\n}\n");
		Request r = at(QStringLiteral("go"), code, Mode::Inline);
		r.indentUnit = QStringLiteral("\t");
		const QStringList texts = inserts(f.run(r));
		QVERIFY2(!texts.isEmpty() && texts.first().startsWith(QStringLiteral("if err != nil {\n\t\treturn 0, err")), qPrintable(texts.join(QStringLiteral(" || "))));
	}

	void constructorAssignsNextParameter()
	{
		Fixture f;
		const QString code = QStringLiteral("class Box:\n    def __init__(self, width, height):\n        self.width = width\n        |\n");
		const QStringList texts = inserts(f.run(at(QStringLiteral("python"), code, Mode::Inline)));
		QVERIFY2(texts.contains(QStringLiteral("self.height = height")), qPrintable(texts.join(QStringLiteral(" || "))));
	}

	void accessorsAndConstructor()
	{
		Fixture f;
		const QString code = QStringLiteral("public class Person {\n    private String name;\n    private int age;\n    get|\n}\n");
		const QStringList l = labels(f.run(at(QStringLiteral("java"), code)));
		QVERIFY2(l.contains(QStringLiteral("getName")) && l.contains(QStringLiteral("getAge")), qPrintable(l.join(QLatin1Char(','))));
		const QString ctor = QStringLiteral("class Size {\n    int m_width;\n    int m_height;\npublic:\n    Si|\n};\n");
		const Result r = f.run(at(QStringLiteral("cpp"), ctor));
		bool found = false;
		for (const Candidate &c : r.candidates) {
			found |= c.rule == QLatin1String("constructor") && c.insertText.contains(QStringLiteral(": m_width(width)")) && c.insertText.contains(QStringLiteral(", m_height(height)"));
		}
		QVERIFY2(found, qPrintable(inserts(r).join(QStringLiteral(" || "))));
	}

	void switchOverEnum()
	{
		Fixture f;
		const QString code = QStringLiteral("enum class Color { Red, Green, Blue };\nvoid paint(Color color) {\n    swi|\n}\n");
		const QStringList texts = inserts(f.run(at(QStringLiteral("cpp"), code, Mode::Inline)));
		bool found = false;
		for (const QString &t : texts) {
			found |= t.contains(QStringLiteral("case Color::Red:")) && t.contains(QStringLiteral("case Color::Blue:"));
		}
		QVERIFY2(found, qPrintable(texts.join(QStringLiteral(" || "))));
	}

	void analogyAndSequence()
	{
		Fixture f;
		const QString code = QStringLiteral("void f(Point a, Point b) {\n    a.left = b.left + offset;\n    a.right = b.|\n}\n");
		const QStringList texts = inserts(f.run(at(QStringLiteral("cpp"), code, Mode::Inline)));
		QVERIFY2(texts.contains(QStringLiteral("right + offset;")), qPrintable(texts.join(QStringLiteral(" || "))));
		const QString seq = QStringLiteral("struct V { int x; int y; int z; };\nvoid copy(V &to, const V &from) {\n    to.x = from.x;\n    to.y = from.y;\n    |\n}\n");
		const QStringList next = inserts(f.run(at(QStringLiteral("cpp"), seq, Mode::Inline)));
		QVERIFY2(next.contains(QStringLiteral("to.z = from.z;")), qPrintable(next.join(QStringLiteral(" || "))));
	}

	void validatorRejectsBrokenText()
	{
		const LanguageRules &rules = rulesFor(QStringLiteral("cpp"));
		const Request r = at(QStringLiteral("cpp"), QStringLiteral("void f() {\n    |\n}\n"), Mode::Inline);
		const QList<Token> tokens = Lexer(rules).tokenize(r.text);
		const FileModel model = DeclParser(rules).parse(r.text, tokens);
		const TypeResolver types(rules, model, nullptr);
		const CursorContext ctx = CursorAnalyzer(rules, model, tokens, types).analyze(r.text, r.position);
		const Cancellation cancel(1000);
		const SynthesisInput in { r, rules, model, types, ctx, cancel };
		Candidate c;
		c.insertText = QStringLiteral("if (x) {");
		QVERIFY(!validCandidate(c, in));
		c.insertText = QStringLiteral("if (x) {\n}");
		QVERIFY(validCandidate(c, in));
		c.insertText = QStringLiteral("}"); // duplicates the next line
		QVERIFY(!validCandidate(c, in));
	}

	void projectIndexAndMissingImplementations()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const auto write = [&](const QString &name, const QByteArray &data) {
			QDir().mkpath(QFileInfo(dir.filePath(name)).absolutePath());
			QFile file(dir.filePath(name));
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(data);
		};
		write(QStringLiteral("src/Shape.h"), "#pragma once\n/// A drawable shape.\nclass Shape {\npublic:\n    /// The area in square units.\n    double area() const;\n    void moveBy(int dx, int dy = 0);\n    int id() const { return m_id; }\nprivate:\n    int m_id = 0;\n};\n");
		write(QStringLiteral("src/Shape.cpp"), "#include \"Shape.h\"\n\ndouble Shape::area() const\n{\n    return 0;\n}\n");
		write(QStringLiteral("node_modules/lib/index.js"), "function ignoredFunction() {}\n");
		write(QStringLiteral("build/gen.cpp"), "int ignoredBuild() { return 0; }\n");
		Fixture f;
		ProjectIndex::Options options;
		options.root = dir.path();
		options.cacheFile = dir.filePath(QStringLiteral("cache/index.bin"));
		f.index.setOptions(options);
		QCOMPARE(f.index.scan(Cancellation(5000)), 2);
		QCOMPARE(f.index.lookup(QStringLiteral("cpp"), QStringLiteral("ignoredBuild")).size(), 0);
		QCOMPARE(f.index.lookup(QStringLiteral("javascript"), QStringLiteral("ignoredFunction")).size(), 0);
		const QList<Symbol> shape = f.index.lookup(QStringLiteral("cpp"), QStringLiteral("Shape"));
		QVERIFY(!shape.isEmpty());
		QCOMPARE(shape.first().doc, QStringLiteral("A drawable shape."));
		// Unchanged files are not parsed again; the cache restores everything.
		QCOMPARE(f.index.scan(Cancellation(5000)), 0);
		QVERIFY(f.index.saveCache());
		ProjectIndex restored;
		restored.setOptions(options);
		QVERIFY(restored.loadCache());
		QCOMPARE(restored.members(QStringLiteral("cpp"), QStringLiteral("Shape")).size(), f.index.members(QStringLiteral("cpp"), QStringLiteral("Shape")).size());
		// Shape.cpp defines area() but not moveBy(): "Shape::" offers moveBy with its body.
		Request r = at(QStringLiteral("cpp"), QStringLiteral("#include \"Shape.h\"\n\ndouble Shape::area() const\n{\n    return 0;\n}\n\nvoid Shape::|\n"));
		r.filePath = dir.filePath(QStringLiteral("src/Shape.cpp"));
		const Result result = f.run(r);
		bool moveBy = false;
		bool area = false;
		for (const Candidate &c : result.candidates) {
			moveBy |= c.rule == QLatin1String("implementMethod") && c.insertText.startsWith(QStringLiteral("moveBy(int dx, int dy)\n{"));
			area |= c.rule == QLatin1String("implementMethod") && c.label.startsWith(QStringLiteral("area"));
		}
		QVERIFY2(moveBy, qPrintable(inserts(result).join(QStringLiteral(" || "))));
		QVERIFY(!area);
		// Hover description from the index: documentation of a member declared in another file.
		Request hover = at(QStringLiteral("cpp"), QStringLiteral("#include \"Shape.h\"\nvoid g(const Shape &s) {\n    s.ar|ea();\n}\n"));
		hover.filePath = dir.filePath(QStringLiteral("src/use.cpp"));
		const auto d = f.engine.describe(hover);
		QVERIFY(d.has_value());
		QCOMPARE(d->symbol.name, QStringLiteral("area"));
		QCOMPARE(d->symbol.doc, QStringLiteral("The area in square units."));
	}

	void excludesAndMemoryBudget()
	{
		ProjectIndex index;
		ProjectIndex::Options options;
		options.root = QStringLiteral("/x");
		options.excludes = { QStringLiteral("*.generated.*"), QStringLiteral("third_party") };
		index.setOptions(options);
		QVERIFY(index.excluded(QStringLiteral("a/b.generated.cpp"), false));
		QVERIFY(index.excluded(QStringLiteral("third_party"), true));
		QVERIFY(index.excluded(QStringLiteral("node_modules"), true));
		QVERIFY(!index.excluded(QStringLiteral("src/main.cpp"), false));
		// A tiny budget keeps declarations of the first file and refuses the rest.
		options.memoryBudget = 4000;
		index.setOptions(options);
		QString big;
		for (int i = 0; i < 200; ++i) {
			big += QStringLiteral("int function%1(int a) { return a; }\n").arg(i);
		}
		index.updateFile(QStringLiteral("/x/a.cpp"), QStringLiteral("int small() { return 1; }\n"));
		index.updateFile(QStringLiteral("/x/b.cpp"), big);
		QVERIFY(index.stats().bytes <= 4000);
		QVERIFY(index.stats().truncated);
		QCOMPARE(index.lookup(QStringLiteral("cpp"), QStringLiteral("small")).size(), 1);
	}

	void learningRaisesChoicesAndSkipsSecrets()
	{
		Fixture f;
		const QString code = QStringLiteral("void f() {\n    int alpha = 1;\n    int alpine = 2;\n    int x = al|\n}\n");
		const Request r = at(QStringLiteral("cpp"), code);
		Result before = f.run(r);
		QVERIFY(before.candidates.size() >= 2);
		const QString second = before.candidates.at(1).label;
		Candidate chosen = before.candidates.at(1);
		for (int i = 0; i < 4; ++i) {
			f.learning.accepted(QStringLiteral("cpp"), chosen.context, chosen);
		}
		f.engine.clearCaches();
		Request again = r;
		again.version += 1000;
		QCOMPARE(f.run(again).candidates.first().label, second);
		QVERIFY(LearningStore::looksSecret(QStringLiteral("token = \"abcd1234efgh\"")));
		QVERIFY(LearningStore::looksSecret(QStringLiteral("AKIAABCDEFGHIJKLMNOP")));
		QVERIFY(!LearningStore::looksSecret(QStringLiteral("m_itemCount")));
		Candidate secret;
		secret.label = QStringLiteral("ghp_abcdefghijklmnopqrstuvwxyz0123");
		const int size = f.learning.size();
		f.learning.accepted(QStringLiteral("cpp"), QStringLiteral("x"), secret);
		QCOMPARE(f.learning.size(), size);
		f.learning.setEnabled(false);
		QCOMPARE(f.learning.boost(QStringLiteral("cpp"), chosen.context, chosen), 0.0);
	}

	void cancelledRequestsStop()
	{
		Fixture f;
		Cancellation cancel(1000);
		cancel.cancel();
		const QString code = QStringLiteral("int main() {\n    int value = 0;\n    va|\n}\n");
		QElapsedTimer t;
		t.start();
		f.engine.complete(at(QStringLiteral("cpp"), code), CompletionEngine::Stage::Full, cancel);
		QVERIFY(t.elapsed() < 200);
	}

	void cInterface()
	{
		ryte_completion *e = ryte_completion_create("{\"performance\":\"balanced\",\"learning\":false}");
		QVERIFY(e);
		const QJsonObject request { { QStringLiteral("language"), QStringLiteral("python") },
			{ QStringLiteral("text"), QStringLiteral("count = 1\ncountdown = 2\nprint(cou)") }, { QStringLiteral("position"), 30 } };
		char *out = ryte_completion_complete(e, QJsonDocument(request).toJson().constData());
		const QJsonObject result = QJsonDocument::fromJson(out).object();
		ryte_completion_free(out);
		QStringList names;
		for (const QJsonValue &v : result.value(QStringLiteral("candidates")).toArray()) {
			names << v.toObject().value(QStringLiteral("label")).toString();
		}
		QVERIFY2(names.contains(QStringLiteral("count")) && names.contains(QStringLiteral("countdown")), qPrintable(names.join(QLatin1Char(','))));
		QCOMPARE(ryte_completion_api_version(), 1);
		ryte_completion_destroy(e);
	}

	void latencyPercentiles_data()
	{
		QTest::addColumn<int>("lines");
		QTest::newRow("1k") << 1000;
		QTest::newRow("10k") << 10000;
		QTest::newRow("100k") << 100000;
	}

	void latencyPercentiles()
	{
		QFETCH(int, lines);
		// A C++ file of many small classes and functions.
		QString text;
		text.reserve(lines * 40);
		int written = 0;
		for (int k = 0; written < lines; ++k) {
			text += QStringLiteral("struct Record%1 {\n    int id;\n    std::string label;\n    std::vector<int> values;\n};\n\n").arg(k);
			text += QStringLiteral("int compute%1(const Record%1 &record, int factor) {\n    int total = 0;\n    for (const auto &v : record.values) {\n        total += v * factor;\n    }\n    return total + record.id;\n}\n\n").arg(k);
			written += 15;
		}
		Fixture f;
		f.performance.setMode(AdaptivePerformance::Mode::Balanced);
		QRandomGenerator random(42);
		QList<qint64> list;
		QList<qint64> ghost;
		const int samples = lines >= 100000 ? 60 : 150;
		for (int i = 0; i < samples; ++i) {
			// A caret inside a function body, typing a name or a member.
			int pos = int(random.bounded(text.size()));
			pos = int(text.indexOf(QStringLiteral("    int total = 0;\n"), pos));
			if (pos < 0) {
				pos = int(text.indexOf(QStringLiteral("    int total = 0;\n")));
			}
			pos += 19;
			Request r;
			r.languageId = QStringLiteral("cpp");
			r.filePath = QStringLiteral("/virtual/big.cpp");
			r.version = 100000 + i;
			const QString typed = i % 2 ? QStringLiteral("    record.va") : QStringLiteral("    to");
			r.text = text.left(pos) + typed + QStringLiteral("\n") + text.mid(pos);
			r.position = pos + int(typed.size());
			QElapsedTimer t;
			t.start();
			const Result lr = f.engine.complete(r, CompletionEngine::Stage::Full, Cancellation(1000));
			list << t.elapsed();
			if (i % 2) {
				QVERIFY2(labels(lr).contains(QStringLiteral("values")), qPrintable(labels(lr).join(QLatin1Char(','))));
			}
			r.mode = Mode::Inline;
			t.restart();
			f.engine.complete(r, CompletionEngine::Stage::Full, Cancellation(1000));
			ghost << t.elapsed();
		}
		const auto pct = [](QList<qint64> v, double p) {
			std::sort(v.begin(), v.end());
			return v.at(qBound<qsizetype>(0, qsizetype(p * (v.size() - 1) + 0.5), v.size() - 1));
		};
		qInfo("%d lines (%lld chars), profile %s: list P50 %lld ms, P95 %lld ms, P99 %lld ms; inline P50 %lld ms, P95 %lld ms, P99 %lld ms", lines,
			qint64(text.size()), qPrintable(f.performance.current().name()), pct(list, 0.5), pct(list, 0.95), pct(list, 0.99), pct(ghost, 0.5), pct(ghost, 0.95),
			pct(ghost, 0.99));
		QVERIFY(pct(list, 0.95) < 1000);
		QVERIFY(pct(ghost, 0.95) < 1000);
	}
};

QTEST_GUILESS_MAIN(TestCompletion)
#include "tst_completion.moc"
