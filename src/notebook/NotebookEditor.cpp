#include "notebook/NotebookEditor.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/Languages.h"
#include "notebook/NotebookKernel.h"
#include "python/PythonEnv.h"
#include "theme/ThemeManager.h"

#include <QAbstractTextDocumentLayout>
#include <QComboBox>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int kMaxOutputLines = 2000;

QToolButton *toolButton(const QString &icon, const QString &text, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setText(text);
	b->setToolTip(tip);
	b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
	b->setAutoRaise(true);
	return b;
}

QLabel *textLabel(const QString &text, QWidget *parent)
{
	auto *label = new QLabel(parent);
	label->setTextFormat(Qt::PlainText);
	label->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	label->setWordWrap(true);
	label->setContentsMargins(6, 2, 6, 2);
	label->setText(text);
	return label;
}

// Long outputs are cut so a loop that prints a million lines cannot freeze the tab.
QString capLines(const QString &text)
{
	qsizetype pos = 0;
	for (int n = 0; n < kMaxOutputLines; ++n) {
		pos = text.indexOf(QLatin1Char('\n'), pos);
		if (pos < 0) {
			return text;
		}
		++pos;
	}
	const qsizetype more = text.mid(pos).count(QLatin1Char('\n'));
	return text.left(pos) + QCoreApplication::translate("NotebookEditor", "… %n more lines (all of them are kept in the file)", nullptr, int(more) + 1);
}

QString cleanHtml(QString html)
{
	static const QRegularExpression blocks(QStringLiteral("<(style|script)[^>]*>.*?</\\1>"),
		QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
	return html.remove(blocks);
}

QString language(const QString &type)
{
	return type == QLatin1String("code") ? QStringLiteral("python") : type == QLatin1String("markdown") ? QStringLiteral("markdown") : QString();
}

} // namespace

NotebookEditor::NotebookEditor(const QString &path, const QString &workspace, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_workspace(workspace)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *bar = new QHBoxLayout;
	bar->setContentsMargins(8, 4, 8, 4);
	auto *runAllButton = toolButton(QStringLiteral("play"), tr("Run All"), tr("Run every code cell from the top"), this);
	m_interrupt = toolButton(QStringLiteral("stop"), tr("Interrupt"), tr("Stop the running cell (KeyboardInterrupt) and the queued ones"), this);
	auto *restartButton = toolButton(QStringLiteral("restart"), tr("Restart"), tr("Start a new Python process; every variable is gone"), this);
	auto *clearButton = toolButton(QStringLiteral("trash"), tr("Clear Outputs"), tr("Remove the outputs of every cell"), this);
	auto *addCode = toolButton(QStringLiteral("plus"), tr("Code"), tr("Add a code cell below the current one"), this);
	auto *addMarkdown = toolButton(QStringLiteral("plus"), tr("Markdown"), tr("Add a Markdown cell below the current one"), this);
	for (QToolButton *b : { runAllButton, m_interrupt, restartButton, clearButton, addCode, addMarkdown }) {
		bar->addWidget(b);
	}
	bar->addStretch();
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	layout->addLayout(bar);

	m_error = new QLabel(this);
	m_error->setWordWrap(true);
	m_error->setContentsMargins(10, 6, 10, 6);
	m_error->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_error->hide();
	layout->addWidget(m_error);

	m_scroll = new QScrollArea(this);
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_list = new QWidget(m_scroll);
	m_listLayout = new QVBoxLayout(m_list);
	m_listLayout->setContentsMargins(12, 8, 12, 24);
	m_listLayout->setSpacing(8);
	m_listLayout->addStretch();
	m_scroll->setWidget(m_list);
	layout->addWidget(m_scroll, 1);

	connect(runAllButton, &QToolButton::clicked, this, &NotebookEditor::runAll);
	connect(m_interrupt, &QToolButton::clicked, this, &NotebookEditor::interrupt);
	connect(restartButton, &QToolButton::clicked, this, &NotebookEditor::restartKernel);
	connect(clearButton, &QToolButton::clicked, this, &NotebookEditor::clearOutputs);
	connect(addCode, &QToolButton::clicked, this, [this] { insertCell(m_current + 1, QStringLiteral("code")); });
	connect(addMarkdown, &QToolButton::clicked, this, [this] { insertCell(m_current + 1, QStringLiteral("markdown")); });
	// Each editor applies changed settings a moment later (minimap included), so the cells follow after it.
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("editor."))) {
			QTimer::singleShot(50, this, [this] {
				for (const Cell &cell : std::as_const(m_cells)) {
					fitEditor(cell.editor);
				}
			});
		}
	});

	load();
}

