#include "testing/JUnit.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace JUnit {

namespace {

bool exists(const QString &dir, const char *name)
{
	return QFileInfo::exists(QDir(dir).filePath(QString::fromLatin1(name)));
}

// "adds()" → "adds", "adds(int, int)[2]" → "adds", "adds two numbers()" → "adds two numbers".
QString methodOf(const QString &testcaseName)
{
	const qsizetype paren = testcaseName.indexOf(QLatin1Char('('));
	QString m = paren >= 0 ? testcaseName.left(paren) : testcaseName;
	const qsizetype bracket = m.indexOf(QLatin1Char('['));
	if (bracket > 0) {
		m = m.left(bracket);
	}
	return m.trimmed();
}

} // namespace

bool isTestSource(const QString &path)
{
	const QString p = QDir::fromNativeSeparators(path);
	if (!p.endsWith(QLatin1String(".java")) && !p.endsWith(QLatin1String(".kt"))) {
		return false;
	}
	static const QRegularExpression named(QStringLiteral("(Test|Tests|IT|Spec)\\.(java|kt)$"));
	return p.contains(QLatin1String("/src/test/")) || named.match(p).hasMatch();
}

QList<Found> scan(const QString &source, bool kotlin)
{
	QList<Found> out;
	static const QRegularExpression packageRe(QStringLiteral("^\\s*package\\s+([\\w.]+)"));
	static const QRegularExpression classRe(QStringLiteral("^\\s*(?:[\\w@]+\\s+)*(?:class|object)\\s+(\\w+)"));
	static const QRegularExpression annotation(QStringLiteral("@(?:org\\.junit\\.(?:jupiter\\.api\\.)?)?(Test|ParameterizedTest|RepeatedTest|TestFactory|TestTemplate)\\b"));
	static const QRegularExpression javaMethod(QStringLiteral("^\\s*(?:(?:public|protected|private|static|final|synchronized|default|abstract)\\s+)*(?:<[^>]+>\\s+)?[\\w<>\\[\\],.? ]+?\\s+(\\w+)\\s*\\("));
	static const QRegularExpression kotlinMethod(QStringLiteral("\\bfun\\s+(?:`([^`]+)`|(\\w+))\\s*\\("));
	QString package;
	QString cls;
	bool pending = false;
	const QStringList lines = source.split(QLatin1Char('\n'));
	for (int i = 0; i < lines.size(); ++i) {
		const QString &l = lines.at(i);
		if (const QRegularExpressionMatch m = packageRe.match(l); m.hasMatch()) {
			package = m.captured(1);
			continue;
		}
		if (const QRegularExpressionMatch m = classRe.match(l); m.hasMatch() && !l.contains(QLatin1String("fun "))) {
			// Nested classes (JUnit 5 @Nested) are named Outer$Inner in reports: keep the outermost.
			if (cls.isEmpty()) {
				cls = m.captured(1);
			}
			continue;
		}
		if (annotation.match(l).hasMatch()) {
			pending = true;
		}
		if (!pending) {
			continue;
		}
		QString name;
		if (kotlin) {
			if (const QRegularExpressionMatch m = kotlinMethod.match(l); m.hasMatch()) {
				name = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
			}
		} else {
			// "@Test void deep() { }": the annotations may share the line with the method.
			static const QRegularExpression annotations(QStringLiteral("@[\\w.]+(?:\\([^)]*\\))?\\s*"));
			const QString code = QString(l).remove(annotations);
			if (const QRegularExpressionMatch m = javaMethod.match(code); m.hasMatch() && !code.trimmed().isEmpty()) {
				name = m.captured(1);
			}
		}
		if (!name.isEmpty() && !cls.isEmpty()) {
			out << Found { package.isEmpty() ? cls : package + QLatin1Char('.') + cls, name, i };
			pending = false;
		}
	}
	return out;
}

