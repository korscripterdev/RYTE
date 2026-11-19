#include "completion/syntax/LanguageRules.h"

#include <QHash>

namespace Completion {

namespace {

QSet<QString> words(const char *list)
{
	QSet<QString> out;
	for (const QString &w : QString::fromLatin1(list).split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		out.insert(w);
	}
	return out;
}

LanguageRules cLike(const QString &id, const char *keywords, const char *types)
{
	LanguageRules r;
	r.id = id;
	r.family = Family::CLike;
	r.depth = Depth::Typed;
	r.lineComments = { QStringLiteral("//") };
	r.blockCommentStart = QStringLiteral("/*");
	r.blockCommentEnd = QStringLiteral("*/");
	r.docPrefix = QStringLiteral("///");
	r.typeBeforeName = true;
	r.selfName = QStringLiteral("this");
	r.nullLiteral = QStringLiteral("null");
	r.statementEnd = QStringLiteral(";");
	r.keywords = words(keywords);
	r.typeKeywords = words(types);
	r.controlKeywords = words("if else for while do switch case default try catch finally return break continue throw goto");
	r.keywords += r.typeKeywords + r.controlKeywords;
	r.templateBrackets = true;
	return r;
}

QHash<QString, LanguageRules> build()
{
	QHash<QString, LanguageRules> all;
	// C and C++ share most rules; C++ adds classes, templates and namespaces.
	LanguageRules c = cLike(QStringLiteral("c"), "struct union enum typedef static extern const volatile inline sizeof register restrict auto",
		"void char short int long float double signed unsigned bool size_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t");
	c.hasPointers = true;
	c.nullLiteral = QStringLiteral("NULL");
	c.templateBrackets = false;
	all.insert(c.id, c);
	LanguageRules cpp = cLike(QStringLiteral("cpp"),
		"class struct union enum namespace template typename using typedef public private protected virtual override final static const constexpr "
		"consteval mutable inline explicit friend operator new delete this nullptr true false auto decltype noexcept co_await co_return co_yield "
		"static_cast dynamic_cast const_cast reinterpret_cast extern volatile",
		"void char wchar_t char8_t char16_t char32_t short int long float double signed unsigned bool size_t auto int8_t int16_t int32_t int64_t "
		"uint8_t uint16_t uint32_t uint64_t");
	cpp.hasPointers = true;
	cpp.hasScopeOperator = true;
	cpp.nullLiteral = QStringLiteral("nullptr");
	all.insert(cpp.id, cpp);
	for (const char *alias : { "objective-c", "objective-cpp" }) {
		LanguageRules o = cpp;
		o.id = QString::fromLatin1(alias);
		o.nullLiteral = QStringLiteral("nil");
		all.insert(o.id, o);
	}
	LanguageRules java = cLike(QStringLiteral("java"),
		"class interface enum record extends implements package import public private protected static final abstract synchronized native "
		"transient volatile new this super null true false instanceof var throws",
		"void boolean byte char short int long float double String");
	java.docPrefix = QStringLiteral("/**");
	all.insert(java.id, java);
	LanguageRules csharp = cLike(QStringLiteral("csharp"),
		"class interface struct enum record namespace using public private protected internal static readonly const virtual override abstract "
		"sealed async await new this base null true false var is as out ref in params get set",
		"void bool byte sbyte char short ushort int uint long ulong float double decimal string object");
	csharp.hasScopeOperator = false;
	all.insert(csharp.id, csharp);
	LanguageRules kotlin = cLike(QStringLiteral("kotlin"),
		"class interface object enum data sealed open abstract override private protected public internal fun val var package import "
		"this super null true false is as in out when companion lateinit suspend",
		"Unit Boolean Byte Char Short Int Long Float Double String Any List MutableList Map");
	kotlin.typeBeforeName = false;
	kotlin.statementEnd.clear();
	kotlin.declarationKeywords = words("val var fun class object interface");
	all.insert(kotlin.id, kotlin);
	LanguageRules swift = kotlin;
	swift.id = QStringLiteral("swift");
	swift.keywords = words("class struct enum protocol extension func let var import public private fileprivate internal static self Self nil true false "
						   "guard defer if else for while switch case return break continue throw throws try catch do in as is init deinit");
	swift.declarationKeywords = words("let var func class struct enum protocol");
	swift.selfName = QStringLiteral("self");
	swift.nullLiteral = QStringLiteral("nil");
	all.insert(swift.id, swift);
	LanguageRules dart = cLike(QStringLiteral("dart"), "class abstract extends implements with mixin enum import library part final const var late required "
															 "static this super null true false async await new is as",
		"void int double num bool String List Map Set dynamic Object");
	all.insert(dart.id, dart);
	LanguageRules php = cLike(QStringLiteral("php"), "class interface trait enum function namespace use public private protected static final abstract new "
														   "this null true false echo foreach as fn match",
		"int float string bool array object mixed void");
	php.hasPointers = true; // ->
	php.typeBeforeName = false;
	php.lineComments << QStringLiteral("#");
	all.insert(php.id, php);

	// JavaScript and TypeScript.
	LanguageRules js;
	js.id = QStringLiteral("javascript");
	js.family = Family::Script;
	js.depth = Depth::Typed;
	js.lineComments = { QStringLiteral("//") };
	js.blockCommentStart = QStringLiteral("/*");
	js.blockCommentEnd = QStringLiteral("*/");
	js.docPrefix = QStringLiteral("/**");
	js.selfName = QStringLiteral("this");
	js.nullLiteral = QStringLiteral("null");
	js.statementEnd = QStringLiteral(";");
	js.stringQuotes << QStringLiteral("`");
	js.declarationKeywords = words("let const var function class");
	js.controlKeywords = words("if else for while do switch case default try catch finally return break continue throw");
	js.keywords = words("let const var function class extends new this super null undefined true false typeof instanceof in of async await yield "
						"import export from default static get set delete void") + js.controlKeywords;
	all.insert(js.id, js);
	LanguageRules jsx = js;
	jsx.id = QStringLiteral("javascriptreact");
	all.insert(jsx.id, jsx);
	LanguageRules ts = js;
	ts.id = QStringLiteral("typescript");
	ts.templateBrackets = true;
	ts.keywords += words("interface type enum namespace declare readonly public private protected abstract implements keyof as is any unknown never");
	ts.typeKeywords = words("string number boolean any unknown void never object bigint symbol");
	ts.keywords += ts.typeKeywords;
	all.insert(ts.id, ts);
	LanguageRules tsx = ts;
	tsx.id = QStringLiteral("typescriptreact");
	all.insert(tsx.id, tsx);

	LanguageRules py;
	py.id = QStringLiteral("python");
	py.family = Family::Python;
	py.depth = Depth::Typed;
	py.lineComments = { QStringLiteral("#") };
	py.docPrefix = QStringLiteral("\"\"\"");
	py.indentBlocks = true;
	py.selfName = QStringLiteral("self");
	py.nullLiteral = QStringLiteral("None");
	py.declarationKeywords = words("def class");
	py.controlKeywords = words("if elif else for while try except finally with return break continue raise pass match case");
	py.typeKeywords = words("int float str bool bytes list dict set tuple object None");
	py.keywords = words("def class import from as global nonlocal lambda yield async await in is not and or del assert True False None self") + py.controlKeywords;
	all.insert(py.id, py);

	LanguageRules rust;
	rust.id = QStringLiteral("rust");
	rust.family = Family::Rust;
	rust.depth = Depth::Typed;
	rust.lineComments = { QStringLiteral("//") };
	rust.blockCommentStart = QStringLiteral("/*");
	rust.blockCommentEnd = QStringLiteral("*/");
	rust.docPrefix = QStringLiteral("///");
	rust.hasScopeOperator = true;
	rust.templateBrackets = true;
	rust.selfName = QStringLiteral("self");
	rust.nullLiteral = QStringLiteral("None");
	rust.statementEnd = QStringLiteral(";");
	rust.declarationKeywords = words("let fn struct enum trait impl mod const static type");
	rust.controlKeywords = words("if else for while loop match return break continue");
	rust.typeKeywords = words("i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result");
	rust.keywords = words("let mut fn struct enum trait impl mod pub use crate self Self super const static type where as in ref move async await dyn unsafe true false")
		+ rust.controlKeywords + rust.typeKeywords;
	all.insert(rust.id, rust);

	LanguageRules go;
	go.id = QStringLiteral("go");
	go.family = Family::Go;
	go.depth = Depth::Shallow;
	go.lineComments = { QStringLiteral("//") };
	go.blockCommentStart = QStringLiteral("/*");
	go.blockCommentEnd = QStringLiteral("*/");
	go.docPrefix = QStringLiteral("//");
	go.nullLiteral = QStringLiteral("nil");
	go.stringQuotes << QStringLiteral("`");
	go.declarationKeywords = words("var const func type");
	go.controlKeywords = words("if else for switch case default select return break continue goto defer go fallthrough");
	go.typeKeywords = words("int int8 int16 int32 int64 uint uint8 uint16 uint32 uint64 float32 float64 string bool byte rune error any");
	go.keywords = words("package import var const func type struct interface map chan range nil true false") + go.controlKeywords + go.typeKeywords;
	all.insert(go.id, go);

	LanguageRules lua;
	lua.id = QStringLiteral("lua");
	lua.family = Family::Lua;
	lua.depth = Depth::Shallow;
	lua.lineComments = { QStringLiteral("--") };
	lua.selfName = QStringLiteral("self");
	lua.nullLiteral = QStringLiteral("nil");
	lua.declarationKeywords = words("local function");
	lua.controlKeywords = words("if then else elseif for while repeat until do end return break");
	lua.keywords = words("local function nil true false and or not in goto") + lua.controlKeywords;
	all.insert(lua.id, lua);

	LanguageRules ruby;
	ruby.id = QStringLiteral("ruby");
	ruby.family = Family::Ruby;
	ruby.depth = Depth::Shallow;
	ruby.lineComments = { QStringLiteral("#") };
	ruby.selfName = QStringLiteral("self");
	ruby.nullLiteral = QStringLiteral("nil");
	ruby.declarationKeywords = words("def class module");
	ruby.controlKeywords = words("if elsif else unless case when while until for begin rescue ensure end return break next");
	ruby.keywords = words("def class module do end self nil true false and or not yield require attr_accessor attr_reader") + ruby.controlKeywords;
	all.insert(ruby.id, ruby);
	return all;
}

const QHash<QString, LanguageRules> &table()
{
	static const QHash<QString, LanguageRules> rules = build();
	return rules;
}

} // namespace

const LanguageRules &rulesFor(const QString &languageId)
{
	static const LanguageRules other = [] {
		LanguageRules r;
		r.id = QStringLiteral("other");
		r.lineComments = { QStringLiteral("//"), QStringLiteral("#") };
		return r;
	}();
	const auto it = table().constFind(languageId);
	return it == table().constEnd() ? other : *it;
}

QStringList knownLanguages()
{
	QStringList ids = table().keys();
	ids.sort();
	return ids;
}

QString languageForFile(const QString &path)
{
	static const QHash<QString, QString> byExtension = [] {
		QHash<QString, QString> m;
		const auto add = [&m](const char *language, std::initializer_list<const char *> extensions) {
			for (const char *e : extensions) {
				m.insert(QString::fromLatin1(e), QString::fromLatin1(language));
			}
		};
		add("c", { "c" });
		add("cpp", { "cpp", "cc", "cxx", "c++", "h", "hh", "hpp", "hxx", "inl", "ipp", "ixx" });
		add("objective-c", { "m" });
		add("objective-cpp", { "mm" });
		add("java", { "java" });
		add("csharp", { "cs" });
		add("kotlin", { "kt", "kts" });
		add("swift", { "swift" });
		add("dart", { "dart" });
		add("php", { "php" });
		add("javascript", { "js", "mjs", "cjs" });
		add("javascriptreact", { "jsx" });
		add("typescript", { "ts", "mts", "cts" });
		add("typescriptreact", { "tsx" });
		add("python", { "py", "pyw", "pyi" });
		add("rust", { "rs" });
		add("go", { "go" });
		add("lua", { "lua" });
		add("ruby", { "rb" });
		return m;
	}();
	const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
	const qsizetype slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
	if (dot <= slash) {
		return QString();
	}
	return byExtension.value(path.mid(dot + 1).toLower());
}

bool sameLanguageGroup(const QString &a, const QString &b)
{
	if (a == b) {
		return true;
	}
	const auto group = [](const QString &id) {
		if (id == QLatin1String("c") || id == QLatin1String("cpp") || id.startsWith(QLatin1String("objective-"))) {
			return 1;
		}
		if (id.startsWith(QLatin1String("javascript")) || id.startsWith(QLatin1String("typescript"))) {
			return 2;
		}
		return 0;
	};
	return group(a) != 0 && group(a) == group(b);
}

} // namespace Completion
