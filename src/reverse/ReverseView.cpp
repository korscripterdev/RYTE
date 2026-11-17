#include "reverse/ReverseView.h"

#include "core/Settings.h"
#include "reverse/BinaryView.h"
#include "reverse/Decompiler.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QDir>
#include <QMouseEvent>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProcess>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

constexpr int kAddressRole = Qt::UserRole;

QString hex(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

QFont codeFont()
{
	QFont f = RYTE_THEME.editorFont();
	f.setStyleHint(QFont::Monospace);
	return f;
}

// Ctrl+wheel zooms the graph; plain wheel scrolls.
class GraphView : public QGraphicsView
{
public:
	using QGraphicsView::QGraphicsView;

protected:
	void wheelEvent(QWheelEvent *event) override
	{
		if (event->modifiers() & Qt::ControlModifier) {
			const qreal f = event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
			scale(f, f);
			return;
		}
		QGraphicsView::wheelEvent(event);
	}
};

} // namespace

ReverseView::ReverseView(const QString &path, Disasm::Arch arch, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_arch(arch)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Toolbar
	auto *bar = new QWidget(this);
	auto *row = new QHBoxLayout(bar);
	row->setContentsMargins(8, 6, 8, 6);
	const auto button = [&](const QString &text, const QString &icon, const QString &tip) {
		auto *b = new QToolButton(bar);
		b->setText(text);
		b->setToolTip(tip);
		if (!icon.isEmpty()) {
			b->setIcon(RYTE_THEME.icon(icon));
			b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		}
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	QToolButton *open = button(tr("Open…"), QStringLiteral("folder-open"), tr("Open another file for reversing"));
	connect(open, &QToolButton::clicked, this, &ReverseView::openRequested);
	m_archBox = new QComboBox(bar);
	for (const Disasm::ArchInfo &a : Disasm::architectures()) {
		m_archBox->addItem(a.name, int(a.arch));
	}
	m_archBox->setCurrentIndex(m_archBox->findData(int(arch)));
	m_archBox->setToolTip(tr("CPU architecture"));
	row->addWidget(m_archBox);
	connect(m_archBox, &QComboBox::currentIndexChanged, this, [this] {
		m_arch = Disasm::Arch(m_archBox->currentData().toInt());
		m_decompiledAddress = 0;
		showFunction(m_function.address, false);
	});
	m_goTo = new QLineEdit(bar);
	m_goTo->setPlaceholderText(tr("Go to address or name (G)"));
	m_goTo->setClearButtonEnabled(true);
	m_goTo->setMaximumWidth(260);
	row->addWidget(m_goTo);
	connect(m_goTo, &QLineEdit::returnPressed, this, [this] {
		const QString text = m_goTo->text().trimmed();
		bool ok = false;
		quint64 address = text.toULongLong(&ok, 16);
		if (!ok) {
			address = text.toULongLong(&ok, 0);
		}
		for (auto it = m_names.cbegin(); !ok && it != m_names.cend(); ++it) {
			if (it.value() == text) {
				address = it.key();
				ok = true;
			}
		}
		if (ok) {
			goTo(address);
		} else {
			m_status->setText(tr("No address or function named %1").arg(text));
		}
	});
	row->addSpacing(12);
	const QStringList pages { tr("Disassembly"), tr("Graph"), tr("Decompile (F5)"), tr("Info") };
	for (int i = 0; i < pages.size(); ++i) {
		QToolButton *b = button(pages.at(i), QString(), QString());
		b->setCheckable(true);
		m_pageButtons << b;
		connect(b, &QToolButton::clicked, this, [this, i] { i == Decompiled ? showDecompiled() : showPage(Page(i)); });
	}
	row->addStretch(1);
	QToolButton *run = button(tr("Run"), QStringLiteral("play"), tr("Run the file in the terminal"));
	connect(run, &QToolButton::clicked, this, [this] {
		const QFileInfo fi(m_path);
		emit runRequested(QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(fi.absoluteFilePath())), fi.absolutePath());
	});
	QToolButton *debug = button(tr("Debug"), QStringLiteral("bug"), tr("Open the file in lldb or gdb in the terminal"));
	connect(debug, &QToolButton::clicked, this, [this] {
		const QFileInfo fi(m_path);
		QString debugger = QStandardPaths::findExecutable(QStringLiteral("lldb"));
		if (debugger.isEmpty()) {
			debugger = QStandardPaths::findExecutable(QStringLiteral("gdb"));
		}
		if (debugger.isEmpty()) {
			m_status->setText(tr("Install lldb or gdb to debug binaries"));
			return;
		}
		emit runRequested(QStringLiteral("\"%1\" \"%2\"").arg(debugger, QDir::toNativeSeparators(fi.absoluteFilePath())), fi.absolutePath());
	});
	QToolButton *hexButton = button(tr("Hex"), QStringLiteral("file-code"), tr("Show the current function's bytes in the hex editor"));
	connect(hexButton, &QToolButton::clicked, this, [this] { emit openHexRequested(m_path, BinaryFile::offsetOf(m_info, m_function.address)); });
	layout->addWidget(bar);

	// Functions | pages
	auto *split = new QSplitter(Qt::Horizontal, this);
	auto *left = new QWidget(split);
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(6, 0, 0, 6);
	m_filter = new QLineEdit(left);
	m_filter->setPlaceholderText(tr("Filter functions"));
	m_filter->setClearButtonEnabled(true);
	m_functions = new QTreeWidget(left);
	m_functions->setHeaderLabels({ tr("Function"), tr("Address") });
	m_functions->setRootIsDecorated(false);
	m_functions->setUniformRowHeights(true);
	m_functions->header()->setStretchLastSection(false);
	m_functions->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	lv->addWidget(m_filter);
	lv->addWidget(m_functions, 1);
	connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int i = 0; i < m_functions->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_functions->topLevelItem(i);
			item->setHidden(!text.isEmpty() && !item->text(0).contains(text, Qt::CaseInsensitive) && !item->text(1).contains(text, Qt::CaseInsensitive));
		}
	});
	connect(m_functions, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { showFunction(item->data(0, kAddressRole).toULongLong(), true); });
	connect(m_functions, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) { showFunction(item->data(0, kAddressRole).toULongLong(), true); });

	auto *right = new QWidget(split);
	auto *rv = new QVBoxLayout(right);
	rv->setContentsMargins(0, 0, 0, 0);
	rv->setSpacing(0);
	m_pages = new QStackedWidget(right);
	m_listing = new QPlainTextEdit(m_pages);
	m_listing->setReadOnly(true);
	m_listing->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_listing->setFont(codeFont());
	m_listing->setToolTip(tr("Double-click a branch or call to follow it"));
	m_listing->viewport()->installEventFilter(this);
	m_pages->addWidget(m_listing);
	m_scene = new QGraphicsScene(this);
	m_graphView = new GraphView(m_scene, m_pages);
	m_graphView->setDragMode(QGraphicsView::ScrollHandDrag);
	m_graphView->setRenderHint(QPainter::Antialiasing);
	m_graphView->setToolTip(tr("Drag to move, Ctrl+wheel to zoom"));
	m_pages->addWidget(m_graphView);
	m_decompiled = new QPlainTextEdit(m_pages);
	m_decompiled->setReadOnly(true);
	m_decompiled->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_decompiled->setFont(codeFont());
	m_pages->addWidget(m_decompiled);
	m_infoView = new BinaryView(path, m_pages);
	connect(m_infoView, &BinaryView::openHexRequested, this, &ReverseView::openHexRequested);
	m_pages->addWidget(m_infoView);
	m_status = new QLabel(right);
	m_status->setContentsMargins(8, 4, 8, 4);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	rv->addWidget(m_pages, 1);
	rv->addWidget(m_status);
	split->addWidget(left);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setSizes({ 240, 800 });
	layout->addWidget(split, 1);

	new QShortcut(QKeySequence(Qt::Key_F5), this, this, &ReverseView::showDecompiled, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::Key_G), this, this, [this] { m_goTo->setFocus(); m_goTo->selectAll(); }, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::Key_Space), this, this, [this] { showPage(m_pages->currentIndex() == Graph ? Disassembly : Graph); }, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::Key_Escape), this, this, [this] {
		if (!m_back.isEmpty()) {
			showFunction(m_back.takeLast(), false);
		}
	}, Qt::WidgetWithChildrenShortcut);
	load();
}

