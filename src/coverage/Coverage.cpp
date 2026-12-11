#include "coverage/Coverage.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("Coverage", text);
}

} // namespace

int FileCoverage::covered() const
{
	int n = 0;
	for (auto it = lines.cbegin(); it != lines.cend(); ++it) {
		n += it.value() > 0;
	}
	return n;
}

FileCoverage &Coverage::entry(const QString &name, const QStringList &dirs)
{
	QString path = QDir::cleanPath(QDir::fromNativeSeparators(name));
	bool found = false;
	if (QFileInfo(path).isAbsolute()) {
		found = QFileInfo::exists(path);
	} else {
		for (const QString &dir : dirs) {
			const QString candidate = QDir::cleanPath(QDir(dir).filePath(path));
			if (QFileInfo::exists(candidate)) {
				path = candidate;
				found = true;
				break;
			}
		}
	}
	auto it = m_index.constFind(path);
	if (it != m_index.constEnd()) {
		return files[it.value()];
	}
	FileCoverage f;
	f.path = path;
	f.found = found;
	files.append(f);
	m_index.insert(path, int(files.size()) - 1);
	return files.last();
}

void Coverage::finish()
{
	std::sort(files.begin(), files.end(), [](const FileCoverage &a, const FileCoverage &b) { return a.path < b.path; });
	m_index.clear();
	for (int i = 0; i < files.size(); ++i) {
		m_index.insert(files.at(i).path, i);
	}
}

bool Coverage::parseLcov(const QString &text, const QStringList &dirs, Coverage *out)
{
	FileCoverage *current = nullptr;
	bool any = false;
	for (const QString &raw : text.split(QLatin1Char('\n'))) {
		const QString line = raw.trimmed();
		if (line.startsWith(QLatin1String("SF:"))) {
			current = &out->entry(line.mid(3), dirs);
			any = true;
		} else if (line.startsWith(QLatin1String("DA:")) && current) {
			const QStringList parts = line.mid(3).split(QLatin1Char(','));
			bool okLine = false;
			const int number = parts.value(0).toInt(&okLine);
			if (okLine && number > 0) {
				current->lines[number] += qMax<qint64>(0, parts.value(1).toLongLong()); // the same file twice (two test runs): counts add up
			}
		} else if (line == QLatin1String("end_of_record")) {
			current = nullptr;
		}
	}
	out->finish();
	return any;
}

bool Coverage::parseCobertura(const QByteArray &xml, const QStringList &dirs, Coverage *out, QString *error)
{
	QXmlStreamReader r(xml);
	QStringList searchDirs = dirs;
	FileCoverage *current = nullptr;
	int methodDepth = 0;
	bool any = false;
	while (!r.atEnd()) {
		r.readNext();
		if (r.isStartElement()) {
			const auto name = r.name();
			if (name == QLatin1String("source")) {
				searchDirs.prepend(r.readElementText().trimmed());
			} else if (name == QLatin1String("class")) {
				current = &out->entry(r.attributes().value(QLatin1String("filename")).toString(), searchDirs);
				any = true;
			} else if (name == QLatin1String("method")) {
				++methodDepth; // a method repeats its class's lines
			} else if (name == QLatin1String("line") && current && methodDepth == 0) {
				const int number = r.attributes().value(QLatin1String("number")).toInt();
				const qint64 hits = r.attributes().value(QLatin1String("hits")).toLongLong();
				if (number > 0) {
					qint64 &slot = current->lines[number];
					slot = qMax(slot, hits); // one file split into several classes repeats lines
				}
			}
		} else if (r.isEndElement()) {
			if (r.name() == QLatin1String("method")) {
				--methodDepth;
			} else if (r.name() == QLatin1String("class")) {
				current = nullptr;
			}
		}
	}
	if (r.hasError()) {
		*error = r.errorString();
		return false;
	}
	out->finish();
	return any;
}

bool Coverage::parseGo(const QString &text, const QString &root, Coverage *out)
{
	// "example.com/m/pkg/file.go:12.34,15.2 3 1": import path, block start and end, statements, count.
	static const QRegularExpression blockRe(QStringLiteral("^(.+):(\\d+)\\.\\d+,(\\d+)\\.\\d+ \\d+ (\\d+)$"));
	static const QRegularExpression moduleRe(QStringLiteral("^module\\s+(\\S+)"), QRegularExpression::MultilineOption);
	QString module;
	QFile goMod(QDir(root).filePath(QStringLiteral("go.mod")));
	if (goMod.open(QIODevice::ReadOnly)) {
		module = moduleRe.match(QString::fromUtf8(goMod.readAll())).captured(1);
	}
	bool any = false;
	for (const QString &raw : text.split(QLatin1Char('\n'))) {
		const QRegularExpressionMatch m = blockRe.match(raw.trimmed());
		if (!m.hasMatch()) {
			continue;
		}
		QString name = m.captured(1);
		if (!module.isEmpty() && name.startsWith(module + QLatin1Char('/'))) {
			name = name.mid(module.size() + 1);
		}
		FileCoverage &f = out->entry(name, { root });
		const qint64 count = m.captured(4).toLongLong();
		for (int line = m.captured(2).toInt(); line <= m.captured(3).toInt(); ++line) {
			qint64 &slot = f.lines[line];
			slot = qMax(slot, count); // shortcut: a line shared by a run and a skipped block counts as run
		}
		any = true;
	}
	out->finish();
	return any;
}

