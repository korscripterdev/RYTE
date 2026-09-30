#include "editor/Languages.h"

#include <QFileInfo>
#include <QList>

namespace {

QSet<QString> words(const char *list)
{
	QSet<QString> set;
	for (const QString &w : QString::fromLatin1(list).split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		set.insert(w);
	}
	return set;
}

QList<LanguageDef> buildLanguages()
{
	QList<LanguageDef> langs;

	LanguageDef plain;
	plain.id = "plaintext";
	plain.name = "Plain Text";
	plain.singleQuoteStrings = false;
	langs << plain;

	LanguageDef cpp;
	cpp.id = "cpp";
	cpp.name = "C++";
	cpp.extensions = { "cpp", "cc", "cxx", "c++", "hpp", "hh", "hxx", "h++", "h", "inl", "ipp", "ixx", "cppm", "ino", "cu", "cuh", "mm" };
	cpp.keywords = words("alignas alignof and asm auto break case catch class co_await co_return co_yield concept const consteval constexpr constinit "
		"const_cast continue decltype default delete do dynamic_cast else enum explicit export extern for friend goto if inline mutable "
		"namespace new noexcept not operator or private protected public register reinterpret_cast requires return sizeof static "
		"static_assert static_cast struct switch template this thread_local throw try typedef typeid typename union using virtual "
		"volatile while override final import module");
	cpp.types = words("bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t size_t ssize_t ptrdiff_t "
		"int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t std string vector map unordered_map set "
		"unique_ptr shared_ptr weak_ptr optional variant array span string_view");
	cpp.constants = words("true false nullptr NULL this");
	cpp.lineComments = { "//" };
	cpp.blockCommentStart = "/*";
	cpp.blockCommentEnd = "*/";
	cpp.preprocessor = true;
	langs << cpp;

	LanguageDef c = cpp;
	c.id = "c";
	c.name = "C";
	c.extensions = { "c" };
	c.keywords = words("auto break case const continue default do else enum extern for goto if inline register restrict return sizeof static "
		"struct switch typedef union volatile while _Alignas _Alignof _Atomic _Bool _Complex _Generic _Noreturn _Static_assert _Thread_local");
	c.types = words("char double float int long short signed unsigned void bool size_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t FILE");
	c.constants = words("true false NULL");
	langs << c;

	LanguageDef cs;
	cs.id = "csharp";
	cs.name = "C#";
	cs.extensions = { "cs", "csx" };
	cs.keywords = words("abstract as async await base break case catch checked class const continue default delegate do else enum event explicit "
		"extern finally fixed for foreach get goto if implicit in init interface internal is lock namespace new operator out override params "
		"partial private protected public readonly record ref required return sealed set sizeof stackalloc static struct switch this throw "
		"try typeof unchecked unsafe using value var virtual volatile when where while yield file global scoped with not and or");
	cs.types = words("bool byte char decimal double dynamic float int long nint nuint object sbyte short string uint ulong ushort void "
		"Task List Dictionary IEnumerable Span Memory");
	cs.constants = words("true false null");
	cs.lineComments = { "//" };
	cs.blockCommentStart = "/*";
	cs.blockCommentEnd = "*/";
	cs.preprocessor = true;
	cs.capitalizedAreTypes = true;
	cs.tripleQuotes = true;
	langs << cs;

	LanguageDef java;
	java.id = "java";
	java.name = "Java";
	java.extensions = { "java", "jav" };
	java.keywords = words("abstract assert break case catch class const continue default do else enum exports extends final finally for goto if "
		"implements import instanceof interface module native new non-sealed open opens package permits private protected provides public "
		"record requires return sealed static strictfp super switch synchronized this throw throws to transient transitive try uses var "
		"volatile while with yield");
	java.types = words("boolean byte char double float int long short void String Object Integer Long Double Boolean List Map Set");
	java.constants = words("true false null");
	java.lineComments = { "//" };
	java.blockCommentStart = "/*";
	java.blockCommentEnd = "*/";
	java.annotations = true;
	java.capitalizedAreTypes = true;
	java.tripleQuotes = true;
	langs << java;

	LanguageDef kotlin;
	kotlin.id = "kotlin";
	kotlin.name = "Kotlin";
	kotlin.extensions = { "kt", "kts", "ktm" };
	kotlin.keywords = words("abstract actual annotation as break by catch class companion const constructor continue crossinline data delegate do "
		"dynamic else enum expect external field file final finally for fun get if import in infix init inline inner interface internal is "
		"lateinit noinline object open operator out override package param private property protected public receiver reified return sealed "
		"set setparam super suspend tailrec this throw try typealias typeof val value var vararg when where while");
	kotlin.types = words("Any Boolean Byte Char Double Float Int Long Nothing Short String Unit Array List Map Set MutableList MutableMap");
	kotlin.constants = words("true false null this it");
	kotlin.lineComments = { "//" };
	kotlin.blockCommentStart = "/*";
	kotlin.blockCommentEnd = "*/";
	kotlin.annotations = true;
	kotlin.capitalizedAreTypes = true;
	kotlin.tripleQuotes = true;
	langs << kotlin;

	LanguageDef groovy;
	groovy.id = "groovy";
	groovy.name = "Groovy / Gradle";
	groovy.extensions = { "gradle", "groovy", "gvy", "gy", "gsh" };
	groovy.fileNames = { "Jenkinsfile" };
	groovy.keywords = words("abstract as assert break case catch class const continue def default do else enum extends final finally for goto if "
		"implements import in instanceof interface native new package private protected public return static super switch synchronized "
		"this throw throws trait transient try var void volatile while plugins dependencies repositories implementation api testImplementation "
		"compileOnly runtimeOnly apply task tasks allprojects subprojects buildscript android kotlin java application");
	groovy.constants = words("true false null it");
	groovy.lineComments = { "//" };
	groovy.blockCommentStart = "/*";
	groovy.blockCommentEnd = "*/";
	groovy.annotations = true;
	groovy.capitalizedAreTypes = true;
	groovy.tripleQuotes = true;
	langs << groovy;

	LanguageDef py;
	py.id = "python";
	py.name = "Python";
	py.extensions = { "py", "pyw", "pyi", "pyx" };
	py.keywords = words("and as assert async await break class continue def del elif else except finally for from global if import in is lambda "
		"nonlocal not or pass raise return try while with yield match case type");
	py.types = words("int float str bool bytes list dict set tuple object complex frozenset bytearray range type");
	py.constants = words("True False None self cls __name__ __main__ __init__ __file__");
	py.lineComments = { "#" };
	py.tripleQuotes = true;
	py.annotations = true;
	py.indentAfterColon = true;
	langs << py;

	LanguageDef js;
	js.id = "javascript";
	js.name = "JavaScript";
	js.extensions = { "js", "mjs", "cjs", "jsx" };
	js.keywords = words("async await break case catch class const continue debugger default delete do else export extends finally for from function "
		"get if import in instanceof let new of return set static super switch this throw try typeof var void while with yield");
	js.constants = words("true false null undefined NaN Infinity");
	js.lineComments = { "//" };
	js.blockCommentStart = "/*";
	js.blockCommentEnd = "*/";
	js.backtickStrings = true;
	js.capitalizedAreTypes = true;
	langs << js;

	LanguageDef ts = js;
	ts.id = "typescript";
	ts.name = "TypeScript";
	ts.extensions = { "ts", "tsx", "mts", "cts" };
	ts.keywords += words("abstract as declare enum implements interface keyof namespace private protected public readonly type satisfies infer is");
	ts.types = words("string number boolean any unknown never void object bigint symbol");
	ts.annotations = true;
	langs << ts;

	LanguageDef rust;
	rust.id = "rust";
	rust.name = "Rust";
	rust.extensions = { "rs" };
	rust.keywords = words("as async await break const continue crate dyn else enum extern fn for if impl in let loop match mod move mut pub ref "
		"return self Self static struct super trait type unsafe use where while");
	rust.types = words("i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result Box");
	rust.constants = words("true false None Some Ok Err");
	rust.lineComments = { "//" };
	rust.blockCommentStart = "/*";
	rust.blockCommentEnd = "*/";
	rust.capitalizedAreTypes = true;
	rust.singleQuoteStrings = false;
	langs << rust;

	LanguageDef go;
	go.id = "go";
	go.name = "Go";
	go.extensions = { "go" };
	go.keywords = words("break case chan const continue default defer else fallthrough for func go goto if import interface map package range "
		"return select struct switch type var");
	go.types = words("bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 uint32 uint64 uintptr any");
	go.constants = words("true false nil iota");
	go.lineComments = { "//" };
	go.blockCommentStart = "/*";
	go.blockCommentEnd = "*/";
	go.backtickStrings = true;
	langs << go;

	LanguageDef json;
	json.id = "json";
	json.name = "JSON";
	json.extensions = { "json", "jsonc", "json5", "code-workspace" };
	json.fileNames = { ".clang-format", ".clangd" };
	json.constants = words("true false null");
	json.lineComments = { "//" };
	json.blockCommentStart = "/*";
	json.blockCommentEnd = "*/";
	json.keyValue = true;
	langs << json;

	LanguageDef cmake;
	cmake.id = "cmake";
	cmake.name = "CMake";
	cmake.extensions = { "cmake" };
	cmake.fileNames = { "CMakeLists.txt", "CMakePresets.json" };
	cmake.keywords = words("if elseif else endif foreach endforeach while endwhile function endfunction macro endmacro return break continue "
		"project cmake_minimum_required add_executable add_library target_link_libraries target_include_directories target_compile_definitions "
		"target_compile_options set unset option message find_package include add_subdirectory install list string file get_filename_component "
		"set_target_properties FetchContent_Declare FetchContent_MakeAvailable add_custom_command add_custom_target configure_file");
	cmake.constants = words("ON OFF TRUE FALSE PUBLIC PRIVATE INTERFACE REQUIRED COMPONENTS STATIC SHARED");
	cmake.lineComments = { "#" };
	cmake.singleQuoteStrings = false;
	cmake.caseInsensitive = true;
	langs << cmake;

	LanguageDef xml;
	xml.id = "xml";
	xml.name = "XML / HTML";
	xml.extensions = { "xml", "csproj", "fsproj", "vbproj", "props", "targets", "sln", "pom", "xaml", "axaml", "svg", "plist", "html", "htm", "xhtml", "ui", "qrc", "resx", "manifest" };
	xml.blockCommentStart = "<!--";
	xml.blockCommentEnd = "-->";
	xml.markup = true;
	langs << xml;

	LanguageDef md;
	md.id = "markdown";
	md.name = "Markdown";
	md.extensions = { "md", "markdown", "mdx" };
	md.singleQuoteStrings = false;
	md.backtickStrings = true;
	langs << md;

	LanguageDef sh;
	sh.id = "shellscript";
	sh.name = "Shell";
	sh.extensions = { "sh", "bash", "zsh", "command" };
	sh.fileNames = { "gradlew", ".bashrc", ".zshrc", ".profile" };
	sh.keywords = words("if then else elif fi case esac for select while until do done in function time coproc return exit export local readonly "
		"declare source alias echo cd set unset shift");
	sh.constants = words("true false");
	sh.lineComments = { "#" };
	langs << sh;

	LanguageDef ps;
	ps.id = "powershell";
	ps.name = "PowerShell / Batch";
	ps.extensions = { "ps1", "psm1", "psd1", "bat", "cmd" };
	ps.keywords = words("begin break catch class continue data define do dynamicparam else elseif end exit filter finally for foreach from function "
		"if in param process return switch throw trap try until using var while echo set goto call setlocal endlocal rem");
	ps.constants = words("$true $false $null");
	ps.lineComments = { "#", "::", "REM " };
	ps.blockCommentStart = "<#";
	ps.blockCommentEnd = "#>";
	ps.caseInsensitive = true;
	langs << ps;

	LanguageDef yaml;
	yaml.id = "yaml";
	yaml.name = "YAML";
	yaml.extensions = { "yml", "yaml" };
	yaml.constants = words("true false null yes no on off");
	yaml.lineComments = { "#" };
	yaml.keyValue = true;
	langs << yaml;

	LanguageDef ini;
	ini.id = "ini";
	ini.name = "TOML / INI / Properties";
	ini.extensions = { "toml", "ini", "cfg", "conf", "properties", "editorconfig", "env" };
	ini.fileNames = { ".gitignore", ".gitattributes", ".editorconfig", "gradle.properties", ".env" };
	ini.constants = words("true false");
	ini.lineComments = { "#", ";" };
	ini.keyValue = true;
	ini.tripleQuotes = true;
	langs << ini;

	LanguageDef diff;
	diff.id = "diff";
	diff.name = "Diff";
	diff.extensions = { "diff", "patch" };
	langs << diff;

	return langs;
}

const QList<LanguageDef> &registry()
{
	static const QList<LanguageDef> langs = buildLanguages();
	return langs;
}

} // namespace