NotebookEditor::~NotebookEditor()
{
	if (m_kernel) {
		m_kernel->disconnect(this);
		m_kernel->shutdown();
	}
}

QString NotebookEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

void NotebookEditor::load()
{
	QFile file(m_path);
	QByteArray data;
	if (file.exists() && !file.open(QIODevice::ReadOnly)) {
		m_error->setText(tr("Could not read %1: %2").arg(m_path, file.errorString()));
		m_error->show();
		m_broken = true;
		return;
	}
	data = file.readAll();
	QString error;
	Notebook nb;
	m_broken = !Notebook::parse(data, &nb, &error);
	if (m_broken) {
		// Nothing is shown and saving is refused, so the file is never overwritten with less.
		m_error->setText(error);
		m_error->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
		m_error->show();
		m_notebook = Notebook();
		m_cells.clear();
		rebuild();
		updateStatus();
		return;
	}
	m_notebook = nb;
	m_canRun = nb.language() == QLatin1String("python");
	m_error->setVisible(!m_canRun);
	if (!m_canRun) {
		m_error->setStyleSheet(QString());
		m_error->setText(tr("This notebook is for %1. RYTE runs Python notebooks only; the cells can still be edited and saved.").arg(nb.language()));
	}
	m_cells.clear();
	for (const NotebookCell &c : nb.cells) {
		Cell cell;
		cell.data = c;
		m_cells.append(cell);
	}
	m_current = 0;
	rebuild();
	setModified(false);
	updateStatus();
}

void NotebookEditor::reload()
{
	load();
}

void NotebookEditor::rebuild()
{
	while (m_listLayout->count() > 1) {
		QLayoutItem *item = m_listLayout->takeAt(0);
		delete item->widget();
		delete item;
	}
	for (int i = 0; i < m_cells.size(); ++i) {
		m_listLayout->insertWidget(i, buildCell(m_cells[i]));
	}
	if (!m_cells.isEmpty()) {
		focusCell(qBound(0, m_current, int(m_cells.size()) - 1), false);
	}
}