bool Coverage::load(const QString &reportPath, const QString &root, Coverage *out, QString *error)
{
	*out = Coverage();
	out->report = reportPath;
	QFile file(reportPath);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = tr("Could not read %1: %2").arg(reportPath, file.errorString());
		return false;
	}
	const QByteArray data = file.readAll();
	QStringList dirs;
	if (!root.isEmpty()) {
		dirs << root;
	}
	dirs << QFileInfo(reportPath).absolutePath();
	const QByteArray head = data.left(512).trimmed();
	bool ok = false;
	if (head.startsWith("<?xml") || head.startsWith("<coverage")) {
		ok = parseCobertura(data, dirs, out, error);
	} else if (head.startsWith("mode:")) {
		ok = parseGo(QString::fromUtf8(data), root.isEmpty() ? QFileInfo(reportPath).absolutePath() : root, out);
	} else {
		ok = parseLcov(QString::fromUtf8(data), dirs, out);
	}
	if (!ok && error->isEmpty()) {
		*error = tr("%1 is not a coverage report RYTE can read (LCOV, Cobertura XML or Go coverage profile).").arg(QFileInfo(reportPath).fileName());
	}
	return ok;
}

QStringList Coverage::findReports(const QString &root)
{
	if (root.isEmpty()) {
		return {};
	}
	static const QStringList names { QStringLiteral("lcov.info"), QStringLiteral("coverage.info"), QStringLiteral("coverage.lcov"),
		QStringLiteral("coverage.xml"), QStringLiteral("cobertura.xml"), QStringLiteral("coverage.cobertura.xml"), QStringLiteral("coverage.out") };
	QList<QFileInfo> found;
	// Reports sit near the top (coverage/, build/, TestResults/<guid>/); node_modules and .git are skipped.
	QDirIterator it(root, names, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		const QString rel = QDir(root).relativeFilePath(path);
		if (rel.count(QLatin1Char('/')) > 3 || rel.contains(QLatin1String("node_modules/")) || rel.startsWith(QLatin1String(".git/"))) {
			continue;
		}
		found.append(QFileInfo(path));
	}
	std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
	QStringList out;
	for (const QFileInfo &fi : found) {
		out << fi.absoluteFilePath();
	}
	return out;
}

const FileCoverage *Coverage::file(const QString &path) const
{
	auto it = m_index.constFind(QDir::cleanPath(path));
	if (it == m_index.constEnd()) {
		it = m_index.constFind(QFileInfo(path).canonicalFilePath()); // /tmp and /private/tmp, symlinked folders
	}
	return it == m_index.constEnd() ? nullptr : &files.at(it.value());
}

void Coverage::totals(int *covered, int *total) const
{
	*covered = 0;
	*total = 0;
	for (const FileCoverage &f : files) {
		*covered += f.covered();
		*total += f.total();
	}
}

// Traces the lines run in files under <root> (not in virtual environments or site-packages)
// and adds, for each file touched, every line that could run (from the compiled code), so the
// lines that never ran show up too.
QByteArray Coverage::pythonTracer()
{
	return QByteArrayLiteral(R"PY(
import os, runpy, sys, threading
out, root, mode, target = sys.argv[1], os.path.realpath(sys.argv[2]), sys.argv[3], sys.argv[4]
sys.argv = [target] + sys.argv[5:]
me = os.path.realpath(__file__)
skip_parts = (os.sep + 'site-packages' + os.sep, os.sep + '.venv' + os.sep, os.sep + 'venv' + os.sep, os.sep + 'node_modules' + os.sep)
hits = {}
known = {}

def wanted(filename):
    path = known.get(filename)
    if path is None:
        path = ''
        if filename and not filename.startswith('<'):
            real = os.path.realpath(filename)
            if real.startswith(root + os.sep) and real != me and not any(p in real for p in skip_parts):
                path = real
        known[filename] = path
    return path

def tracer(frame, event, arg):
    path = wanted(frame.f_code.co_filename)
    if not path:
        return None
    counts = hits.setdefault(path, {})
    def local(frame, event, arg):
        if event == 'line':
            counts[frame.f_lineno] = counts.get(frame.f_lineno, 0) + 1
        return local
    return local

def executable(path):
    try:
        with open(path, 'rb') as f:
            code = compile(f.read(), path, 'exec')
    except Exception:
        return set()
    lines, todo = set(), [code]
    while todo:
        c = todo.pop()
        for _, _, line in c.co_lines():
            if line:
                lines.add(line)
        todo.extend(k for k in c.co_consts if hasattr(k, 'co_lines'))
    return lines

def write():
    sys.settrace(None)
    threading.settrace(None)
    with open(out, 'w', encoding='utf-8') as f:
        for path in sorted(hits):
            counts = hits[path]
            lines = executable(path) | set(counts)
            f.write('TN:\nSF:%s\n' % path)
            for line in sorted(lines):
                f.write('DA:%d,%d\n' % (line, counts.get(line, 0)))
            f.write('LF:%d\nLH:%d\nend_of_record\n' % (len(lines), sum(1 for l in lines if counts.get(l))))

sys.path.insert(0, os.getcwd() if mode == 'module' else os.path.dirname(os.path.abspath(target)))
threading.settrace(tracer)
sys.settrace(tracer)
try:
    if mode == 'module':
        runpy.run_module(target, run_name='__main__', alter_sys=True)
    else:
        runpy.run_path(target, run_name='__main__')
finally:
    write()
)PY");
}
