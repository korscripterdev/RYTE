#include "notebook/NotebookKernel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>

#ifndef Q_OS_WIN
#include <csignal>
#endif

// The kernel. Protocol: one JSON object per line. RYTE sends {"id", "code"} and, after an
// "input" request, {"value"}. The kernel answers {"id", "output": <nbformat output>},
// {"id", "input": prompt} and {"id", "done": true, "count", "ok"}. The real stdout is kept for
// the protocol; file descriptors 1 and 2 are read by the kernel itself (see _pump).
QByteArray NotebookKernel::script()
{
	return QByteArrayLiteral(R"PY(
import ast, base64, builtins, codecs, io, json, linecache, os, signal, sys, threading, traceback
_proto = os.fdopen(os.dup(1), 'w', encoding='utf-8', buffering=1)
_cmds = sys.stdin
_lock = threading.Lock()
_cur = [0]
_count = [0]

def _send(obj):
    with _lock:
        _proto.write(json.dumps(obj) + '\n')
        _proto.flush()

# File descriptors 1 and 2 go to pipes this kernel reads itself, so text written below Python
# (C extensions, os.system) reaches the running cell. Before a cell ends, a marker is written
# to each pipe and the cell waits until both readers have passed it.
_MARK = b'\x00ryte-sync\x00'
_pumps = []

def _pump(fd, name, synced):
    decoder = codecs.getincrementaldecoder('utf-8')('replace')
    buf = b''
    def emit(data):
        text = decoder.decode(data)
        if text:
            _send({'id': _cur[0], 'output': {'output_type': 'stream', 'name': name, 'text': text}})
    while True:
        chunk = os.read(fd, 65536)
        if not chunk:
            break
        buf += chunk
        while True:
            i = buf.find(_MARK)
            if i < 0:
                break
            emit(buf[:i])
            buf = buf[i + len(_MARK):]
            synced.set()
        keep = next((k for k in range(len(_MARK) - 1, 0, -1) if buf.endswith(_MARK[:k])), 0)
        emit(buf[:len(buf) - keep])
        buf = buf[len(buf) - keep:]

for _fd, _name in ((1, 'stdout'), (2, 'stderr')):
    _r, _w = os.pipe()
    os.dup2(_w, _fd)
    os.close(_w)
    _ev = threading.Event()
    threading.Thread(target=_pump, args=(_r, _name, _ev), daemon=True).start()
    _pumps.append((_fd, _ev))

def _sync():
    for fd, ev in _pumps:
        ev.clear()
        os.write(fd, _MARK)
    for fd, ev in _pumps:
        ev.wait(2)

def _out(output):
    _send({'id': _cur[0], 'output': output})

class _Stream(io.TextIOBase):
    def __init__(self, name):
        self._name = name
    def writable(self):
        return True
    def write(self, text):
        if text:
            _out({'output_type': 'stream', 'name': self._name, 'text': str(text)})
        return len(text)
    def flush(self):
        pass

sys.stdout = _Stream('stdout')
sys.stderr = _Stream('stderr')

_MIMES = (('text/html', '_repr_html_'), ('text/markdown', '_repr_markdown_'), ('image/svg+xml', '_repr_svg_'),
          ('image/png', '_repr_png_'), ('image/jpeg', '_repr_jpeg_'), ('text/latex', '_repr_latex_'))

def _bundle(value):
    data = {'text/plain': repr(value)}
    for mime, name in _MIMES:
        method = getattr(value, name, None)
        if not callable(method):
            continue
        try:
            result = method()
        except Exception:
            continue
        if isinstance(result, tuple):
            result = result[0]
        if result is None:
            continue
        if isinstance(result, bytes):
            result = base64.b64encode(result).decode('ascii')
        data[mime] = result
    return data

def display(*objs, **kwargs):
    for obj in objs:
        _out({'output_type': 'display_data', 'data': _bundle(obj), 'metadata': {}})

builtins.display = display

def _input(prompt=''):
    _send({'id': _cur[0], 'input': str(prompt)})
    line = _cmds.readline()
    if not line:
        raise EOFError
    return json.loads(line).get('value', '')

builtins.input = _input

def _figures():
    plt = sys.modules.get('matplotlib.pyplot')
    if plt is None:
        return
    for num in plt.get_fignums():
        buf = io.BytesIO()
        plt.figure(num).savefig(buf, format='png', bbox_inches='tight')
        _out({'output_type': 'display_data', 'metadata': {},
              'data': {'image/png': base64.b64encode(buf.getvalue()).decode('ascii'), 'text/plain': '<Figure>'}})
    plt.close('all')

def _error(exc):
    te = traceback.TracebackException.from_exception(exc)
    te.stack = traceback.StackSummary.from_list([f for f in te.stack if f.filename != '<string>'])
    _out({'output_type': 'error', 'ename': type(exc).__name__, 'evalue': str(exc),
          'traceback': [line.rstrip('\n') for line in te.format()]})

_ns = {'__name__': '__main__', '__builtins__': builtins}

def _run(code):
    _count[0] += 1
    name = '<cell %d>' % _count[0]
    linecache.cache[name] = (len(code), None, code.splitlines(True), name)
    tree = ast.parse(code, name)
    last = None
    if tree.body and isinstance(tree.body[-1], ast.Expr):
        last = ast.Expression(tree.body.pop().value)
    exec(compile(tree, name, 'exec'), _ns)
    if last is not None:
        value = eval(compile(last, name, 'eval'), _ns)
        if value is not None:
            _ns['_'] = value
            _out({'output_type': 'execute_result', 'data': _bundle(value), 'metadata': {}, 'execution_count': _count[0]})

while True:
    try:
        line = _cmds.readline()
    except KeyboardInterrupt:
        continue
    if not line:
        break
    msg = json.loads(line)
    if 'code' not in msg:
        continue
    _cur[0] = msg['id']
    ok = True
    try:
        _run(msg['code'])
    except BaseException as exc:
        ok = False
        _error(exc)
    try:
        _figures()
    except BaseException as exc:
        _error(exc)
    try:
        _sync()
    except KeyboardInterrupt:
        pass  # an interrupt that came just as the cell ended
    _send({'id': _cur[0], 'done': True, 'count': _count[0], 'ok': ok})
)PY");
}

