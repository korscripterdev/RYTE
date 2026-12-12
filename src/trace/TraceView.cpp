#include "trace/TraceView.h"

#include "theme/ThemeManager.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

TraceView::TraceView(QWidget *parent) : EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	auto *bar = new QHBoxLayout;
	auto button = [this, bar](const QString &icon, const QString &tip, auto fn) {
		auto *b = new QToolButton(this);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tip);
		connect(b, &QToolButton::clicked, this, fn);
		bar->addWidget(b);
		return b;
	};
	button(QStringLiteral("skip-back"), tr("First step"), [this] { goTo(0); });
	button(QStringLiteral("arrow-left"), tr("Step back"), [this] { goTo(m_step - 1); });
	button(QStringLiteral("arrow-right"), tr("Step forward"), [this] { goTo(m_step + 1); });
	button(QStringLiteral("skip-forward"), tr("Last step"), [this] { goTo(int(m_trace.steps.size()) - 1); });
	button(QStringLiteral("step-out"), tr("Back to where this function was called"), [this] {
		if (m_step <= 0) return;
		const int depth = m_trace.steps.at(m_step).depth;
		for (int i = m_step - 1; i >= 0; --i) {
			if (m_trace.steps.at(i).depth < depth) return goTo(i);
		}
	});
	m_slider = new QSlider(Qt::Horizontal, this);
	m_slider->setEnabled(false);
	bar->addWidget(m_slider, 1);
	m_save = new QPushButton(tr("Save Trace…"), this);
	m_save->setEnabled(false);
	bar->addWidget(m_save);
	layout->addLayout(bar);
	m_status = new QLabel(tr("Record a Python run or open a .trace file."), this);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);

	auto *split = new QSplitter(this);
	m_steps = new QListWidget(split);
	m_steps->setUniformItemSizes(true);
	auto *right = new QSplitter(Qt::Vertical, split);
	m_locals = new QTreeWidget(right);
	m_locals->setHeaderLabels({ tr("Variable"), tr("Value") });
	m_locals->setRootIsDecorated(false);
	m_locals->header()->setStretchLastSection(true);
	m_locals->setToolTip(tr("Double-click a variable to jump to the line that last changed it"));
	m_output = new QPlainTextEdit(right);
	m_output->setReadOnly(true);
	m_output->setPlaceholderText(tr("Program output"));
	split->setSizes({ 350, 550 });
	layout->addWidget(split, 1);

	connect(m_slider, &QSlider::valueChanged, this, [this](int v) { goTo(v); });
	connect(m_steps, &QListWidget::currentRowChanged, this, [this](int row) { goTo(row); });
	connect(m_save, &QPushButton::clicked, this, &TraceView::saveAs);
	connect(m_locals, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const int at = m_trace.lastChange(m_step, item->text(0));
		if (at >= 0) {
			goTo(at);
		} else {
			m_status->setText(tr("%1 has had this value since it first appeared here.").arg(item->text(0)));
		}
	});
}

TraceView::~TraceView()
{
	if (m_process) {
		m_process->kill();
		m_process->waitForFinished(2000);
	}
}

QString TraceView::title() const
{
	return m_trace.script.isEmpty() ? tr("Time Travel") : tr("Time Travel: %1").arg(QFileInfo(m_trace.script).fileName());
}

void TraceView::record(const QString &python, const QProcessEnvironment &env, const QString &script)
{
	if (m_process) return;
	m_dir = std::make_unique<QTemporaryDir>();
	QFile rec(m_dir->filePath(QStringLiteral("ryte_trace.py")));
	if (!m_dir->isValid() || !rec.open(QIODevice::WriteOnly) || rec.write(Trace::pythonRecorder()) < 0) {
		m_status->setText(tr("Could not write the recorder to a temporary folder."));
		return;
	}
	rec.close();
	const QString out = m_dir->filePath(QFileInfo(script).completeBaseName() + QStringLiteral(".trace"));
	m_output->clear();
	m_status->setText(tr("Recording %1…").arg(QFileInfo(script).fileName()));
	m_process = new QProcess(this);
	m_process->setProcessEnvironment(env);
	m_process->setWorkingDirectory(QFileInfo(script).absolutePath());
	m_process->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
		m_output->moveCursor(QTextCursor::End);
		m_output->insertPlainText(QString::fromUtf8(m_process->readAllStandardOutput()));
	});
	const auto done = [this, out] {
		QProcess *p = m_process;
		if (!p) return;
		m_process = nullptr;
		p->deleteLater();
		if (p->error() == QProcess::FailedToStart) {
			m_status->setText(tr("Python could not be started: %1").arg(p->errorString()));
		} else if (openTrace(out)) {
			m_path.clear(); // still only in the temporary folder until saved
		}
	};
	connect(m_process, &QProcess::finished, this, done);
	connect(m_process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) done();
	});
	m_process->start(python, { QStringLiteral("-u"), rec.fileName(), out, script });
}