Module moduleOf(const QString &file, const QString &root)
{
	Module m;
	const QString top = QDir::cleanPath(root);
	for (QString dir = QFileInfo(file).absolutePath(); dir.startsWith(top); dir = QFileInfo(dir).absolutePath()) {
		if (m.tool == Tool::None) {
			if (exists(dir, "build.gradle") || exists(dir, "build.gradle.kts")) {
				m = Module { Tool::Gradle, dir, dir };
			} else if (exists(dir, "pom.xml")) {
				m = Module { Tool::Maven, dir, dir };
			}
		}
		// Gradle runs from the folder with the wrapper or settings file, for the module with -p.
		if (m.tool == Tool::Gradle && (exists(dir, "gradlew") || exists(dir, "settings.gradle") || exists(dir, "settings.gradle.kts"))) {
			m.runDir = dir;
		}
		if (dir == top || QFileInfo(dir).absolutePath() == dir) {
			break;
		}
	}
	return m;
}

QStringList command(const Module &m, const QString &gradle, const QStringList &tests, QString *program)
{
	QStringList args;
	if (m.tool == Tool::Gradle) {
		*program = gradle;
		args << QStringLiteral("test") << QStringLiteral("--console=plain");
		if (m.dir != m.runDir) {
			args << QStringLiteral("-p") << m.dir;
		}
		for (const QString &t : tests) {
			QString filter = t;
			filter.replace(QLatin1Char('#'), QLatin1Char('.'));
			args << QStringLiteral("--tests") << filter;
		}
	} else if (m.tool == Tool::Maven) {
		*program = QStringLiteral("mvn");
		args << QStringLiteral("-B") << QStringLiteral("test");
		if (!tests.isEmpty()) {
			// Surefire: Class#m1+m2,Other — methods of one class are joined with +.
			QMap<QString, QStringList> byClass;
			for (const QString &t : tests) {
				byClass[t.section(QLatin1Char('#'), 0, 0)] << t.section(QLatin1Char('#'), 1);
			}
			QStringList parts;
			for (auto it = byClass.constBegin(); it != byClass.constEnd(); ++it) {
				QStringList methods = it.value();
				methods.removeAll(QString());
				parts << (methods.isEmpty() ? it.key() : it.key() + QLatin1Char('#') + methods.join(QLatin1Char('+')));
			}
			args << QStringLiteral("-Dtest=%1").arg(parts.join(QLatin1Char(','))) << QStringLiteral("-Dsurefire.failIfNoSpecifiedTests=false");
		}
	}
	return args;
}

QHash<QString, Result> parseReport(const QByteArray &xml, QString *failures)
{
	QHash<QString, Result> out;
	QXmlStreamReader r(xml);
	QString key;
	Result current = Result::Passed;
	while (!r.atEnd()) {
		r.readNext();
		if (r.isStartElement()) {
			if (r.name() == QLatin1String("testcase")) {
				key = r.attributes().value(QStringLiteral("classname")).toString() + QLatin1Char('#') + methodOf(r.attributes().value(QStringLiteral("name")).toString());
				current = Result::Passed;
			} else if (!key.isEmpty() && (r.name() == QLatin1String("failure") || r.name() == QLatin1String("error"))) {
				current = Result::Failed;
				if (failures) {
					*failures += key + QStringLiteral(": ") + r.attributes().value(QStringLiteral("message")).toString() + QLatin1Char('\n');
				}
			} else if (!key.isEmpty() && r.name() == QLatin1String("skipped")) {
				current = Result::Skipped;
			}
		} else if (r.isEndElement() && r.name() == QLatin1String("testcase") && !key.isEmpty()) {
			// A parametrized method fails when any of its cases fails.
			if (out.value(key, Result::Passed) != Result::Failed) {
				out.insert(key, current);
			}
			key.clear();
		}
	}
	return out;
}

QHash<QString, Result> readReports(const Module &m, const QDateTime &since, QString *failures)
{
	QHash<QString, Result> out;
	const QString dir = QDir(m.dir).filePath(m.tool == Tool::Gradle ? QStringLiteral("build/test-results") : QStringLiteral("target/surefire-reports"));
	QDirIterator it(dir, { QStringLiteral("*.xml") }, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		if (since.isValid() && it.fileInfo().lastModified() < since.addSecs(-2)) {
			continue; // from an earlier run
		}
		QFile f(path);
		if (f.open(QIODevice::ReadOnly)) {
			const QHash<QString, Result> one = parseReport(f.readAll(), failures);
			for (auto r = one.constBegin(); r != one.constEnd(); ++r) {
				out.insert(r.key(), r.value());
			}
		}
	}
	return out;
}

} // namespace JUnit