NotebookKernel::NotebookKernel(QObject *parent)
	: QObject(parent)
{
}

NotebookKernel::~NotebookKernel()
{
	shutdown();
}

void NotebookKernel::setInterpreter(const QString &python, const QString &workingDir, const QProcessEnvironment &env)
{
	m_env = env;
	const bool changed = python != m_python;
	m_python = python;
	m_workingDir = workingDir;
	if (changed && isRunning()) {
		restart();
	}
}

void NotebookKernel::start()
{
	if (isRunning()) {
		return;
	}
	if (m_python.isEmpty()) {
		emit failed(tr("No Python interpreter was found. Choose one with Python: Select Interpreter."));
		dropQueue();
		return;
	}
	if (m_process) {
		m_process->disconnect(this);
		m_process->deleteLater(); // may be inside its own finished signal
	}
	m_process = new QProcess(this);
	m_buffer.clear();
	QProcessEnvironment env = m_env;
	env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
	env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
	env.insert(QStringLiteral("MPLBACKEND"), QStringLiteral("Agg")); // figures come back as pictures, no windows
	m_process->setProcessEnvironment(env);
	m_process->setWorkingDirectory(m_workingDir);
	connect(m_process, &QProcess::readyReadStandardOutput, this, &NotebookKernel::readStdout);
	connect(m_process, &QProcess::readyReadStandardError, this, &NotebookKernel::readStderr);
	connect(m_process, &QProcess::finished, this, &NotebookKernel::onExit);
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			emit failed(tr("Python could not be started: %1").arg(m_process->errorString()));
			m_current = -1;
			dropQueue();
			emit busyChanged(false);
		}
	});
	m_stopping = false;
	m_process->start(m_python, { QStringLiteral("-u"), QStringLiteral("-c"), QString::fromUtf8(script()) });
}