ReverseView::~ReverseView()
{
	delete m_tempDir;
}

QString ReverseView::title() const
{
	return QFileInfo(m_path).fileName();
}

void ReverseView::reload()
{
	m_infoView->reload();
	load();
}

void ReverseView::load()
{
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) {
		m_status->setText(tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), f.errorString()));
		return;
	}
	m_data = f.readAll();
	m_info = BinaryFile::parse(m_data);
	listFunctions();
	if (!Disasm::available()) {
		m_listing->setPlainText(tr("This build of RYTE has no disassembler (built without Capstone)."));
		showPage(Info);
		return;
	}
	quint64 start = m_info.entry;
	if (!start && m_functions->topLevelItemCount()) {
		start = m_functions->topLevelItem(0)->data(0, kAddressRole).toULongLong();
	}
	if (m_info.format.isEmpty()) {
		start = 0; // raw bytes (firmware, shellcode): disassemble from the start
	}
	showPage(Disassembly);
	m_back.clear();
	showFunction(start, false);
}

QByteArray ReverseView::read(quint64 address, int size) const
{
	if (m_info.format.isEmpty()) {
		return address < quint64(m_data.size()) ? m_data.mid(qsizetype(address), size) : QByteArray();
	}
	const qint64 offset = BinaryFile::offsetOf(m_info, address);
	if (offset < 0 || offset >= m_data.size()) {
		return QByteArray();
	}
	// Stay inside the section that holds the address.
	for (const BinaryFile::Section &s : m_info.sections) {
		if (address >= s.address && address < s.address + s.size) {
			return m_data.mid(offset, int(qMin<quint64>(quint64(size), s.address + s.size - address)));
		}
	}
	return m_data.mid(offset, size);
}