QFrame *NotebookEditor::buildCell(Cell &cell)
{
	auto *frame = new QFrame(m_list);
	frame->setObjectName(QStringLiteral("NotebookCell"));
	auto *v = new QVBoxLayout(frame);
	v->setContentsMargins(6, 4, 6, 6);
	v->setSpacing(4);

	auto *header = new QHBoxLayout;
	cell.prompt = new QLabel(frame);
	cell.prompt->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	cell.prompt->setObjectName(QStringLiteral("Muted"));
	cell.prompt->setMinimumWidth(cell.prompt->fontMetrics().horizontalAdvance(QStringLiteral("[999]:")));
	header->addWidget(cell.prompt);
	cell.type = new QComboBox(frame);
	cell.type->addItem(tr("Code"), QStringLiteral("code"));
	cell.type->addItem(tr("Markdown"), QStringLiteral("markdown"));
	cell.type->addItem(tr("Raw"), QStringLiteral("raw"));
	cell.type->setCurrentIndex(qMax(0, cell.type->findData(cell.data.type)));
	header->addWidget(cell.type);
	header->addStretch();
	auto *run = toolButton(QStringLiteral("play"), QString(), tr("Run cell (Shift+Enter)"), frame);
	auto *up = toolButton(QStringLiteral("chevron-up"), QString(), tr("Move cell up"), frame);
	auto *down = toolButton(QStringLiteral("chevron-down"), QString(), tr("Move cell down"), frame);
	auto *remove = toolButton(QStringLiteral("trash"), QString(), tr("Delete cell"), frame);
	for (QToolButton *b : { run, up, down, remove }) {
		header->addWidget(b);
	}
	v->addLayout(header);

	cell.editor = new CodeEditor(frame);
	const QString lang = language(cell.data.type);
	cell.editor->setLanguage(lang.isEmpty() ? Languages::plainText() : Languages::byId(lang));
	cell.editor->setPlainText(cell.data.source);
	cell.editor->document()->setModified(false);
	cell.editor->installEventFilter(this);
	cell.editor->viewport()->installEventFilter(this);
	v->addWidget(cell.editor);
	fitEditor(cell.editor);

	cell.rendered = new QLabel(frame);
	cell.rendered->setTextFormat(Qt::MarkdownText);
	cell.rendered->setWordWrap(true);
	cell.rendered->setTextInteractionFlags(Qt::TextBrowserInteraction);
	cell.rendered->setOpenExternalLinks(true);
	cell.rendered->setContentsMargins(6, 4, 6, 4);
	cell.rendered->installEventFilter(this);
	cell.rendered->hide();
	v->addWidget(cell.rendered);

	auto *outputs = new QWidget(frame);
	cell.outputs = new QVBoxLayout(outputs);
	cell.outputs->setContentsMargins(0, 0, 0, 0);
	cell.outputs->setSpacing(2);
	v->addWidget(outputs);

	cell.frame = frame;
	showCellOutputs(cell);
	updatePrompt(cell);
	if (cell.data.type == QLatin1String("markdown") && !cell.data.source.trimmed().isEmpty()) {
		renderMarkdown(cell, true);
	}

	CodeEditor *editor = cell.editor;
	connect(editor->document(), &QTextDocument::contentsChanged, this, [this, editor] {
		fitEditor(editor);
		setModified(true);
	});
	connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [this, editor] {
		const QPoint p = editor->viewport()->mapTo(m_list, editor->cursorRect().center());
		m_scroll->ensureVisible(p.x(), p.y(), 20, 40);
	});
	connect(cell.type, &QComboBox::activated, this, [this, frame](int) {
		const int i = indexOfWidget(frame);
		setCellType(i, m_cells[i].type->currentData().toString());
	});
	connect(run, &QToolButton::clicked, this, [this, frame] { runCell(indexOfWidget(frame)); });
	connect(up, &QToolButton::clicked, this, [this, frame] { moveCell(indexOfWidget(frame), -1); });
	connect(down, &QToolButton::clicked, this, [this, frame] { moveCell(indexOfWidget(frame), 1); });
	connect(remove, &QToolButton::clicked, this, [this, frame] { deleteCell(indexOfWidget(frame)); });
	return frame;
}

void NotebookEditor::fitEditor(CodeEditor *editor)
{
	// The cell grows with its text; the notebook scrolls, never the cell. Settings (applied again
	// by setLanguage and on every change) turn the minimap and scroll bar back on, so this follows them.
	editor->setMinimapVisible(false);
	editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	editor->setCenterOnScroll(false); // no room past the last line
	const qreal lines = qMax<qreal>(1, editor->document()->documentLayout()->documentSize().height());
	const int scrollBar = editor->horizontalScrollBar()->isVisible() ? editor->horizontalScrollBar()->height() : 0;
	editor->setFixedHeight(int(lines * editor->fontMetrics().lineSpacing()) + editor->viewport()->y() + editor->frameWidth()
		+ int(2 * editor->document()->documentMargin()) + scrollBar + 4); // viewport y: frame and top padding
}

void NotebookEditor::updatePrompt(Cell &cell)
{
	if (cell.data.type != QLatin1String("code")) {
		cell.prompt->clear();
	} else if (cell.runId >= 0) {
		cell.prompt->setText(QStringLiteral("[*]:"));
	} else {
		const QJsonValue n = cell.data.executionCount;
		cell.prompt->setText(n.isDouble() ? QStringLiteral("[%1]:").arg(n.toInt()) : QStringLiteral("[ ]:"));
	}
}