namespace Languages {

const LanguageDef &plainText()
{
	return registry().first();
}

const LanguageDef &byId(const QString &id)
{
	for (const LanguageDef &l : registry()) {
		if (l.id == id) {
			return l;
		}
	}
	return plainText();
}

const LanguageDef &forFile(const QString &filePath)
{
	const QFileInfo fi(filePath);
	const QString name = fi.fileName();
	if (name.endsWith(QLatin1String(".gradle.kts"))) {
		return byId(QStringLiteral("kotlin"));
	}
	for (const LanguageDef &l : registry()) {
		if (l.fileNames.contains(name)) {
			return l;
		}
	}
	const QString ext = fi.suffix().toLower();
	for (const LanguageDef &l : registry()) {
		if (l.extensions.contains(ext)) {
			return l;
		}
	}
	return plainText();
}

QList<const LanguageDef *> all()
{
	QList<const LanguageDef *> out;
	for (const LanguageDef &l : registry()) {
		out << &l;
	}
	return out;
}

bool isFontFile(const QString &filePath)
{
	static const QStringList exts = { "ttf", "otf", "woff", "woff2", "ttc", "otc" };
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

bool isImageFile(const QString &filePath)
{
	static const QStringList exts = { "png", "jpg", "jpeg", "gif", "bmp", "webp", "ico" };
	return exts.contains(QFileInfo(filePath).suffix().toLower());
}

}