QString ReverseView::nameAt(quint64 address) const
{
	const QString name = m_names.value(address);
	return name.isEmpty() ? QStringLiteral("sub_%1").arg(address, 0, 16) : name;
}

void ReverseView::listFunctions()
{
	m_names.clear();
	m_functions->clear();
	const auto add = [this](quint64 address, const QString &name) {
		if (!address || m_names.contains(address) || BinaryFile::offsetOf(m_info, address) < 0) {
			return;
		}
		m_names.insert(address, name);
	};
	for (const BinaryFile::Symbol &s : std::as_const(m_info.symbols)) {
		if (s.kind == QLatin1String("function")) {
			add(s.address, s.name);
		}
	}
	for (const BinaryFile::Symbol &s : std::as_const(m_info.exports)) {
		add(s.address, s.name);
	}
	add(m_info.entry, QStringLiteral("entry")); // last, so a symbol's own name wins
	QList<quint64> addresses = m_names.keys();
	std::sort(addresses.begin(), addresses.end());
	for (quint64 a : std::as_const(addresses)) {
		auto *item = new QTreeWidgetItem(m_functions, { m_names.value(a), hex(a) });
		item->setData(0, kAddressRole, a);
	}
}

void ReverseView::goTo(quint64 address)
{
	// Inside the shown function: just move the cursor there.
	for (const Disasm::Block &b : std::as_const(m_function.blocks)) {
		if (address >= b.start && address < b.end) {
			const QTextDocument *doc = m_listing->document();
			const QString key = hex(address);
			for (QTextBlock line = doc->begin(); line.isValid(); line = line.next()) {
				if (line.text().startsWith(key + QLatin1Char(' '))) {
					m_listing->setTextCursor(QTextCursor(line));
					m_listing->centerCursor();
					showPage(Disassembly);
					return;
				}
			}
		}
	}
	showFunction(address, true);
}