void NotebookEditor::renderMarkdown(Cell &cell, bool rendered)
{
	if (rendered) {
		const QString text = cell.editor->toPlainText();
		cell.data.source = text;
		cell.rendered->setText(text.trimmed().isEmpty() ? tr("*Empty Markdown cell. Double-click to edit.*") : text);
	}
	cell.rendered->setVisible(rendered);
	cell.editor->setVisible(!rendered);
	if (!rendered) {
		cell.editor->setFocus();
	}
}

void NotebookEditor::showCellOutputs(Cell &cell)
{
	while (QLayoutItem *item = cell.outputs->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	for (const QJsonValue &v : std::as_const(cell.data.outputs)) {
		if (QWidget *w = outputWidget(v.toObject())) {
			w->setParent(cell.outputs->parentWidget());
			cell.outputs->addWidget(w);
		}
	}
	cell.outputs->parentWidget()->setVisible(!cell.data.outputs.isEmpty());
}

QWidget *NotebookEditor::outputWidget(const QJsonObject &output)
{
	const Theme &theme = RYTE_THEME.theme();
	const QString kind = output.value(QStringLiteral("output_type")).toString();
	if (kind == QLatin1String("stream")) {
		QString streamText = Notebook::stripAnsi(Notebook::joinText(output.value(QStringLiteral("text"))));
		if (streamText.endsWith(QLatin1Char('\n'))) {
			streamText.chop(1); // the label would show the last newline as an empty line
		}
		QLabel *label = textLabel(capLines(streamText), nullptr);
		if (output.value(QStringLiteral("name")).toString() == QLatin1String("stderr")) {
			QColor bg = theme.color("error");
			bg.setAlpha(28);
			label->setStyleSheet(QStringLiteral("background: %1;").arg(bg.name(QColor::HexArgb)));
		}
		return label;
	}
	if (kind == QLatin1String("error")) {
		QStringList lines { output.value(QStringLiteral("ename")).toString() + QStringLiteral(": ") + output.value(QStringLiteral("evalue")).toString() };
		for (const QJsonValue &line : output.value(QStringLiteral("traceback")).toArray()) {
			lines << line.toString();
		}
		// Jupyter's own tracebacks already end with the "name: value" line.
		if (lines.size() > 1) {
			lines.removeFirst();
		}
		QLabel *label = textLabel(capLines(Notebook::stripAnsi(lines.join(QLatin1Char('\n')))), nullptr);
		label->setStyleSheet(QStringLiteral("color: %1;").arg(theme.color("error").name()));
		return label;
	}
	const QJsonObject data = output.value(QStringLiteral("data")).toObject();
	const auto text = [&data](const char *mime) { return Notebook::joinText(data.value(QLatin1String(mime))); };
	for (const char *mime : { "image/png", "image/jpeg" }) {
		if (data.contains(QLatin1String(mime))) {
			QPixmap pixmap;
			if (pixmap.loadFromData(QByteArray::fromBase64(text(mime).toLatin1()))) {
				auto *label = new QLabel;
				label->setPixmap(pixmap.width() > 1200 ? pixmap.scaledToWidth(1200, Qt::SmoothTransformation) : pixmap);
				return label;
			}
		}
	}
	if (data.contains(QStringLiteral("image/svg+xml"))) {
		QSvgRenderer svg(text("image/svg+xml").toUtf8());
		if (svg.isValid()) {
			const qreal dpr = devicePixelRatioF();
			QPixmap pixmap(svg.defaultSize() * dpr);
			pixmap.fill(Qt::transparent);
			QPainter painter(&pixmap);
			svg.render(&painter);
			painter.end();
			pixmap.setDevicePixelRatio(dpr);
			auto *label = new QLabel;
			label->setPixmap(pixmap);
			return label;
		}
	}
	if (data.contains(QStringLiteral("text/html"))) {
		auto *label = new QLabel;
		label->setTextFormat(Qt::RichText); // tables (pandas) and simple formatting; no scripts run
		label->setTextInteractionFlags(Qt::TextBrowserInteraction);
		label->setOpenExternalLinks(true);
		label->setWordWrap(true);
		label->setContentsMargins(6, 2, 6, 2);
		label->setText(cleanHtml(text("text/html")));
		return label;
	}
	if (data.contains(QStringLiteral("text/markdown"))) {
		auto *label = new QLabel;
		label->setTextFormat(Qt::MarkdownText);
		label->setWordWrap(true);
		label->setContentsMargins(6, 2, 6, 2);
		label->setText(text("text/markdown"));
		return label;
	}
	for (const char *mime : { "text/plain", "text/latex" }) {
		if (data.contains(QLatin1String(mime))) {
			return textLabel(capLines(Notebook::stripAnsi(text(mime))), nullptr);
		}
	}
	return data.isEmpty() ? nullptr : textLabel(tr("(%1: not shown here)").arg(data.keys().join(QStringLiteral(", "))), nullptr);
}

void NotebookEditor::focusCell(int index, bool editor)
{
	if (index < 0 || index >= m_cells.size()) {
		return;
	}
	m_current = index;
	const Theme &theme = RYTE_THEME.theme();
	for (int i = 0; i < m_cells.size(); ++i) {
		const QColor border = i == index ? theme.color("accent") : theme.color("border");
		m_cells[i].frame->setStyleSheet(QStringLiteral("QFrame#NotebookCell { border: 1px solid %1; border-radius: 4px; }").arg(border.name()));
	}
	Cell &cell = m_cells[index];
	if (editor) {
		if (cell.rendered->isVisible()) {
			m_scroll->ensureWidgetVisible(cell.frame);
		} else {
			cell.editor->setFocus();
		}
	}
	m_scroll->ensureWidgetVisible(cell.frame, 0, 20);
}

void NotebookEditor::ensureKernel()
{
	const QString python = PythonEnv::interpreter(m_workspace);
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	if (!python.isEmpty()) {
		PythonEnv::activate(env, python);
	}
	if (!m_kernel) {
		m_kernel = new NotebookKernel(this);
		connect(m_kernel, &NotebookKernel::output, this, [this](int id, const QJsonObject &output) {
			const int i = indexOfRun(id);
			if (i < 0) {
				return;
			}
			Notebook::appendOutput(m_cells[i].data.outputs, output);
			m_cells[i].outputsDirty = true;
			if (!m_outputTimer.isActive()) {
				m_outputTimer.start(); // many prints in a row are drawn together
			}
		});
		connect(m_kernel, &NotebookKernel::finished, this, [this](int id, int count, bool) {
			const int i = indexOfRun(id);
			if (i < 0) {
				return;
			}
			Cell &cell = m_cells[i];
			cell.runId = -1;
			if (count >= 0) {
				cell.data.executionCount = count;
			}
			showCellOutputs(cell);
			cell.outputsDirty = false;
			updatePrompt(cell);
			setModified(true);
		});
		connect(m_kernel, &NotebookKernel::inputRequested, this, [this](int id, const QString &prompt) {
			bool ok = false;
			const QString value = QInputDialog::getText(this, tr("Input"), prompt.isEmpty() ? tr("The cell asks for input:") : prompt, QLineEdit::Normal, QString(), &ok);
			const int i = indexOfRun(id);
			if (i >= 0) {
				Notebook::appendOutput(m_cells[i].data.outputs, QJsonObject { { QStringLiteral("output_type"), QStringLiteral("stream") },
																				{ QStringLiteral("name"), QStringLiteral("stdout") },
																				{ QStringLiteral("text"), prompt + value + QLatin1Char('\n') } });
				showCellOutputs(m_cells[i]);
			}
			m_kernel->sendInput(ok ? value : QString());
		});
		connect(m_kernel, &NotebookKernel::busyChanged, this, &NotebookEditor::updateStatus);
		connect(m_kernel, &NotebookKernel::failed, this, [this](const QString &message) {
			m_error->setText(message);
			m_error->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
			m_error->show();
		});
		m_outputTimer.setSingleShot(true);
		m_outputTimer.setInterval(60);
		connect(&m_outputTimer, &QTimer::timeout, this, [this] {
			for (Cell &cell : m_cells) {
				if (cell.outputsDirty) {
					cell.outputsDirty = false;
					showCellOutputs(cell);
				}
			}
		});
	}
	m_kernel->setInterpreter(python, QFileInfo(m_path).absolutePath(), env);
	m_pythonLabel = python.isEmpty() ? QString() : PythonEnv::label(python);
}

void NotebookEditor::runCell(int index)
{
	if (index < 0 || index >= m_cells.size()) {
		return;
	}
	Cell &cell = m_cells[index];
	if (cell.data.type == QLatin1String("markdown")) {
		renderMarkdown(cell, true);
		return;
	}
	if (cell.data.type != QLatin1String("code") || cell.runId >= 0 || !m_canRun || m_broken) {
		return;
	}
	syncSources();
	ensureKernel();
	m_error->setVisible(!m_canRun);
	cell.data.outputs = QJsonArray();
	cell.data.executionCount = QJsonValue::Null;
	showCellOutputs(cell);
	cell.runId = m_kernel->execute(cell.data.source);
	updatePrompt(cell);
	updateStatus();
	setModified(true);
}

void NotebookEditor::runAll()
{
	for (int i = 0; i < m_cells.size(); ++i) {
		if (m_cells[i].data.type == QLatin1String("code")) {
			runCell(i);
		}
	}
}

void NotebookEditor::interrupt()
{
	if (m_kernel) {
		m_kernel->interrupt();
	}
}

void NotebookEditor::restartKernel()
{
	if (m_kernel) {
		m_kernel->restart();
	}
	updateStatus();
}

void NotebookEditor::clearOutputs()
{
	bool changed = false;
	for (Cell &cell : m_cells) {
		if (cell.runId >= 0) {
			continue; // still running: its outputs are on their way
		}
		changed = changed || !cell.data.outputs.isEmpty() || !cell.data.executionCount.isNull();
		cell.data.outputs = QJsonArray();
		cell.data.executionCount = QJsonValue::Null;
		showCellOutputs(cell);
		updatePrompt(cell);
	}
	if (changed) {
		setModified(true);
	}
}

void NotebookEditor::insertCell(int index, const QString &type)
{
	if (m_broken) {
		return;
	}
	index = qBound(0, index, int(m_cells.size()));
	Cell cell;
	cell.data.type = type;
	m_cells.insert(index, cell);
	m_listLayout->insertWidget(index, buildCell(m_cells[index]));
	setModified(true);
	focusCell(index);
}

void NotebookEditor::setCellType(int index, const QString &type)
{
	if (index < 0 || index >= m_cells.size() || m_cells[index].data.type == type) {
		return;
	}
	Cell &cell = m_cells[index];
	if (cell.runId >= 0) {
		cell.type->setCurrentIndex(cell.type->findData(cell.data.type));
		return;
	}
	cell.data.type = type;
	cell.data.outputs = QJsonArray();
	cell.data.executionCount = QJsonValue::Null;
	const QString lang = language(type);
	cell.editor->setLanguage(lang.isEmpty() ? Languages::plainText() : Languages::byId(lang));
	fitEditor(cell.editor);
	renderMarkdown(cell, false);
	showCellOutputs(cell);
	updatePrompt(cell);
	setModified(true);
}

void NotebookEditor::moveCell(int index, int delta)
{
	const int to = index + delta;
	if (index < 0 || to < 0 || to >= m_cells.size()) {
		return;
	}
	m_cells.move(index, to);
	QFrame *frame = m_cells[to].frame;
	m_listLayout->removeWidget(frame);
	m_listLayout->insertWidget(to, frame);
	setModified(true);
	focusCell(to, false);
}

void NotebookEditor::deleteCell(int index)
{
	if (index < 0 || index >= m_cells.size()) {
		return;
	}
	// shortcut: a deleted cell cannot be brought back with undo; reload from disk if needed
	m_cells[index].frame->deleteLater();
	m_listLayout->removeWidget(m_cells[index].frame);
	m_cells.removeAt(index);
	if (m_cells.isEmpty()) {
		insertCell(0, QStringLiteral("code"));
	}
	setModified(true);
	focusCell(qMin(index, int(m_cells.size()) - 1));
}

void NotebookEditor::syncSources()
{
	for (Cell &cell : m_cells) {
		cell.data.source = cell.editor->toPlainText();
	}
}

void NotebookEditor::setModified(bool modified)
{
	if (m_modified != modified) {
		m_modified = modified;
		emit modificationChanged(modified);
	}
}

void NotebookEditor::updateStatus()
{
	const bool busy = m_kernel && m_kernel->isBusy();
	m_interrupt->setEnabled(busy);
	QString state = !m_canRun || m_broken ? QString()
		: !m_kernel || !m_kernel->isRunning() ? tr("Kernel not started")
		: busy ? tr("Running")
		: tr("Idle");
	if (!m_pythonLabel.isEmpty() && !state.isEmpty()) {
		state = QStringLiteral("%1 · %2").arg(m_pythonLabel, state);
	}
	m_status->setText(state);
}

bool NotebookEditor::save()
{
	return saveAs(m_path);
}

bool NotebookEditor::saveAs(const QString &path)
{
	if (m_broken) {
		return false; // the file could not be read; writing would replace it with an empty notebook
	}
	syncSources();
	m_notebook.cells.clear();
	for (const Cell &cell : std::as_const(m_cells)) {
		m_notebook.cells.append(cell.data);
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(m_notebook.serialize()) < 0 || !file.commit()) {
		m_error->setText(tr("Could not save %1: %2").arg(path, file.errorString()));
		m_error->show();
		return false;
	}
	if (path != m_path) {
		m_path = path;
		emit titleChanged();
	}
	setModified(false);
	return true;
}

int NotebookEditor::indexOfRun(int id) const
{
	for (int i = 0; i < m_cells.size(); ++i) {
		if (m_cells[i].runId == id) {
			return i;
		}
	}
	return -1;
}

int NotebookEditor::indexOfWidget(const QObject *object) const
{
	for (; object; object = object->parent()) {
		for (int i = 0; i < m_cells.size(); ++i) {
			if (m_cells[i].frame == object) {
				return i;
			}
		}
	}
	return -1;
}

bool NotebookEditor::eventFilter(QObject *watched, QEvent *event)
{
	const int index = indexOfWidget(watched);
	if (index < 0) {
		return EditorTab::eventFilter(watched, event);
	}
	Cell &cell = m_cells[index];
	switch (event->type()) {
	case QEvent::FocusIn:
		if (index != m_current) {
			focusCell(index, false);
		}
		break;
	case QEvent::MouseButtonDblClick:
		if (watched == cell.rendered) {
			renderMarkdown(cell, false);
			return true;
		}
		break;
	case QEvent::MouseButtonPress:
		if (watched == cell.rendered && index != m_current) {
			focusCell(index, false);
		}
		break;
	case QEvent::Wheel:
		// The cell never scrolls on its own: the wheel moves the notebook.
		if (watched == cell.editor->viewport() && !(static_cast<QWheelEvent *>(event)->modifiers() & Qt::ControlModifier)) {
			QCoreApplication::sendEvent(m_scroll->viewport(), event);
			return true;
		}
		break;
	case QEvent::ShortcutOverride:
	case QEvent::KeyPress: {
		if (watched != cell.editor) {
			break;
		}
		auto *key = static_cast<QKeyEvent *>(event);
		const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
		const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::KeypadModifier;
		const bool runKey = enter && (mods == Qt::ShiftModifier || mods == Qt::ControlModifier || mods == Qt::AltModifier);
		const bool escape = key->key() == Qt::Key_Escape && mods == Qt::NoModifier && cell.data.type == QLatin1String("markdown");
		if (!runKey && !escape) {
			break;
		}
		if (event->type() == QEvent::ShortcutOverride) {
			event->accept(); // ours, not a window shortcut (Shift+Enter also runs the Python REPL)
			return true;
		}
		if (escape) {
			renderMarkdown(cell, true);
			return true;
		}
		runCell(index);
		if (mods == Qt::ShiftModifier) {
			if (index + 1 >= m_cells.size()) {
				insertCell(index + 1, QStringLiteral("code"));
			} else {
				focusCell(index + 1);
			}
		} else if (mods == Qt::AltModifier) {
			insertCell(index + 1, QStringLiteral("code"));
		}
		return true;
	}
	default:
		break;
	}
	return EditorTab::eventFilter(watched, event);
}