int NotebookKernel::execute(const QString &code)
{
	const int id = m_nextId++;
	m_queue.append({ id, code });
	start();
	sendNext();
	return id;
}

void NotebookKernel::sendNext()
{
	if (m_current >= 0 || m_queue.isEmpty() || !isRunning()) {
		return;
	}
	const auto [id, code] = m_queue.takeFirst();
	m_current = id;
	const QJsonObject msg { { QStringLiteral("id"), id }, { QStringLiteral("code"), code } };
	m_process->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
	emit busyChanged(true);
}

void NotebookKernel::sendInput(const QString &text)
{
	if (isRunning()) {
		const QJsonObject msg { { QStringLiteral("value"), text } };
		m_process->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
	}
}

void NotebookKernel::readStdout()
{
	m_buffer += m_process->readAllStandardOutput();
	qsizetype nl;
	while ((nl = m_buffer.indexOf('\n')) >= 0) {
		const QByteArray line = m_buffer.left(nl);
		m_buffer.remove(0, nl + 1);
		const QJsonObject msg = QJsonDocument::fromJson(line).object();
		const int id = msg.value(QStringLiteral("id")).toInt();
		if (msg.contains(QStringLiteral("output"))) {
			emit output(id, msg.value(QStringLiteral("output")).toObject());
		} else if (msg.contains(QStringLiteral("input"))) {
			emit inputRequested(id, msg.value(QStringLiteral("input")).toString());
		} else if (msg.value(QStringLiteral("done")).toBool()) {
			m_current = -1;
			emit finished(id, msg.value(QStringLiteral("count")).toInt(), msg.value(QStringLiteral("ok")).toBool());
			sendNext();
			if (m_current < 0) {
				emit busyChanged(false);
			}
		}
	}
}

void NotebookKernel::readStderr()
{
	const QString text = QString::fromUtf8(m_process->readAllStandardError());
	if (m_current >= 0 && !text.isEmpty()) {
		emit output(m_current, QJsonObject { { QStringLiteral("output_type"), QStringLiteral("stream") },
											 { QStringLiteral("name"), QStringLiteral("stderr") },
											 { QStringLiteral("text"), text } });
	}
}

void NotebookKernel::dropQueue()
{
	const auto queued = m_queue;
	m_queue.clear();
	for (const auto &[id, code] : queued) {
		emit finished(id, -1, false);
	}
}

void NotebookKernel::onExit()
{
	readStdout();
	readStderr();
	const int id = m_current;
	m_current = -1;
	if (id >= 0) {
		if (!m_stopping) {
			emit output(id, QJsonObject { { QStringLiteral("output_type"), QStringLiteral("error") },
										  { QStringLiteral("ename"), QStringLiteral("KernelDied") },
										  { QStringLiteral("evalue"), tr("The Python process ended (exit code %1). Every variable is gone; run the cells again.").arg(m_process->exitCode()) },
										  { QStringLiteral("traceback"), QJsonArray() } });
		}
		emit finished(id, -1, false);
	}
	dropQueue();
	emit busyChanged(false);
}

void NotebookKernel::interrupt()
{
	if (!isBusy()) {
		return;
	}
	dropQueue();
#ifdef Q_OS_WIN
	restart(); // shortcut: Windows gets no KeyboardInterrupt, the kernel restarts; a console control event would keep the variables
#else
	::kill(static_cast<pid_t>(m_process->processId()), SIGINT);
#endif
}

void NotebookKernel::restart()
{
	shutdown();
	start();
}

void NotebookKernel::shutdown()
{
	if (!m_process) {
		return;
	}
	m_stopping = true;
	dropQueue();
	if (isRunning()) {
		m_process->closeWriteChannel(); // the kernel's loop ends on end of input
		if (!m_process->waitForFinished(1500)) {
			m_process->kill();
			m_process->waitForFinished(1000);
		}
	}
	m_process->disconnect(this);
	if (m_current >= 0) {
		const int id = m_current;
		m_current = -1;
		emit finished(id, -1, false);
		emit busyChanged(false);
	}
	m_process->deleteLater();
	m_process = nullptr;
}
