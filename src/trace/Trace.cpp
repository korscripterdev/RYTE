#include "trace/Trace.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

bool Trace::load(const QString &path, QString *problem)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*problem = f.errorString();
		return false;
	}
	steps.clear();
	truncated = false;
	error.clear();
	bool header = false;
	while (!f.atEnd()) {
		const QByteArray line = f.readLine().trimmed();
		if (line.isEmpty()) continue;
		const QJsonObject o = QJsonDocument::fromJson(line).object();
		if (!header) {
			if (o.value(QStringLiteral("format")).toString() != QLatin1String("ryte-trace")) {
				*problem = QCoreApplication::translate("Trace", "Not a RYTE trace file");
				return false;
			}
			script = o.value(QStringLiteral("script")).toString();
			header = true;
			continue;
		}
		if (o.contains(QStringLiteral("end"))) {
			truncated = o.value(QStringLiteral("truncated")).toBool();
			error = o.value(QStringLiteral("error")).toString();
			continue;
		}
		TraceStep s;
		s.file = o.value(QStringLiteral("file")).toString();
		s.line = o.value(QStringLiteral("line")).toInt();
		s.function = o.value(QStringLiteral("fn")).toString();
		s.depth = o.value(QStringLiteral("depth")).toInt();
		s.event = o.value(QStringLiteral("ev")).toString(QStringLiteral("line"));
		s.returnValue = o.value(QStringLiteral("value")).toString();
		const QJsonArray vars = o.value(QStringLiteral("locals")).toArray();
		for (const QJsonValue &v : vars) {
			const QJsonArray pair = v.toArray();
			s.locals.append({ pair.at(0).toString(), pair.at(1).toString() });
		}
		steps.append(s);
	}
	if (!header) {
		*problem = QCoreApplication::translate("Trace", "The trace file is empty");
		return false;
	}
	return true;
}

int Trace::lastChange(int step, const QString &name) const
{
	auto valueAt = [this, &name](int i, bool *found) {
		for (const auto &p : steps.at(i).locals) {
			if (p.first == name) {
				*found = true;
				return p.second;
			}
		}
		*found = false;
		return QString();
	};
	bool found = false;
	const QString now = valueAt(step, &found);
	if (!found) return -1;
	for (int i = step - 1; i >= 0; --i) {
		bool had = false;
		const QString before = valueAt(i, &had);
		// a different function's frame has other locals; only compare within the same frame
		if (steps.at(i).function != steps.at(step).function || steps.at(i).depth != steps.at(step).depth) continue;
		if (!had || before != now) return i; // locals are taken before a line runs, so the line at i made the change
	}
	return -1;
}

int Trace::lastException() const
{
	for (int i = int(steps.size()) - 1; i >= 0; --i) {
		if (steps.at(i).event == QLatin1String("exception")) return i;
	}
	return -1;
}

QByteArray Trace::pythonRecorder()
{
	return QByteArrayLiteral(R"PY(
import json, os, runpy, sys, traceback
out_path, target = sys.argv[1], sys.argv[2]
sys.argv = [target] + sys.argv[3:]
root = os.path.dirname(os.path.realpath(target))
me = os.path.realpath(__file__)
MAX = 100000
out = open(out_path, 'w', encoding='utf-8')
out.write(json.dumps({'format': 'ryte-trace', 'version': 1, 'script': os.path.realpath(target)}) + '\n')
count = [0]
known = {}

def mine(filename):
    r = known.get(filename)
    if r is None:
        real = os.path.realpath(filename) if filename and not filename.startswith('<') else ''
        r = real if real and real.startswith(root + os.sep) and real != me and os.sep + 'site-packages' + os.sep not in real else ''
        known[filename] = r
    return r

def short(v):
    try:
        s = repr(v)
    except Exception as e:
        s = '<repr failed: %s>' % type(e).__name__
    return s if len(s) <= 120 else s[:117] + '...'

def depth(frame):
    d = 0
    while frame is not None:
        if mine(frame.f_code.co_filename):
            d += 1
        frame = frame.f_back
    return d

def write(frame, ev, extra=None):
    if count[0] >= MAX:
        sys.settrace(None)
        return False
    count[0] += 1
    names = [k for k in frame.f_locals if not (k.startswith('__') and k.endswith('__'))][:40]
    rec = {'file': mine(frame.f_code.co_filename), 'line': frame.f_lineno, 'fn': frame.f_code.co_name,
           'depth': depth(frame), 'ev': ev, 'locals': [[k, short(frame.f_locals[k])] for k in names]}
    if extra is not None:
        rec['value'] = extra
    out.write(json.dumps(rec) + '\n')
    return True

def tracer(frame, event, arg):
    if not mine(frame.f_code.co_filename):
        return None
    def local(frame, event, arg):
        if event == 'line':
            if not write(frame, 'line'):
                return None
        elif event == 'return':
            write(frame, 'return', short(arg))
        elif event == 'exception':
            write(frame, 'exception', short(arg[1]))
        return local
    return local

error = ''
sys.path.insert(0, root)
sys.settrace(tracer)
try:
    runpy.run_path(target, run_name='__main__')
except SystemExit:
    pass
except BaseException:
    error = traceback.format_exc()
finally:
    sys.settrace(None)
    out.write(json.dumps({'end': True, 'truncated': count[0] >= MAX, 'error': error}) + '\n')
    out.close()
    if error:
        sys.stderr.write(error)
)PY");
}