bool TraceView::openTrace(const QString &path)
{
	QString problem;
	if (!m_trace.load(path, &problem)) {
		m_status->setText(tr("Could not read the trace: %1").arg(problem));
		return false;
	}
	m_path = m_source = path;
	loaded();
	return true;
}

void TraceView::loaded()
{
	m_steps->clear();
	QStringList rows;
	rows.reserve(m_trace.steps.size());
	for (const TraceStep &s : m_trace.steps) {
		const QString indent(qMin(s.depth - 1, 20) * 2, QLatin1Char(' '));
		QString text = QStringLiteral("%1%2:%3  %4").arg(indent, QFileInfo(s.file).fileName()).arg(s.line).arg(s.function);
		if (s.event == QLatin1String("return")) text += QStringLiteral("  → ") + s.returnValue;
		else if (s.event == QLatin1String("exception")) text += QStringLiteral("  ⚠ ") + s.returnValue;
		rows << text;
	}
	m_steps->addItems(rows);
	m_slider->setRange(0, qMax(0, int(m_trace.steps.size()) - 1));
	m_slider->setEnabled(!m_trace.steps.isEmpty());
	m_save->setEnabled(!m_trace.steps.isEmpty());
	QString status = tr("%n step(s) recorded", nullptr, int(m_trace.steps.size()));
	if (m_trace.truncated) status += QStringLiteral(" · ") + tr("stopped at %1 steps").arg(Trace::kMaxSteps);
	if (!m_trace.error.isEmpty()) status += QStringLiteral(" · ") + tr("ended with an error: %1").arg(m_trace.error.trimmed().section(QLatin1Char('\n'), -1));
	m_status->setText(status);
	emit titleChanged();
	m_step = -1;
	goTo(m_trace.error.isEmpty() ? 0 : qMax(0, m_trace.lastException())); // a crash: start where it was raised
}

void TraceView::goTo(int step)
{
	if (m_trace.steps.isEmpty()) return;
	step = qBound(0, step, int(m_trace.steps.size()) - 1);
	if (step == m_step) return;
	m_step = step;
	const QSignalBlocker b1(m_slider), b2(m_steps);
	m_slider->setValue(step);
	m_steps->setCurrentRow(step);
	const TraceStep &s = m_trace.steps.at(step);
	// the previous step in the same frame, to mark what changed
	const TraceStep *prev = nullptr;
	for (int i = step - 1; i >= 0; --i) {
		if (m_trace.steps.at(i).depth == s.depth && m_trace.steps.at(i).function == s.function) {
			prev = &m_trace.steps.at(i);
			break;
		}
		if (m_trace.steps.at(i).depth < s.depth) break;
	}
	m_locals->clear();
	const QColor changed = RYTE_THEME.theme().color("accent");
	for (const auto &v : s.locals) {
		auto *item = new QTreeWidgetItem(m_locals, { v.first, v.second });
		item->setToolTip(1, v.second);
		bool same = false;
		if (prev) {
			for (const auto &p : prev->locals) {
				if (p.first == v.first) {
					same = p.second == v.second;
					break;
				}
			}
		}
		if (prev && !same) {
			item->setForeground(0, changed);
			item->setForeground(1, changed);
		}
	}
	if (!s.file.isEmpty()) emit showLine(s.file, s.line - 1);
}

void TraceView::saveAs()
{
	const QString start = m_trace.script.isEmpty() ? QString() : QFileInfo(m_trace.script).absolutePath() + QLatin1Char('/') + QFileInfo(m_trace.script).completeBaseName() + QStringLiteral(".trace");
	QString target = QFileDialog::getSaveFileName(this, tr("Save Trace"), start, tr("Trace files (*.trace)"));
	if (target.isEmpty()) return;
	if (!target.endsWith(QLatin1String(".trace"))) target += QStringLiteral(".trace");
	if (target != m_source) QFile::remove(target);
	if (target == m_source || QFile::copy(m_source, target)) {
		m_path = m_source = target;
		emit titleChanged();
		m_status->setText(tr("Saved to %1").arg(target));
	} else {
		m_status->setText(tr("Could not save to %1").arg(target));
	}
}
