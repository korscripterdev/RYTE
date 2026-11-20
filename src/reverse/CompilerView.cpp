#include "reverse/CompilerView.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScrollBar>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolTip>
#include <QVBoxLayout>

namespace {

bool isCpp(const QString &path)
{
	const QString s = QFileInfo(path).suffix().toLower();
	return s != QLatin1String("c") && s != QLatin1String("h");
}

QString findCompiler(bool cpp, bool clangOnly)
{
	const QStringList names = cpp ? (clangOnly ? QStringList { QStringLiteral("clang++") } : QStringList { QStringLiteral("c++"), QStringLiteral("clang++"), QStringLiteral("g++") })
								  : (clangOnly ? QStringList { QStringLiteral("clang") } : QStringList { QStringLiteral("cc"), QStringLiteral("clang"), QStringLiteral("gcc") });
	for (const QString &n : names) {
		const QString path = QStandardPaths::findExecutable(n);
		if (!path.isEmpty()) {
			return path;
		}
	}
	return QString();
}

// One struct drawn byte by byte: a colour per field, padding hatched.
class LayoutGrid : public QWidget
{
public:
	LayoutGrid(const CompilerOutput::Record &record, QWidget *parent)
		: QWidget(parent)
		, m_record(record)
	{
		setMouseTracking(true);
		const int rows = qMax(1, (record.size + kPerRow - 1) / kPerRow);
		setFixedSize(kPerRow * kCell + 1, rows * kCell + 1);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const Theme &t = RYTE_THEME.theme();
		const QColor border = t.color(QStringLiteral("border"));
		for (int byte = 0; byte < m_record.size; ++byte) {
			const QRect cell = rectFor(byte);
			const int f = fieldAt(byte);
			if (f < 0) {
				p.fillRect(cell, QBrush(t.color(QStringLiteral("textMuted")), Qt::BDiagPattern));
			} else {
				QColor c = QColor::fromHsv((f * 67) % 360, 120, 210);
				c.setAlpha(170);
				p.fillRect(cell, c);
			}
			p.setPen(border);
			p.drawRect(cell);
		}
		// Field names in the first byte of each field, offsets in the corner.
		QFont small = font();
		small.setPointSizeF(small.pointSizeF() * 0.8);
		p.setFont(small);
		for (int i = 0; i < m_record.fields.size(); ++i) {
			const CompilerOutput::Field &field = m_record.fields.at(i);
			if (field.offset >= m_record.size) {
				continue;
			}
			const QRect cell = rectFor(field.offset).adjusted(3, 2, -2, -2);
			p.setPen(Qt::black);
			const int span = qMin(field.size, kPerRow - field.offset % kPerRow);
			p.drawText(QRect(cell.topLeft(), QSize(qMax(1, span) * kCell - 5, cell.height())), Qt::AlignLeft | Qt::AlignVCenter,
				p.fontMetrics().elidedText(field.name, Qt::ElideRight, qMax(1, span) * kCell - 6));
		}
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		const int byte = (event->position().toPoint().y() / kCell) * kPerRow + event->position().toPoint().x() / kCell;
		const int f = byte < m_record.size ? fieldAt(byte) : -2;
		if (f == -2) {
			QToolTip::hideText();
			return;
		}
		const QString text = f < 0 ? QCoreApplication::translate("CompilerView", "Byte %1: padding").arg(byte)
								   : QCoreApplication::translate("CompilerView", "Byte %1: %2 %3 (offset %4, %5 bytes)")
										 .arg(byte).arg(m_record.fields.at(f).type, m_record.fields.at(f).name).arg(m_record.fields.at(f).offset).arg(m_record.fields.at(f).size);
		QToolTip::showText(event->globalPosition().toPoint(), text, this);
	}

private:
	static constexpr int kPerRow = 8;
	static constexpr int kCell = 44;

	QRect rectFor(int byte) const { return QRect((byte % kPerRow) * kCell, (byte / kPerRow) * kCell, kCell, kCell); }
	int fieldAt(int byte) const
	{
		for (int i = int(m_record.fields.size()) - 1; i >= 0; --i) {
			const CompilerOutput::Field &f = m_record.fields.at(i);
			if (byte >= f.offset && byte < f.offset + qMax(1, f.size)) {
				return i;
			}
		}
		return -1;
	}

	CompilerOutput::Record m_record;
};

} // namespace