bool ReverseView::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_listing->viewport() && event->type() == QEvent::MouseButtonDblClick) {
		const int line = m_listing->cursorForPosition(static_cast<QMouseEvent *>(event)->position().toPoint()).blockNumber();
		if (m_lineTargets.contains(line)) {
			goTo(m_lineTargets.value(line));
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}

void ReverseView::showFunction(quint64 address, bool remember)
{
	if (!Disasm::available()) {
		return;
	}
	if (remember && !m_function.blocks.isEmpty() && m_function.address != address) {
		m_back << m_function.address; // Esc comes back here
	}
	m_function = Disasm::analyze(m_arch, [this](quint64 a, int n) { return read(a, n); }, address, nameAt(address));
	m_lineTargets.clear();
	QStringList lines;
	int count = 0;
	int bytesWidth = 0;
	for (const Disasm::Block &b : std::as_const(m_function.blocks)) {
		for (const Disasm::Insn &i : b.insns) {
			bytesWidth = qMax(bytesWidth, int(i.bytes.size()));
		}
	}
	for (const Disasm::Block &b : std::as_const(m_function.blocks)) {
		if (!lines.isEmpty()) {
			lines << QString();
		}
		lines << (b.start == address ? QStringLiteral("; ── %1 ──").arg(m_function.name) : QStringLiteral("%1:").arg(QStringLiteral("loc_%1").arg(b.start, 0, 16)));
		for (const Disasm::Insn &i : b.insns) {
			QString operands = i.operands;
			if (i.target) {
				const QString name = m_names.value(i.target);
				if (!name.isEmpty()) {
					operands += QStringLiteral("    ; %1").arg(name);
				}
				m_lineTargets.insert(int(lines.size()), i.target);
			}
			lines << QStringLiteral("%1  %2  %3 %4").arg(hex(i.address), -14).arg(i.bytes, -bytesWidth).arg(i.mnemonic, -8).arg(operands);
			++count;
		}
	}
	if (m_function.blocks.isEmpty()) {
		lines << tr("Nothing to disassemble at %1 (not in a code section?)").arg(hex(address));
	}
	m_listing->setPlainText(lines.join(QLatin1Char('\n')));
	m_status->setText(tr("%1 at %2 · %3 blocks, %4 instructions · %5").arg(m_function.name, hex(address)).arg(m_function.blocks.size()).arg(count).arg(Disasm::archName(m_arch))
		+ (m_function.truncated ? tr(" · stopped at the instruction limit") : QString()));
	for (int i = 0; i < m_functions->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_functions->topLevelItem(i);
		if (item->data(0, kAddressRole).toULongLong() == address) {
			m_functions->setCurrentItem(item);
			break;
		}
	}
	m_decompiled->clear();
	drawGraph();
	if (m_pages->currentIndex() == Decompiled) {
		showDecompiled(); // stay in C, like IDA's pseudocode view
	} else if (m_pages->currentIndex() == Info) {
		showPage(Disassembly);
	}
}

void ReverseView::drawGraph()
{
	m_scene->clear();
	if (m_function.blocks.isEmpty()) {
		return;
	}
	const Theme &theme = RYTE_THEME.theme();
	const QFont font = codeFont();
	const QFontMetricsF fm(font);
	// Layers by shortest distance from the entry; back edges (loops) don't push blocks down.
	QHash<quint64, int> layer;
	QList<quint64> queue { m_function.address };
	layer.insert(m_function.address, 0);
	for (int q = 0; q < queue.size(); ++q) {
		const Disasm::Block b = m_function.blocks.value(queue.at(q));
		for (quint64 s : b.successors) {
			if (m_function.blocks.contains(s) && !layer.contains(s)) {
				layer.insert(s, layer.value(queue.at(q)) + 1);
				queue << s;
			}
		}
	}
	QMap<int, QList<quint64>> rows;
	for (auto it = m_function.blocks.cbegin(); it != m_function.blocks.cend(); ++it) {
		rows[layer.value(it.key(), 0)] << it.key();
	}
	// shortcut: layered layout without crossing reduction; fine for typical functions, a Sugiyama pass would untangle big switch statements.
	QHash<quint64, QRectF> boxes;
	const qreal gapX = 40, gapY = 60, pad = 8;
	qreal y = 0;
	for (auto r = rows.cbegin(); r != rows.cend(); ++r) {
		QList<QSizeF> sizes;
		qreal rowWidth = 0, rowHeight = 0;
		for (quint64 a : r.value()) {
			const Disasm::Block &b = m_function.blocks[a];
			qreal w = fm.horizontalAdvance(QStringLiteral("loc_%1").arg(a, 0, 16));
			for (const Disasm::Insn &i : b.insns) {
				w = qMax(w, fm.horizontalAdvance(QStringLiteral("%1 %2").arg(i.mnemonic, -7).arg(i.operands)));
			}
			const QSizeF size(qMin<qreal>(w, 600) + 2 * pad, (b.insns.size() + 1) * fm.lineSpacing() + 2 * pad);
			sizes << size;
			rowWidth += size.width() + gapX;
			rowHeight = qMax(rowHeight, size.height());
		}
		qreal x = -rowWidth / 2;
		for (int i = 0; i < r.value().size(); ++i) {
			boxes.insert(r.value().at(i), QRectF(QPointF(x, y), sizes.at(i)));
			x += sizes.at(i).width() + gapX;
		}
		y += rowHeight + gapY;
	}
	const QColor boxColor = theme.color(QStringLiteral("surfaceAlt"));
	const QColor border = theme.color(QStringLiteral("border"));
	const QColor text = theme.color(QStringLiteral("editorText"));
	const QColor taken = theme.color(QStringLiteral("success"));
	const QColor notTaken = theme.color(QStringLiteral("error"));
	const QColor plain = theme.color(QStringLiteral("accent"));
	for (auto it = boxes.cbegin(); it != boxes.cend(); ++it) {
		const Disasm::Block &b = m_function.blocks[it.key()];
		auto *rect = m_scene->addRect(it.value(), QPen(it.key() == m_function.address ? plain : border, 1.2), boxColor);
		rect->setZValue(1);
		QStringList lines { it.key() == m_function.address ? m_function.name : QStringLiteral("loc_%1").arg(it.key(), 0, 16) };
		for (const Disasm::Insn &i : b.insns) {
			QString op = i.operands;
			if (i.target && m_names.contains(i.target)) {
				op = m_names.value(i.target);
			}
			lines << QStringLiteral("%1 %2").arg(i.mnemonic, -7).arg(op);
		}
		auto *label = m_scene->addSimpleText(lines.join(QLatin1Char('\n')), font);
		label->setBrush(text);
		label->setPos(it.value().topLeft() + QPointF(pad, pad));
		label->setZValue(2);
		label->setToolTip(hex(it.key()));
		// Edges: green taken, red fall-through for conditionals; accent otherwise; up-going loops route around the side.
		for (int s = 0; s < b.successors.size(); ++s) {
			const QRectF to = boxes.value(b.successors.at(s));
			if (to.isNull()) {
				continue;
			}
			const QColor c = b.conditional ? (s == 0 ? taken : notTaken) : plain;
			const qreal side = to.center().x() < it.value().center().x() ? -12 : 12; // leave toward the target so edges don't cross
			const QPointF from(it.value().center().x() + (b.successors.size() > 1 ? side : 0), it.value().bottom());
			const QPointF end(to.center().x(), to.top());
			QPainterPath path(from);
			if (end.y() > from.y()) {
				path.cubicTo(from + QPointF(0, gapY / 2), end - QPointF(0, gapY / 2), end);
			} else {
				const qreal x = qMax(it.value().right(), to.right()) + 20;
				path.cubicTo(from + QPointF(0, 20), QPointF(x, from.y() + 20), QPointF(x, (from.y() + end.y()) / 2));
				path.cubicTo(QPointF(x, end.y() - 20), end - QPointF(0, 20), end);
			}
			auto *edge = m_scene->addPath(path, QPen(c, 1.5));
			edge->setZValue(0);
			QPolygonF arrow { end, end + QPointF(-4, -8), end + QPointF(4, -8) };
			m_scene->addPolygon(arrow, QPen(c), c)->setZValue(0);
		}
	}
	m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-40, -40, 40, 40));
	m_graphView->centerOn(boxes.value(m_function.address).center().x(), boxes.value(m_function.address).top());
}

