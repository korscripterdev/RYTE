#include "core/ProblemExplain.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace ProblemExplain {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("ProblemExplain", text);
}

QString clean(const QString &path)
{
	return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

// Folders inside the project that hold other people's code or generated files.
bool vendored(const QString &relative)
{
	static const QSet<QString> top { QStringLiteral("build"), QStringLiteral("out"), QStringLiteral("_deps"), QStringLiteral(".venv"), QStringLiteral("venv"),
		QStringLiteral("node_modules"), QStringLiteral("target"), QStringLiteral("dist"), QStringLiteral(".gradle") };
	return top.contains(relative.section(QLatin1Char('/'), 0, 0)) || relative.contains(QLatin1String("/node_modules/"))
		|| relative.contains(QLatin1String("/site-packages/")) || relative.contains(QLatin1String("/_deps/"));
}

bool inProject(const QString &path, const QString &root)
{
	if (root.isEmpty()) {
		return false;
	}
	const QString p = clean(path);
	const QString r = clean(root);
	return p.startsWith(r + QLatin1Char('/')) && !vendored(p.mid(r.size() + 1));
}

QString relativeTo(const QString &path, const QString &root)
{
	return root.isEmpty() || !clean(path).startsWith(clean(root) + QLatin1Char('/')) ? QDir::toNativeSeparators(path) : QDir(root).relativeFilePath(path);
}

QString libraryPackage(const QString &path)
{
	struct Rule {
		QRegularExpression re;
		const char *label;
	};
	static const QList<Rule> rules {
		{ QRegularExpression(QStringLiteral("/(?:site|dist)-packages/([^/]+?)(?:\\.py|-[\\d.]+\\.dist-info)?(?:/|$)")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (Python package)") },
		{ QRegularExpression(QStringLiteral("/lib/python3[\\d.]*/(?!site-packages)([^/]+?)(?:\\.py)?(?:/|$)")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (Python standard library)") },
		{ QRegularExpression(QStringLiteral("/node_modules/((?:@[^/]+/)?[^/]+)/")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (npm package)") },
		{ QRegularExpression(QStringLiteral("/(Qt\\w+)\\.framework/")), QT_TRANSLATE_NOOP("ProblemExplain", "Qt (%1)") },
		{ QRegularExpression(QStringLiteral("/include/(?:qt6?/)?(Qt[A-Z]\\w+)/")), QT_TRANSLATE_NOOP("ProblemExplain", "Qt (%1)") },
		{ QRegularExpression(QStringLiteral("/\\.cargo/registry/src/[^/]+/([A-Za-z0-9_\\-]+?)-\\d[^/]*/")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (Rust crate)") },
		{ QRegularExpression(QStringLiteral("/pkg/mod/(.+?)@")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (Go module)") },
		{ QRegularExpression(QStringLiteral("/_deps/([^/]+?)(?:-src|-build)?/")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (CMake dependency)") },
		{ QRegularExpression(QStringLiteral("/(?:opt/homebrew|usr/local)/(?:Cellar|opt)/([^/]+)/")), QT_TRANSLATE_NOOP("ProblemExplain", "%1 (Homebrew)") },
		{ QRegularExpression(QStringLiteral("(?:\\.sdk/|^/usr/include/|/CommandLineTools/|/Windows Kits/)")), QT_TRANSLATE_NOOP("ProblemExplain", "the system SDK") },
	};
	const QString p = clean(path);
	for (const Rule &rule : rules) {
		const QRegularExpressionMatch m = rule.re.match(p);
		if (m.hasMatch()) {
			return tr(rule.label).arg(m.captured(1));
		}
	}
	return QString();
}

QString read(const QString &path, qint64 limit = 512 * 1024)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(limit)) : QString();
}

// The nearest manifest above the file, up to the project folder.
QString projectPackage(const QString &path, const QString &root)
{
	QDir dir = QFileInfo(path).absoluteDir();
	const QString stop = clean(root);
	for (int depth = 0; depth < 40; ++depth) {
		const auto first = [](const QString &text, const char *re) {
			return QRegularExpression(QString::fromLatin1(re), QRegularExpression::MultilineOption).match(text).captured(1);
		};
		QString name;
		if (QFileInfo::exists(dir.filePath(QStringLiteral("Cargo.toml")))) {
			name = first(read(dir.filePath(QStringLiteral("Cargo.toml"))), R"re(^\[package\][^\[]*?^\s*name\s*=\s*"([^"]+)")re");
			if (!name.isEmpty()) {
				return tr("%1 (Rust crate)").arg(name);
			}
		}
		if (QFileInfo::exists(dir.filePath(QStringLiteral("package.json")))) {
			name = first(read(dir.filePath(QStringLiteral("package.json"))), R"re("name"\s*:\s*"([^"]+)")re");
			if (!name.isEmpty()) {
				return tr("%1 (npm package)").arg(name);
			}
		}
		if (QFileInfo::exists(dir.filePath(QStringLiteral("pyproject.toml")))) {
			name = first(read(dir.filePath(QStringLiteral("pyproject.toml"))), R"re(^\s*name\s*=\s*["']([^"']+)["'])re");
			if (!name.isEmpty()) {
				return tr("%1 (Python project)").arg(name);
			}
		}
		if (QFileInfo::exists(dir.filePath(QStringLiteral("go.mod")))) {
			name = first(read(dir.filePath(QStringLiteral("go.mod"))), R"(^module\s+(\S+))");
			if (!name.isEmpty()) {
				return tr("%1 (Go module)").arg(name);
			}
		}
		if (QFileInfo::exists(dir.filePath(QStringLiteral("CMakeLists.txt")))) {
			name = first(read(dir.filePath(QStringLiteral("CMakeLists.txt"))), R"(^\s*project\s*\(\s*([\w.+\-]+))");
			if (!name.isEmpty()) {
				return tr("%1 (CMake project)").arg(name);
			}
		}
		if (clean(dir.absolutePath()) == stop || !dir.cdUp()) {
			break;
		}
	}
	return QString();
}

// Every "file:line" the output mentions, with the line it was on.
struct Reference {
	QString path;
	int line = 0;	// 1-based
	int column = 0; // 1-based, 0 = none
};

QList<Reference> referencesIn(const QString &text, const QString &cwd)
{
	static const QRegularExpression python(QStringLiteral(R"re(File "([^"]+)", line (\d+))re"));
	static const QRegularExpression generic(QStringLiteral(R"re(((?:[A-Za-z]:)?[^\s:()'"<>,]+\.[A-Za-z0-9_+]+):(\d+)(?::(\d+))?)re"));
	QList<Reference> out;
	for (const QRegularExpression *re : { &python, &generic }) {
		auto it = re->globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			QString file = m.captured(1);
			if (file.startsWith(QLatin1String("file://"))) {
				file = file.mid(7);
			}
			const QString path = QFileInfo(file).isAbsolute() ? clean(file) : clean(QDir(cwd).absoluteFilePath(file));
			out << Reference { path, m.captured(2).toInt(), m.captured(3).toInt() };
		}
		if (!out.isEmpty()) {
			break; // a traceback line is not also read as path:line
		}
	}
	return out;
}

bool startsError(const QString &line)
{
	static const QRegularExpression re(QStringLiteral(R"((?:^|\s)(?:fatal )?error(?:\[\w+\])?:|^Traceback \(most recent call last\))"));
	return re.match(line).hasMatch();
}

// The output line that reported the problem.
int lineOf(const QStringList &lines, const ProblemMatchers::Problem &p)
{
	const QString name = QFileInfo(p.path).fileName();
	const QString number = QString::number(p.diagnostic.line + 1);
	for (int i = 0; i < lines.size(); ++i) {
		const QString &l = lines.at(i);
		if (l.contains(name) && (l.contains(QLatin1Char(':') + number) || l.contains(QStringLiteral("line ") + number))) {
			return i;
		}
	}
	return -1;
}

// The project line that led to an error raised elsewhere: a template use or call after it
// ("requested here", "required from here"), else the nearest project line before it (the deepest
// traceback frame of yours, the #include that pulled the header in).
bool projectReference(const QStringList &lines, int at, const QString &root, const QString &cwd, Reference *out)
{
	for (int i = at + 1; i < lines.size() && i <= at + 60; ++i) {
		if (startsError(lines.at(i))) {
			break;
		}
		for (const Reference &r : referencesIn(lines.at(i), cwd)) {
			if (inProject(r.path, root) && QFileInfo::exists(r.path)) {
				*out = r;
				return true;
			}
		}
	}
	for (int i = at - 1; i >= 0 && i >= at - 60; --i) {
		if (i < at - 1 && startsError(lines.at(i)) && !lines.at(i).startsWith(QLatin1String("Traceback"))) {
			break;
		}
		const QList<Reference> refs = referencesIn(lines.at(i), cwd);
		for (auto r = refs.crbegin(); r != refs.crend(); ++r) {
			if (inProject(r->path, root) && QFileInfo::exists(r->path)) {
				*out = *r;
				return true;
			}
		}
	}
	return false;
}

QString qtModuleOf(const QString &header)
{
	static const QList<QPair<QRegularExpression, QString>> modules {
		{ QRegularExpression(QStringLiteral("^Q(Widget|Application|MainWindow|Dialog|PushButton|Label|LineEdit|TextEdit|Layout|HBoxLayout|VBoxLayout|GridLayout|FormLayout|ComboBox|SpinBox|DoubleSpinBox|CheckBox|ToolButton|Menu|MenuBar|MessageBox|FileDialog|ListWidget|TreeWidget|TableWidget|ScrollArea|Splitter|Graphics\\w*|Abstract\\w*View|Style\\w*)$")), QStringLiteral("Widgets") },
		{ QRegularExpression(QStringLiteral("^Q(Image|Painter|Color|Pixmap|Icon|Font\\w*|GuiApplication|Clipboard|Pen|Brush|Transform|KeySequence|Screen|Window|Tablet\\w*|MouseEvent|KeyEvent|Palette|Polygon\\w*|PainterPath|Opengl\\w*)$")), QStringLiteral("Gui") },
		{ QRegularExpression(QStringLiteral("^QNetwork\\w*|^QTcp\\w*|^QUdp\\w*|^QHostAddress$|^QSsl\\w*")), QStringLiteral("Network") },
		{ QRegularExpression(QStringLiteral("^QSql\\w*")), QStringLiteral("Sql") },
		{ QRegularExpression(QStringLiteral("^QSvg\\w*")), QStringLiteral("Svg") },
		{ QRegularExpression(QStringLiteral("^QQml\\w*|^QJSEngine$")), QStringLiteral("Qml") },
		{ QRegularExpression(QStringLiteral("^QQuick\\w*")), QStringLiteral("Quick") },
		{ QRegularExpression(QStringLiteral("^QWebEngine\\w*")), QStringLiteral("WebEngineWidgets") },
		{ QRegularExpression(QStringLiteral("^Q(Media|Audio|Video|Camera)\\w*")), QStringLiteral("Multimedia") },
		{ QRegularExpression(QStringLiteral("^QTest$|^QSignalSpy$")), QStringLiteral("Test") },
		{ QRegularExpression(QStringLiteral("^QtConcurrent\\w*|^QFuture\\w*")), QStringLiteral("Concurrent") },
	};
	const QString name = QFileInfo(header).baseName();
	for (const auto &m : modules) {
		if (m.first.match(name).hasMatch()) {
			return m.second;
		}
	}
	return QStringLiteral("Core");
}

QString pipName(const QString &module)
{
	static const QHash<QString, QString> names { { QStringLiteral("cv2"), QStringLiteral("opencv-python") }, { QStringLiteral("PIL"), QStringLiteral("Pillow") },
		{ QStringLiteral("yaml"), QStringLiteral("PyYAML") }, { QStringLiteral("sklearn"), QStringLiteral("scikit-learn") },
		{ QStringLiteral("bs4"), QStringLiteral("beautifulsoup4") }, { QStringLiteral("dotenv"), QStringLiteral("python-dotenv") },
		{ QStringLiteral("serial"), QStringLiteral("pyserial") }, { QStringLiteral("dateutil"), QStringLiteral("python-dateutil") },
		{ QStringLiteral("jwt"), QStringLiteral("PyJWT") }, { QStringLiteral("Crypto"), QStringLiteral("pycryptodome") } };
	return names.value(module, module);
}

struct Hint {
	QString package; // what is missing, when the error is about a missing package
	QString fix;
};

// A fix for the errors that say exactly what is missing.
Hint hintFor(const QString &message, const QString &context, const QString &target)
{
	const auto match = [](const QString &text, const char *re) { return QRegularExpression(QString::fromLatin1(re)).match(text); };
	QRegularExpressionMatch m;
	if ((m = match(message, R"(No module named '([\w.]+)')")).hasMatch()) {
		const QString pkg = pipName(m.captured(1).section(QLatin1Char('.'), 0, 0));
		return { tr("%1 (Python package, not installed)").arg(pkg),
			tr("Install it in the project's Python environment: python -m pip install %1 (or fix the module name in the import).").arg(pkg) };
	}
	if ((m = match(message, R"(cannot import name '(\w+)' from '([\w.]+)')")).hasMatch()) {
		return { tr("%1 (Python package)").arg(m.captured(2)),
			tr("%1 has no %2: check the spelling, or the package version (python -m pip install -U %3).").arg(m.captured(2), m.captured(1), pipName(m.captured(2).section(QLatin1Char('.'), 0, 0))) };
	}
	if ((m = match(message, R"(Cannot find module '([^']+)')")).hasMatch()) {
		const QString name = m.captured(1);
		if (name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('/'))) {
			return { QString(), tr("No file %1 next to this file: fix the path in the import.").arg(name) };
		}
		const QString pkg = name.startsWith(QLatin1Char('@')) ? name.section(QLatin1Char('/'), 0, 1) : name.section(QLatin1Char('/'), 0, 0);
		return { tr("%1 (npm package, not installed)").arg(pkg), tr("Install it: npm install %1 (or fix the name in the import).").arg(pkg) };
	}
	if ((m = match(message, R"('([^']+)' file not found|([\w/.+\-]+\.(?:h|hpp|hh|hxx)): No such file or directory|^(Q\w+): No such file)")).hasMatch()) {
		const QString header = m.captured(1).isEmpty() ? (m.captured(2).isEmpty() ? m.captured(3) : m.captured(2)) : m.captured(1);
		if (QRegularExpression(QStringLiteral("^Q[A-Z]\\w*$|^Qt\\w+/")).match(header).hasMatch()) {
			const QString module = qtModuleOf(header);
			return { tr("Qt (Qt%1)").arg(module), tr("Add the Qt module to the build: find_package(Qt6 REQUIRED COMPONENTS %1) and target_link_libraries(%2 PRIVATE Qt6::%1), then build again so the include paths are known.")
				.arg(module, target.isEmpty() ? QStringLiteral("<target>") : target) };
		}
		return { tr("the library that provides %1").arg(header),
			tr("Install that library and add it to the build (find_package / target_include_directories / target_link_libraries), or fix the #include name.") };
	}
	if ((m = match(message + QLatin1Char('\n') + context, R"re(Could not find a package configuration file provided by "([\w.\-]+)"|Could NOT find ([\w.\-]+))re")).hasMatch()) {
		const QString pkg = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
		return { tr("%1 (CMake package, not found)").arg(pkg),
			tr("Install %1 (Homebrew, apt, vcpkg…) or tell CMake where it is: -D%1_DIR=<folder with %1Config.cmake> or -DCMAKE_PREFIX_PATH=<install folder>.").arg(pkg) };
	}
	if ((m = match(message, "(?:unresolved import|use of undeclared crate or module|can't find crate for) `(\\w+)")).hasMatch()
		&& !QStringList { QStringLiteral("crate"), QStringLiteral("self"), QStringLiteral("super"), QStringLiteral("std") }.contains(m.captured(1))) {
		return { tr("%1 (Rust crate, not a dependency)").arg(m.captured(1)),
			tr("Add it to Cargo.toml: cargo add %1 (or fix the path if it is a module of yours).").arg(m.captured(1)) };
	}
	if ((m = match(message, R"re(no required module provides package (\S+?);?(?:\s|$)|cannot find package "([^"]+)")re")).hasMatch()) {
		const QString pkg = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
		return { tr("%1 (Go package, not in go.mod)").arg(pkg), tr("Add it: go get %1").arg(pkg) };
	}
	if ((m = match(message, R"(package ([\w.]+) does not exist)")).hasMatch()) {
		return { tr("%1 (Java package, not on the class path)").arg(m.captured(1)),
			tr("Add the dependency that provides %1 to pom.xml or build.gradle, or fix the import.").arg(m.captured(1)) };
	}
	return {};
}

// The add_executable / add_library line of a CMake target.
bool targetLine(const QString &root, const QString &target, Reference *out)
{
	const QString path = QDir(root).filePath(QStringLiteral("CMakeLists.txt"));
	const QStringList lines = read(path, 4 * 1024 * 1024).split(QLatin1Char('\n'));
	const QRegularExpression re(QStringLiteral("^\\s*add_(?:executable|library)\\s*\\(\\s*%1\\b").arg(QRegularExpression::escape(target)), QRegularExpression::CaseInsensitiveOption);
	for (int i = 0; i < lines.size(); ++i) {
		if (re.match(lines.at(i)).hasMatch()) {
			*out = Reference { path, i + 1, 0 };
			return true;
		}
	}
	return false;
}

// Widens a one-character or whole-line underline to the word or the code on the line.
void widen(LspDiagnostic &d, const QString &path, QHash<QString, QStringList> &files)
{
	if (d.endLine != d.line) {
		return;
	}
	auto it = files.find(path);
	if (it == files.end()) {
		it = files.insert(path, read(path, 8 * 1024 * 1024).split(QLatin1Char('\n')));
	}
	const QString text = it->value(d.line);
	if (text.isEmpty()) {
		return;
	}
	const auto word = [](QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); };
	if (d.endCharacter == d.character + 1 && d.character < text.size() && word(text.at(d.character))) {
		int end = d.character;
		while (end < text.size() && word(text.at(end))) {
			++end;
		}
		d.endCharacter = end;
	} else if (d.endCharacter >= 1000 || d.endCharacter <= d.character) {
		int start = 0;
		while (start < text.size() && text.at(start).isSpace()) {
			++start;
		}
		d.character = start;
		d.endCharacter = qMax(start + 1, start + int(text.mid(start).trimmed().size()));
	}
}

} // namespace

QStringList detailLines(const QString &message)
{
	QStringList prefixes;
	for (const char *label : { QT_TRANSLATE_NOOP("ProblemExplain", "Package: %1"), QT_TRANSLATE_NOOP("ProblemExplain", "Build target: %1"),
			 QT_TRANSLATE_NOOP("ProblemExplain", "Where: %1"), QT_TRANSLATE_NOOP("ProblemExplain", "Where: raised in %1%2"),
			 QT_TRANSLATE_NOOP("ProblemExplain", "Where: raised in %1"), QT_TRANSLATE_NOOP("ProblemExplain", "Fix: %1") }) {
		prefixes << tr(label).section(QLatin1Char('%'), 0, 0);
	}
	QStringList out;
	const QStringList lines = message.split(QLatin1Char('\n'));
	for (int i = 1; i < lines.size(); ++i) {
		for (const QString &prefix : std::as_const(prefixes)) {
			if (!prefix.isEmpty() && lines.at(i).startsWith(prefix)) {
				out << lines.at(i);
				break;
			}
		}
	}
	return out;
}

QString packageOf(const QString &path, const QString &root)
{
	return inProject(path, root) ? projectPackage(path, root) : libraryPackage(path);
}

void enrich(QList<ProblemMatchers::Problem> &problems, const QString &output, const QString &root)
{
	QStringList lines = output.split(QLatin1Char('\n'));
	for (QString &l : lines) {
		if (l.endsWith(QLatin1Char('\r'))) {
			l.chop(1);
		}
	}
	// Which CMake target each object file belongs to ("FAILED: CMakeFiles/app.dir/src/a.cpp.o").
	static const QRegularExpression objectRe(QStringLiteral(R"(CMakeFiles/([\w.+\-]+)\.dir/(.+?)\.(?:o|obj)\b)"));
	QList<QPair<QString, QString>> objects; // target, source path from the build folder's view
	QString failedTarget;
	for (const QString &l : std::as_const(lines)) {
		const QRegularExpressionMatch m = objectRe.match(l);
		if (m.hasMatch() && (l.startsWith(QLatin1String("FAILED:")) || l.contains(QLatin1String("***")) || l.contains(QLatin1String("Building")))) {
			objects << qMakePair(m.captured(1), m.captured(2));
		}
		if (l.startsWith(QLatin1String("FAILED: ")) && !m.hasMatch()) {
			failedTarget = QFileInfo(l.mid(8).section(QLatin1Char(' '), 0, 0)).fileName(); // a link step
		}
	}
	const auto targetOf = [&](const QString &path) {
		for (const auto &o : std::as_const(objects)) {
			if (clean(path).endsWith(QLatin1Char('/') + o.second.section(QStringLiteral("__/"), -1))) {
				return o.first;
			}
		}
		return objects.size() == 1 ? objects.first().first : QString();
	};

	QList<ProblemMatchers::Problem> out;
	QSet<QString> seen;
	QHash<QString, QStringList> files;
	for (ProblemMatchers::Problem p : std::as_const(problems)) {
		LspDiagnostic &d = p.diagnostic;
		const int at = lineOf(lines, p);
		const QString context = at >= 0 ? lines.mid(at, 12).join(QLatin1Char('\n')) : QString();
		const QString first = d.message.section(QLatin1Char('\n'), 0, 0);
		const QString where = QStringLiteral("%1:%2").arg(relativeTo(p.path, root)).arg(d.line + 1);
		QString whereLine = tr("Where: %1").arg(where);
		QString fix;
		QString target = inProject(p.path, root) ? targetOf(p.path) : QString();
		if (!inProject(p.path, root) && !root.isEmpty() && at >= 0) {
			// Raised in a library: underline the project line that led there.
			Reference ref;
			if (projectReference(lines, at, root, root, &ref)) {
				const QString library = libraryPackage(p.path);
				whereLine = tr("Where: raised in %1%2").arg(where, library.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(library));
				p.path = ref.path;
				d.line = qMax(0, ref.line - 1);
				d.endLine = d.line;
				d.character = qMax(0, ref.column - 1);
				d.endCharacter = ref.column > 0 ? d.character + 1 : 1000;
				target = targetOf(p.path);
				fix = tr("here — this is the line of your code that led to it; the library usually fails because of what is passed to it from here.");
			}
		}
		const Hint hint = hintFor(first, context, target);
		if (!hint.fix.isEmpty()) {
			fix = hint.fix;
		} else if (fix.isEmpty() && !inProject(p.path, root) && !root.isEmpty()) {
			const QString library = libraryPackage(p.path);
			fix = tr("this file belongs to %1, not to your project; the cause is usually in how your code uses it.").arg(library.isEmpty() ? tr("a library") : library);
		}
		const QString package = hint.package.isEmpty() ? packageOf(p.path, root) : hint.package;
		QStringList details;
		if (!package.isEmpty()) {
			details << tr("Package: %1").arg(package);
		}
		if (!target.isEmpty() && hint.package.isEmpty()) {
			details << tr("Build target: %1").arg(target);
		}
		details << whereLine;
		if (!fix.isEmpty()) {
			details << tr("Fix: %1").arg(fix);
		}
		d.message = (QStringList { d.message } + details).join(QLatin1Char('\n'));
		widen(d, p.path, files);
		const QString key = QStringLiteral("%1|%2|%3").arg(p.path).arg(d.line).arg(first);
		if (!seen.contains(key)) {
			seen.insert(key);
			out << p;
		}
	}

	// Errors that name no file: undefined symbols when linking, a missing library, a missing
	// Node module (with its "Require stack").
	static const QRegularExpression undefinedRe(QStringLiteral(R"re(undefined reference to [`'](.+?)'|^\s+"(.+?)", referenced from:|ld: library '(\S+)' not found|cannot find -l(\S+))re"));
	QStringList symbols;
	QString missingLibrary;
	for (const QString &l : std::as_const(lines)) {
		const QRegularExpressionMatch m = undefinedRe.match(l);
		if (!m.hasMatch()) {
			continue;
		}
		if (!m.captured(3).isEmpty() || !m.captured(4).isEmpty()) {
			missingLibrary = m.captured(3).isEmpty() ? m.captured(4) : m.captured(3);
		} else if (symbols.size() < 5) {
			const QString s = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
			if (!symbols.contains(s)) {
				symbols << s;
			}
		}
	}
	if ((!symbols.isEmpty() || !missingLibrary.isEmpty()) && !root.isEmpty()) {
		QString target = failedTarget;
		Reference ref;
		bool found = !target.isEmpty() && targetLine(root, target, &ref);
		if (!found && objects.size() == 1) {
			target = objects.first().first;
			found = targetLine(root, target, &ref);
		}
		if (!found) {
			// The output names no target that CMakeLists.txt defines: take its only one.
			const QRegularExpression any(QStringLiteral(R"(^\s*add_executable\s*\(\s*([\w.+\-]+))"), QRegularExpression::MultilineOption);
			auto it = any.globalMatch(read(QDir(root).filePath(QStringLiteral("CMakeLists.txt")), 4 * 1024 * 1024));
			QStringList names;
			while (it.hasNext()) {
				names << it.next().captured(1);
			}
			if (names.size() == 1) {
				target = names.first();
				found = targetLine(root, target, &ref);
			}
		}
		if (found) {
			ProblemMatchers::Problem p;
			p.path = ref.path;
			LspDiagnostic &d = p.diagnostic;
			d.line = ref.line - 1;
			d.endLine = d.line;
			d.endCharacter = 1000;
			d.severity = 1;
			d.source = QStringLiteral("linker");
			const QString pkg = projectPackage(ref.path, root);
			QStringList message;
			if (!missingLibrary.isEmpty()) {
				message << tr("Library %1 was not found when linking %2").arg(missingLibrary, target)
						<< tr("Package: lib%1 (not installed, or not on the library path)").arg(missingLibrary)
						<< tr("Fix: install it, or add its folder: target_link_directories(%1 PRIVATE <folder>) / CMAKE_PREFIX_PATH.").arg(target);
			} else {
				message << tr("Undefined symbols when linking %1: %2").arg(target, symbols.join(QStringLiteral(", ")))
						<< (pkg.isEmpty() ? tr("Build target: %1").arg(target) : tr("Package: %1 · build target %2").arg(pkg, target))
						<< tr("Fix: link the library that defines them — target_link_libraries(%1 PRIVATE …) — or add the source file that defines them to this target.").arg(target);
			}
			d.message = message.join(QLatin1Char('\n'));
			widen(d, p.path, files);
			out << p;
		}
	}

	static const QRegularExpression nodeMissing(QStringLiteral(R"(Error: Cannot find module '([^']+)')"));
	for (int i = 0; i < lines.size(); ++i) {
		const QRegularExpressionMatch m = nodeMissing.match(lines.at(i));
		if (!m.hasMatch()) {
			continue;
		}
		for (int j = i + 1; j < lines.size() && j < i + 20; ++j) {
			if (!lines.at(j).startsWith(QLatin1String("- "))) {
				continue;
			}
			const QString file = clean(lines.at(j).mid(2).trimmed());
			if (!inProject(file, root)) {
				continue;
			}
			// The require / import line that names the module.
			const QStringList text = read(file).split(QLatin1Char('\n'));
			for (int k = 0; k < text.size(); ++k) {
				const int col = text.at(k).indexOf(QLatin1Char('\'') + m.captured(1) + QLatin1Char('\''));
				const int col2 = col >= 0 ? col : text.at(k).indexOf(QLatin1Char('"') + m.captured(1) + QLatin1Char('"'));
				if (col2 < 0) {
					continue;
				}
				const Hint hint = hintFor(lines.at(i), QString(), QString());
				ProblemMatchers::Problem p;
				p.path = file;
				p.diagnostic.line = p.diagnostic.endLine = k;
				p.diagnostic.character = col2;
				p.diagnostic.endCharacter = col2 + int(m.captured(1).size()) + 2;
				p.diagnostic.severity = 1;
				p.diagnostic.source = QStringLiteral("node");
				p.diagnostic.message = (QStringList { lines.at(i).trimmed() } << tr("Package: %1").arg(hint.package) << tr("Fix: %1").arg(hint.fix)).join(QLatin1Char('\n'));
				out << p;
				break;
			}
			break;
		}
	}
	// Node.js: "TypeError: …" then "    at f (/path/file.js:10:5)" frames, innermost first.
	static const QRegularExpression nodeError(QStringLiteral(R"(^(?:Uncaught )?([A-Z]\w*(?:Error|Exception))(?: \[[\w_]+\])?: (.*)$)"));
	static const QRegularExpression nodeFrame(QStringLiteral(R"(^\s+at (?:.*?\()?(?:file://)?((?:[A-Za-z]:)?[^():]+):(\d+):(\d+)\)?$)"));
	for (int i = 0; i < lines.size(); ++i) {
		const QRegularExpressionMatch e = nodeError.match(lines.at(i));
		if (!e.hasMatch() || i + 1 >= lines.size() || !nodeFrame.match(lines.at(i + 1)).hasMatch()) {
			continue;
		}
		QString raisedIn;
		for (int j = i + 1; j < lines.size(); ++j) {
			const QRegularExpressionMatch f = nodeFrame.match(lines.at(j));
			if (!f.hasMatch()) {
				break;
			}
			const QString file = clean(f.captured(1));
			if (raisedIn.isEmpty()) {
				raisedIn = QStringLiteral("%1:%2").arg(relativeTo(file, root), f.captured(2));
				if (!libraryPackage(file).isEmpty()) {
					raisedIn += QStringLiteral(" (%1)").arg(libraryPackage(file));
				}
			}
			if (!inProject(file, root) || !QFileInfo::exists(file)) {
				continue;
			}
			ProblemMatchers::Problem p;
			p.path = file;
			p.diagnostic.line = p.diagnostic.endLine = f.captured(2).toInt() - 1;
			p.diagnostic.character = f.captured(3).toInt() - 1;
			p.diagnostic.endCharacter = p.diagnostic.character + 1;
			p.diagnostic.severity = 1;
			p.diagnostic.source = QStringLiteral("node");
			const QString package = projectPackage(file, root);
			QStringList message { QStringLiteral("%1: %2").arg(e.captured(1), e.captured(2)) };
			if (!package.isEmpty()) {
				message << tr("Package: %1").arg(package);
			}
			message << tr("Where: raised in %1").arg(raisedIn);
			if (j > i + 1) {
				message << tr("Fix: here — this is the line of your code that led to it; the library usually fails because of what is passed to it from here.");
			}
			p.diagnostic.message = message.join(QLatin1Char('\n'));
			widen(p.diagnostic, p.path, files);
			out << p;
			break;
		}
	}
	problems = out;
}

} // namespace ProblemExplain