CompilerView::CompilerView(CodeEditorTab *source, int page, QWidget *parent)
	: EditorTab(parent)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	m_flags = new QLineEdit(isCpp(filePath()) ? QStringLiteral("-O2 -std=c++20") : QStringLiteral("-O2"), this);
	m_flags->setToolTip(tr("Compiler options, e.g. -O0, -O3, -march=native"));
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(new QLabel(tr("Options:"), this));
	bar->addWidget(m_flags, 1);
	bar->addWidget(m_status, 2);
	layout->addLayout(bar);
	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	m_asm = new QPlainTextEdit(m_tabs);
	m_asm->setReadOnly(true);
	m_asm->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_asm->setFont(RYTE_THEME.editorFont());
	m_tabs->addTab(m_asm, tr("Assembly"));
	m_layoutScroll = new QScrollArea(m_tabs);
	m_layoutScroll->setWidgetResizable(true);
	m_tabs->addTab(m_layoutScroll, tr("Memory Layout"));
	m_tabs->setCurrentIndex(page);
	layout->addWidget(m_tabs, 1);

	m_timer.setSingleShot(true);
	m_timer.setInterval(500);
	connect(&m_timer, &QTimer::timeout, this, &CompilerView::compile);
	connect(m_flags, &QLineEdit::editingFinished, this, &CompilerView::compile);
	if (m_source) {
		connect(m_source->editor()->document(), &QTextDocument::contentsChanged, this, [this] { m_timer.start(); });
		connect(m_source->editor(), &QPlainTextEdit::cursorPositionChanged, this, &CompilerView::highlightFromSource);
	}
	// Clicking an instruction shows its source line.
	connect(m_asm, &QPlainTextEdit::cursorPositionChanged, this, [this] {
		const int i = m_asm->textCursor().blockNumber();
		if (m_source && m_asm->hasFocus() && i >= 0 && i < m_lines.size() && m_lines.at(i).sourceLine > 0) {
			m_source->editor()->goToLine(m_lines.at(i).sourceLine - 1, 0);
		}
	});
	m_temp = QDir::temp().filePath(QStringLiteral("ryte-compiler-%1").arg(QCoreApplication::applicationPid()));
	compile();
}

void CompilerView::showPage(int page)
{
	m_tabs->setCurrentIndex(page);
}

QString CompilerView::filePath() const
{
	return m_source ? m_source->filePath() : QString();
}

QString CompilerView::title() const
{
	return tr("Compiler: %1").arg(QFileInfo(filePath()).fileName());
}

void CompilerView::compile()
{
	if (!m_source) {
		return;
	}
	const QFileInfo fi(filePath());
	const bool cpp = isCpp(fi.fileName());
	// The editor's text, unsaved edits included, next to nothing else; includes come from the file's folder.
	QDir().mkpath(m_temp);
	const QString file = QDir(m_temp).filePath(fi.fileName());
	QFile f(file);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		m_status->setText(f.errorString());
		return;
	}
	f.write(m_source->editor()->toPlainText().toUtf8());
	f.close();
	const QStringList flags = QProcess::splitCommand(m_flags->text());
	const QStringList common = flags + QStringList { QStringLiteral("-I") + fi.absolutePath(), file };

	const QString compiler = findCompiler(cpp, false);
	if (compiler.isEmpty()) {
		m_asm->setPlainText(tr("No C / C++ compiler was found (cc, clang or gcc). Install Xcode's command-line tools, build-essential, or LLVM."));
	} else {
		if (m_asmProcess) {
			m_asmProcess->disconnect(this);
			m_asmProcess->kill();
		}
		auto *p = new QProcess(this);
		m_asmProcess = p;
		m_status->setText(tr("Compiling…"));
		connect(p, &QProcess::finished, this, [this, p](int code) {
			p->deleteLater();
			if (code != 0) {
				m_status->setText(tr("Compile error"));
				m_asm->setPlainText(QString::fromLocal8Bit(p->readAllStandardError()));
				m_lines.clear();
				return;
			}
			m_status->setText(QFileInfo(p->program()).fileName() + QLatin1Char(' ') + m_flags->text());
			showAssembly(QString::fromLocal8Bit(p->readAllStandardOutput()));
		});
		p->start(compiler, QStringList { QStringLiteral("-S"), QStringLiteral("-g"), QStringLiteral("-fno-asynchronous-unwind-tables"), QStringLiteral("-o"), QStringLiteral("-") } + common);
	}

	const QString clang = findCompiler(cpp, true);
	if (clang.isEmpty()) {
		auto *note = new QLabel(tr("The memory layout comes from clang, which was not found."), m_layoutScroll);
		note->setObjectName(QStringLiteral("Muted"));
		m_layoutScroll->setWidget(note);
		return;
	}
	if (m_layoutProcess) {
		m_layoutProcess->disconnect(this);
		m_layoutProcess->kill();
	}
	auto *l = new QProcess(this);
	m_layoutProcess = l;
	connect(l, &QProcess::finished, this, [this, l] {
		l->deleteLater();
		showLayouts(QString::fromLocal8Bit(l->readAllStandardOutput()));
	});
	l->start(clang, QStringList { QStringLiteral("-fsyntax-only"), QStringLiteral("-Xclang"), QStringLiteral("-fdump-record-layouts-complete") } + common);
}