void ReverseView::showPage(Page page)
{
	m_pages->setCurrentIndex(page);
	for (int i = 0; i < m_pageButtons.size(); ++i) {
		m_pageButtons.at(i)->setChecked(i == page);
	}
}

void ReverseView::showDecompiled()
{
	showPage(Decompiled);
	if (m_function.blocks.isEmpty() || (m_decompiledAddress == m_function.address && !m_decompiled->toPlainText().isEmpty())) {
		return;
	}
	const QString exe = Decompiler::executable();
	const QString language = Decompiler::languageId(m_arch, m_info.format);
	if (exe.isEmpty() || language.isEmpty()) {
		m_decompiled->setPlainText(tr("Decompiling isn't available in this build (ryte-decompile or its CPU specs are missing)."));
		return;
	}
	if (m_decompiler) {
		m_decompiler->disconnect(this);
		m_decompiler->kill();
		m_decompiler->deleteLater();
	}
	if (!m_tempDir) {
		m_tempDir = new QTemporaryDir;
	}
	const QString image = m_tempDir->filePath(QStringLiteral("image.xml"));
	QHash<quint64, QString> names = m_names;
	names.insert(m_function.address, m_function.name);
	if (m_imageLanguage != language || !m_names.contains(m_function.address)) {
		QFile f(image);
		if (!m_tempDir->isValid() || !f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(Decompiler::imageXml(language, m_info, m_data, names)) < 0) {
			m_decompiled->setPlainText(tr("Could not write the decompiler's input: %1").arg(f.errorString()));
			return;
		}
		// An unnamed function gets its own image, so the next one rewrites it.
		m_imageLanguage = m_names.contains(m_function.address) ? language : QString();
	}
	m_decompiled->setPlainText(tr("Decompiling %1…").arg(m_function.name));
	m_decompiledAddress = m_function.address;
	auto *process = new QProcess(this);
	m_decompiler = process;
	QStringList args;
	for (const QString &dir : Decompiler::specDirs()) {
		args << QStringLiteral("-s") << dir;
	}
	process->setProcessChannelMode(QProcess::MergedChannels);
	const quint64 address = m_function.address;
	connect(process, &QProcess::finished, this, [this, process, address] {
		bool ok = false;
		const QString text = Decompiler::parseOutput(QString::fromUtf8(process->readAll()), &ok);
		if (m_decompiler == process && address == m_function.address) {
			m_decompiled->setPlainText(ok ? text : tr("The decompiler couldn't decompile this function:\n\n%1").arg(text));
			if (!ok) {
				m_decompiledAddress = 0;
			}
		}
		if (m_decompiler == process) {
			m_decompiler = nullptr;
		}
		process->deleteLater();
	});
	connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart && m_decompiler == process) {
			m_decompiled->setPlainText(tr("Could not start ryte-decompile: %1").arg(process->errorString()));
			m_decompiledAddress = 0;
		}
	});
	// Big functions can take a while; a stuck one shouldn't run forever.
	QTimer::singleShot(120000, process, [process] { process->kill(); });
	process->start(exe, args);
	process->write(Decompiler::script(image, m_function.name));
	process->closeWriteChannel();
}