void CompilerView::showAssembly(const QString &assembly)
{
	m_lines = CompilerOutput::filterAssembly(assembly, filePath());
	QStringList text;
	for (const CompilerOutput::AsmLine &l : std::as_const(m_lines)) {
		text << l.text;
	}
	const int scroll = m_asm->verticalScrollBar() ? m_asm->verticalScrollBar()->value() : 0;
	m_asm->setPlainText(text.isEmpty() ? tr("(no code: write a function)") : text.join(QLatin1Char('\n')));
	m_asm->verticalScrollBar()->setValue(scroll);
	highlightFromSource();
}

void CompilerView::highlightFromSource()
{
	if (!m_source) {
		return;
	}
	// The instructions of the caret's line, and a faint colour per source line so blocks are easy to follow.
	const int line = m_source->editor()->textCursor().blockNumber() + 1;
	QList<QTextEdit::ExtraSelection> marks;
	const QColor accent = RYTE_THEME.theme().color(QStringLiteral("accent"));
	int first = -1;
	for (int i = 0; i < m_lines.size(); ++i) {
		if (m_lines.at(i).sourceLine <= 0) {
			continue;
		}
		QTextEdit::ExtraSelection s;
		s.cursor = QTextCursor(m_asm->document()->findBlockByNumber(i));
		s.format.setProperty(QTextFormat::FullWidthSelection, true);
		QColor c = m_lines.at(i).sourceLine == line ? accent : QColor::fromHsv((m_lines.at(i).sourceLine * 47) % 360, 90, 200);
		c.setAlpha(m_lines.at(i).sourceLine == line ? 90 : 28);
		s.format.setBackground(c);
		marks << s;
		if (m_lines.at(i).sourceLine == line && first < 0) {
			first = i;
		}
	}
	m_asm->setExtraSelections(marks);
	if (first >= 0 && !m_asm->hasFocus()) {
		const QTextBlock block = m_asm->document()->findBlockByNumber(first);
		const QRect r = m_asm->cursorRect(QTextCursor(block));
		if (r.top() < 0 || r.bottom() > m_asm->viewport()->height()) {
			QTextCursor c(block);
			m_asm->setTextCursor(c);
			m_asm->centerCursor();
		}
	}
}

void CompilerView::showLayouts(const QString &dump)
{
	const QList<CompilerOutput::Record> records = CompilerOutput::parseRecordLayouts(dump);
	auto *page = new QWidget;
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(8, 8, 8, 8);
	v->setSpacing(6);
	if (records.isEmpty()) {
		auto *none = new QLabel(tr("No struct, class or union is defined here (or the file does not compile)."), page);
		none->setObjectName(QStringLiteral("Muted"));
		v->addWidget(none);
	}
	for (const CompilerOutput::Record &r : records) {
		const int padding = r.padding();
		QString head = tr("<b>%1 %2</b> — sizeof %3, align %4").arg(r.kind, r.name.toHtmlEscaped()).arg(r.size).arg(r.align);
		if (padding > 0 && r.size > 0) {
			head += tr(", <span style='color:%1'>%2 bytes of padding (%3%)</span>")
						.arg(RYTE_THEME.theme().color(QStringLiteral("warning")).name())
						.arg(padding)
						.arg(padding * 100 / r.size);
		}
		const int packed = r.packedSize();
		if (r.kind != QLatin1String("union") && packed < r.size) {
			head += tr(" · ordering the fields from largest to smallest alignment makes it %1 bytes").arg(packed);
		}
		auto *title = new QLabel(head, page);
		title->setWordWrap(true);
		v->addWidget(title);
		v->addWidget(new LayoutGrid(r, page));
		QStringList rows;
		for (const CompilerOutput::Field &f : r.fields) {
			rows << QStringLiteral("<tr><td align=right>%1</td><td align=right>%2</td><td>%3</td><td>%4</td></tr>")
						.arg(f.offset).arg(f.size).arg(f.type.toHtmlEscaped(), f.name.toHtmlEscaped());
		}
		auto *table = new QLabel(QStringLiteral("<table cellspacing=0 cellpadding=3><tr><th align=right>%1</th><th align=right>%2</th><th align=left>%3</th><th align=left>%4</th></tr>%5</table>")
									 .arg(tr("Offset"), tr("Size"), tr("Type"), tr("Field"), rows.join(QString())),
			page);
		table->setTextInteractionFlags(Qt::TextSelectableByMouse);
		v->addWidget(table);
		v->addSpacing(12);
	}
	v->addStretch(1);
	m_layoutScroll->setWidget(page);
}
