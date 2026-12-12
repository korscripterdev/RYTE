#include "reverse/ReverseView.h"

#include "reverse/Emulator.h"

#include "core/Settings.h"
#include "debug/DapClient.h"
#include "reverse/BinaryView.h"
#include "reverse/Decompiler.h"
#include "reverse/Signatures.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QSaveFile>
#include <QScrollBar>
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
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProcess>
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
#include <QtConcurrent>

namespace {

constexpr int kAddressRole = Qt::UserRole;
constexpr int kSortRole = Qt::UserRole + 1;

enum Column { NameColumn, SegmentColumn, StartColumn, LengthColumn, BlocksColumn, AttributesColumn, ColumnCount };

// Numbers sort as numbers (addresses, lengths), names case-insensitively.
class FunctionItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;
	bool operator<(const QTreeWidgetItem &other) const override
	{
		const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
		const QVariant a = data(column, kSortRole);
		const QVariant b = other.data(column, kSortRole);
		if (a.isValid() && b.isValid()) {
			return a.toULongLong() < b.toULongLong();
		}
		return text(column).compare(other.text(column), Qt::CaseInsensitive) < 0;
	}
};

QString hex(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

// A string as an operand note: quoted, one line, not too long.
QString quoted(QString text)
{
	text.replace(QLatin1Char('\n'), QLatin1String("\\n")).replace(QLatin1Char('\r'), QLatin1String("\\r")).replace(QLatin1Char('\t'), QLatin1String("\\t"));
	return QLatin1Char('"') + (text.size() > 60 ? text.left(60) + QChar(0x2026) : text) + QLatin1Char('"');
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
	std::function<void(quint64)> activated; // double-click on an item whose data(0) is an address

protected:
	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		for (QGraphicsItem *item = itemAt(event->position().toPoint()); item; item = item->parentItem()) {
			if (item->data(0).isValid() && activated) {
				activated(item->data(0).toULongLong());
				return;
			}
		}
		QGraphicsView::mouseDoubleClickEvent(event);
	}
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
	setProperty("ryteStudio", QStringLiteral("hack")); // opens in Hackable Studio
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
	m_archBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_archBox->setMinimumWidth(110);
	row->addWidget(m_archBox);
	connect(m_archBox, &QComboBox::currentIndexChanged, this, [this] {
		m_arch = Disasm::Arch(m_archBox->currentData().toInt());
		saveDb(); // remembered for this file
		m_decompiledAddress = 0;
		showFunction(m_function.address, false);
		scanFunctions();
	});
	m_goTo = new QLineEdit(bar);
	m_goTo->setPlaceholderText(tr("Go to address or name (G)"));
	m_goTo->setClearButtonEnabled(true);
	m_goTo->setMaximumWidth(260);
	m_goTo->setMinimumWidth(150);
	row->addWidget(m_goTo);
	connect(m_goTo, &QLineEdit::returnPressed, this, [this] {
		const QString text = m_goTo->text().trimmed();
		bool ok = false;
		quint64 address = text.toULongLong(&ok, 16);
		if (!ok) {
			address = text.toULongLong(&ok, 0);
		}
		for (auto it = m_db.names.cbegin(); !ok && it != m_db.names.cend(); ++it) {
			if (it.value() == text) {
				address = it.key();
				ok = true;
			}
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
	const QStringList pages { tr("Disassembly"), tr("Graph"), tr("Calls"), tr("Decompile (F5)"), tr("Strings"), tr("Compare"), tr("Info") };
	for (int i = 0; i < pages.size(); ++i) {
		QToolButton *b = button(pages.at(i), QString(), QString());
		b->setCheckable(true);
		m_pageButtons << b;
		connect(b, &QToolButton::clicked, this, [this, i] { i == Decompiled ? showDecompiled() : showPage(Page(i)); });
	}
	row->addSpacing(12);
	QToolButton *types = button(tr("Types…"), QString(), tr("C structs, enums and typedefs the decompiler uses (Shift+F1)"));
	connect(types, &QToolButton::clicked, this, &ReverseView::editTypes);
	row->addStretch(1);
	QToolButton *run = button(tr("Run"), QStringLiteral("play"), tr("Run the file in the terminal"));
	connect(run, &QToolButton::clicked, this, [this] {
		const QFileInfo fi(m_path);
		emit runRequested(QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(fi.absoluteFilePath())), fi.absolutePath());
	});
	QToolButton *debug = button(tr("Debug"), QStringLiteral("bug"), tr("Run the file under the debugger here (F9); the arrow opens lldb or gdb in the terminal"));
	connect(debug, &QToolButton::clicked, this, &ReverseView::debugContinue);
	auto *debugMenu = new QMenu(debug);
	debug->setMenu(debugMenu);
	debug->setPopupMode(QToolButton::MenuButtonPopup);
	debugMenu->addAction(tr("Debug in the Terminal"), this, [this] {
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

	// Functions window | pages
	auto *split = new QSplitter(Qt::Horizontal, this);
	auto *left = new QWidget(split);
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(8, 2, 0, 6);
	lv->setSpacing(4);
	m_functionsTitle = new QLabel(tr("FUNCTIONS"), left);
	m_functionsTitle->setObjectName(QStringLiteral("PanelTitle"));
	m_filter = new QLineEdit(left);
	m_filter->setPlaceholderText(tr("Filter functions (name, address, segment)"));
	m_filter->setClearButtonEnabled(true);
	m_functions = new QTreeWidget(left);
	m_functions->setObjectName(QStringLiteral("Table")); // a row is selected as one, not cell by cell
	m_functions->setColumnCount(ColumnCount);
	m_functions->setHeaderLabels({ tr("Function name"), tr("Segment"), tr("Start"), tr("Length"), tr("Blocks"), tr("Attributes") });
	m_functions->headerItem()->setToolTip(AttributesColumn, tr("E entry · X exported · S symbol · F library · L leaf · T thunk · N no return · R loops"));
	m_functions->setRootIsDecorated(false);
	m_functions->setUniformRowHeights(true);
	m_functions->setAllColumnsShowFocus(true);
	m_functions->setSortingEnabled(true);
	m_functions->sortByColumn(StartColumn, Qt::AscendingOrder);
	m_functions->setFont(codeFont());
	m_functions->header()->setStretchLastSection(false);
	m_functions->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
	for (int c = SegmentColumn; c < ColumnCount; ++c) {
		m_functions->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
	}
	m_functions->header()->setSectionsMovable(false);
	lv->addWidget(m_functionsTitle);
	lv->addWidget(m_filter);
	lv->addWidget(m_functions, 1);
	connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int i = 0; i < m_functions->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_functions->topLevelItem(i);
			const bool match = text.isEmpty() || item->text(NameColumn).contains(text, Qt::CaseInsensitive)
				|| item->text(StartColumn).contains(text, Qt::CaseInsensitive) || item->text(SegmentColumn).contains(text, Qt::CaseInsensitive);
			item->setHidden(!match);
		}
	});
	// Like IDA: a click selects, a double-click (or Enter) goes to the function's code.
	connect(m_functions, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { showFunction(item->data(0, kAddressRole).toULongLong(), true); });
	connect(&m_scan, &QFutureWatcher<Analysis>::finished, this, [this] {
		if (m_scan.isCanceled()) {
			return;
		}
		const Analysis analysis = m_scan.result();
		int library = 0;
		for (const FunctionScanner::Function &f : analysis.scan.functions) {
			if (!m_names.contains(f.address) || (f.flags & FunctionScanner::Library)) {
				m_names.insert(f.address, f.name);
			}
			library += (f.flags & FunctionScanner::Library) ? 1 : 0;
		}
		m_scanned = analysis.scan.functions;
		m_xrefs = analysis.scan.xrefs;
		m_stringHits = analysis.strings;
		fillFunctionList(analysis.scan.functions);
		fillStrings();
		if (!m_function.blocks.isEmpty()) {
			showFunction(m_function.address, false); // the listing now names the new call targets
		}
		if (library) {
			m_status->setText(tr("%n library function(s) recognized by signatures", nullptr, library));
		}
	});

	auto *right = new QWidget(split);
	auto *rv = new QVBoxLayout(right);
	rv->setContentsMargins(0, 0, 0, 0);
	rv->setSpacing(0);
	m_pages = new QStackedWidget(right);
	m_listing = new QPlainTextEdit(m_pages);
	m_listing->setReadOnly(true);
	m_listing->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_listing->setFont(codeFont());
	m_listing->setToolTip(tr("Double-click a branch or call to follow it · X references · N rename · ; comment · Y prototype"));
	m_listing->viewport()->installEventFilter(this);
	m_listing->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_listing, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		m_listing->setTextCursor(m_listing->cursorForPosition(pos)); // act on the line clicked
		QMenu menu(this);
		menu.addAction(tr("Cross-References (X)"), this, &ReverseView::showXrefs);
		menu.addAction(tr("Rename (N)"), this, &ReverseView::renameHere);
		menu.addAction(tr("Comment (;)"), this, &ReverseView::commentHere);
		menu.addAction(tr("Function Prototype (Y)"), this, &ReverseView::setPrototype);
		menu.addSeparator();
		menu.addAction(tr("Patch Bytes…"), this, &ReverseView::patchBytes);
		menu.addAction(tr("Fill with NOPs"), this, &ReverseView::nopHere);
		menu.addAction(tr("Invert Condition"), this, &ReverseView::invertCondition);
		menu.addAction(tr("Revert Patch"), this, &ReverseView::revertPatch);
		menu.addAction(tr("Save Patched File…"), this, &ReverseView::savePatched);
		menu.exec(m_listing->viewport()->mapToGlobal(pos));
	});
	m_pages->addWidget(m_listing);
	m_scene = new QGraphicsScene(this);
	m_graphView = new GraphView(m_scene, m_pages);
	m_graphView->setDragMode(QGraphicsView::ScrollHandDrag);
	m_graphView->setRenderHint(QPainter::Antialiasing);
	m_graphView->setToolTip(tr("Drag to move, Ctrl+wheel to zoom"));
	static_cast<GraphView *>(m_graphView)->activated = [this](quint64 block) { goTo(block); };
	m_pages->addWidget(m_graphView);
	m_callScene = new QGraphicsScene(this);
	auto *calls = new GraphView(m_callScene, m_pages);
	calls->setDragMode(QGraphicsView::ScrollHandDrag);
	calls->setRenderHint(QPainter::Antialiasing);
	calls->setToolTip(tr("Callers on the left, what it calls on the right · double-click a function to go there"));
	calls->activated = [this](quint64 function) { showFunction(function, true); showPage(Calls); };
	m_callView = calls;
	m_pages->addWidget(m_callView);
	m_decompiled = new QPlainTextEdit(m_pages);
	m_decompiled->setReadOnly(true);
	m_decompiled->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_decompiled->setFont(codeFont());
	m_pages->addWidget(m_decompiled);
	auto *stringsPage = new QWidget(m_pages);
	auto *sv = new QVBoxLayout(stringsPage);
	sv->setContentsMargins(8, 6, 8, 0);
	sv->setSpacing(4);
	m_stringFilter = new QLineEdit(stringsPage);
	m_stringFilter->setPlaceholderText(tr("Filter strings"));
	m_stringFilter->setClearButtonEnabled(true);
	m_strings = new QTreeWidget(stringsPage);
	m_strings->setObjectName(QStringLiteral("Table"));
	m_strings->setHeaderLabels({ tr("Address"), tr("Length"), tr("Type"), tr("Xrefs"), tr("String") });
	m_strings->setToolTip(tr("Double-click to go to the code that uses a string · X lists every reference"));
	m_strings->setRootIsDecorated(false);
	m_strings->setUniformRowHeights(true);
	m_strings->setAllColumnsShowFocus(true);
	m_strings->setSortingEnabled(true);
	m_strings->sortByColumn(0, Qt::AscendingOrder);
	m_strings->setFont(codeFont());
	m_strings->header()->setStretchLastSection(true);
	sv->addWidget(m_stringFilter);
	sv->addWidget(m_strings, 1);
	connect(m_stringFilter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int i = 0; i < m_strings->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_strings->topLevelItem(i);
			item->setHidden(!text.isEmpty() && !item->text(4).contains(text, Qt::CaseInsensitive) && !item->text(0).contains(text, Qt::CaseInsensitive));
		}
	});
	connect(m_strings, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QList<FunctionScanner::Xref> refs = FunctionScanner::refsTo(m_xrefs, item->data(0, kAddressRole).toULongLong());
		if (refs.size() == 1) {
			goToIn(refs.first().function, refs.first().from);
		} else {
			showXrefs();
		}
	});
	m_pages->addWidget(stringsPage);
	m_pages->addWidget(buildComparePage());
	m_infoView = new BinaryView(path, m_pages);
	connect(m_infoView, &BinaryView::openHexRequested, this, &ReverseView::openHexRequested);
	m_pages->addWidget(m_infoView);
	m_status = new QLabel(right);
	m_status->setContentsMargins(8, 4, 8, 4);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	auto *pagesAndDebugger = new QSplitter(Qt::Vertical, right);
	pagesAndDebugger->addWidget(m_pages);
	m_debugPanel = buildDebugPanel();
	pagesAndDebugger->addWidget(m_debugPanel);
	pagesAndDebugger->setStretchFactor(0, 3);
	pagesAndDebugger->setStretchFactor(1, 2);
	rv->addWidget(pagesAndDebugger, 1);
	rv->addWidget(m_status);
	split->addWidget(left);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setSizes({ 560, 800 });
	layout->addWidget(split, 1);

	// The keys go through an event filter on the tab's views, not QShortcut: the app's own F5, F8 and
	// F9 would make a shortcut ambiguous, and then neither works. Text fields keep their keys.
	for (QWidget *w : findChildren<QWidget *>()) {
		if (!qobject_cast<QLineEdit *>(w) && !qobject_cast<QComboBox *>(w)) {
			w->installEventFilter(this);
		}
	}
	load();
}

ReverseView::~ReverseView()
{
	if (m_scanCancel) {
		*m_scanCancel = true;
	}
	m_scan.waitForFinished();
	if (m_compareCancel) {
		*m_compareCancel = true;
	}
	m_compare.waitForFinished();
	if (m_dap) {
		m_dap->stop(); // ends the program with its debugger
	}
	delete m_emu;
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
	QString note = loadDb();
	if (const QString patches = applyPatches(); !patches.isEmpty()) {
		note += (note.isEmpty() ? QString() : QStringLiteral(" · ")) + patches;
	}
	m_dataNames.clear();
	for (const BinaryFile::Symbol &s : std::as_const(m_info.imports)) {
		if (s.address) {
			m_dataNames.insert(s.address, s.name); // "call [printf]" instead of a bare slot address
		}
	}
	m_xrefs.clear();
	m_stringHits.clear();
	fillStrings();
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
	if (!note.isEmpty()) {
		m_status->setText(note);
	}
}

QByteArray ReverseView::read(quint64 address, int size) const
{
	return FunctionScanner::read(m_info, m_data, address, size);
}

QString ReverseView::nameAt(quint64 address) const
{
	const QString name = nameOf(address);
	return name.isEmpty() ? QStringLiteral("sub_%1").arg(address, 0, 16) : name;
}

QString ReverseView::nameOf(quint64 address) const
{
	QString name = m_db.names.value(address);
	if (name.isEmpty()) {
		name = m_names.value(address);
	}
	return name.isEmpty() ? m_dataNames.value(address) : name;
}

void ReverseView::listFunctions()
{
	m_names = FunctionScanner::seeds(m_info);
	// The named functions right away; sizes, attributes and sub_… functions when the scan ends.
	QList<FunctionScanner::Function> named;
	for (auto it = m_names.cbegin(); it != m_names.cend(); ++it) {
		FunctionScanner::Function f;
		f.address = it.key();
		f.name = it.value();
		f.flags = FunctionScanner::Named | (it.key() == m_info.entry ? quint32(FunctionScanner::Entry) : 0u);
		named << f;
	}
	fillFunctionList(named);
	scanFunctions();
}

void ReverseView::scanFunctions()
{
	if (m_scanCancel) {
		*m_scanCancel = true;
	}
	m_scan.cancel();
	if (!Disasm::available()) {
		return;
	}
	m_scanCancel = std::make_shared<std::atomic_bool>(false);
	QHash<quint64, QString> seeds = m_names;
	if (m_info.format.isEmpty() && seeds.isEmpty()) {
		seeds.insert(0, QStringLiteral("start")); // raw image: start at offset 0
	}
	const Disasm::Arch arch = m_arch;
	const BinaryFile::Info info = m_info;
	const QByteArray data = m_data;
	const std::shared_ptr<std::atomic_bool> cancel = m_scanCancel;
	FunctionScanner::Limits limits;
	limits.maxFunctions = qMax(100, Settings::intValue("reverse.maxFunctions"));
	m_functionsTitle->setText(tr("FUNCTIONS · %1 · analyzing…").arg(m_functions->topLevelItemCount()));
	const QList<Signatures::Signature> signatures = Signatures::loadFor(arch);
	m_scan.setFuture(QtConcurrent::run([arch, info, data, seeds, limits, cancel, signatures] {
		Analysis a { FunctionScanner::scan(arch, info, data, seeds, limits, cancel.get()), BinaryFile::strings(data) };
		const QHash<quint64, QString> library = Signatures::apply(signatures, info, data, a.scan.functions);
		for (FunctionScanner::Function &f : a.scan.functions) {
			if (library.contains(f.address)) {
				f.name = library.value(f.address);
				f.flags |= FunctionScanner::Library;
			}
		}
		return a;
	}));
}

void ReverseView::fillFunctionList(const QList<FunctionScanner::Function> &functions)
{
	const quint64 current = m_functions->currentItem() ? m_functions->currentItem()->data(0, kAddressRole).toULongLong() : m_function.address;
	m_functions->setSortingEnabled(false);
	m_functions->clear();
	QList<QTreeWidgetItem *> items;
	items.reserve(functions.size());
	const QColor muted = RYTE_THEME.theme().color(QStringLiteral("textMuted"));
	for (const FunctionScanner::Function &f : functions) {
		auto *item = new FunctionItem;
		const QString name = m_db.names.value(f.address, f.name);
		item->setText(NameColumn, name);
		item->setText(SegmentColumn, f.section);
		item->setText(StartColumn, QStringLiteral("%1").arg(f.address, 8, 16, QLatin1Char('0')));
		item->setText(LengthColumn, f.size ? QStringLiteral("%1").arg(f.size, 0, 16) : QString());
		item->setText(BlocksColumn, f.blocks ? QString::number(f.blocks) : QString());
		item->setText(AttributesColumn, FunctionScanner::flagLetters(f.flags));
		item->setData(0, kAddressRole, f.address);
		item->setData(StartColumn, kSortRole, f.address);
		item->setData(LengthColumn, kSortRole, f.size);
		item->setData(BlocksColumn, kSortRole, f.blocks);
		for (int c : { LengthColumn, BlocksColumn, StartColumn }) {
			item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
		}
		if ((f.flags & FunctionScanner::Discovered) && !(f.flags & FunctionScanner::Named) && !m_db.names.contains(f.address)) {
			item->setForeground(NameColumn, muted); // auto-named, like IDA's sub_ entries
		}
		QStringList tip { QStringLiteral("%1  0x%2").arg(name).arg(f.address, 0, 16) };
		if (f.size) {
			tip << tr("%1 bytes · %2 blocks · %3 instructions").arg(f.size).arg(f.blocks).arg(f.instructions);
			tip << tr("Calls %1 · called from %2 places").arg(f.calls).arg(f.callers);
		}
		tip += FunctionScanner::flagDescriptions(f.flags);
		item->setToolTip(NameColumn, tip.join(QLatin1Char('\n')));
		item->setToolTip(AttributesColumn, FunctionScanner::flagDescriptions(f.flags).join(QLatin1Char('\n')));
		items << item;
	}
	m_functions->addTopLevelItems(items);
	m_functions->setSortingEnabled(true);
	m_functionsTitle->setText(tr("FUNCTIONS · %1").arg(functions.size()));
	if (!m_filter->text().isEmpty()) {
		emit m_filter->textChanged(m_filter->text());
	}
	selectFunctionRow(current);
}

void ReverseView::selectFunctionRow(quint64 address)
{
	for (int i = 0; i < m_functions->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_functions->topLevelItem(i);
		if (item->data(0, kAddressRole).toULongLong() == address) {
			m_functions->setCurrentItem(item);
			m_functions->scrollToItem(item);
			return;
		}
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

bool ReverseView::handleKey(QKeyEvent *event)
{
	const QKeyCombination key = event->keyCombination();
	const Qt::KeyboardModifiers mods = key.keyboardModifiers() & ~Qt::KeypadModifier;
	const std::function<void()> action = [&]() -> std::function<void()> {
		switch (key.key()) {
		case Qt::Key_F5: return mods == Qt::NoModifier ? std::function<void()>([this] { showDecompiled(); }) : nullptr;
		case Qt::Key_G: return mods == Qt::NoModifier ? std::function<void()>([this] { m_goTo->setFocus(); m_goTo->selectAll(); }) : nullptr;
		case Qt::Key_Space: return mods == Qt::NoModifier ? std::function<void()>([this] { showPage(m_pages->currentIndex() == Graph ? Disassembly : Graph); }) : nullptr;
		case Qt::Key_X: return mods == Qt::NoModifier ? std::function<void()>([this] { showXrefs(); }) : nullptr;
		case Qt::Key_N: return mods == Qt::NoModifier ? std::function<void()>([this] { renameHere(); }) : nullptr;
		case Qt::Key_Semicolon: return mods == Qt::NoModifier ? std::function<void()>([this] { commentHere(); }) : nullptr;
		case Qt::Key_Y: return mods == Qt::NoModifier ? std::function<void()>([this] { setPrototype(); }) : nullptr;
		case Qt::Key_F1: return mods == Qt::ShiftModifier ? std::function<void()>([this] { editTypes(); }) : nullptr;
		case Qt::Key_Escape: return mods == Qt::NoModifier ? std::function<void()>([this] {
			if (!m_back.isEmpty()) {
				showFunction(m_back.takeLast(), false);
			}
		}) : nullptr;
		case Qt::Key_F2: return mods == Qt::NoModifier ? std::function<void()>([this] { toggleBreakpoint(); })
			   : mods == Qt::ControlModifier ? std::function<void()>([this] { debugStop(); }) : nullptr;
		case Qt::Key_F9: return mods == Qt::NoModifier ? std::function<void()>([this] { debugContinue(); })
			   : mods == Qt::ShiftModifier ? std::function<void()>([this] { emulateHere(); }) : nullptr;
		case Qt::Key_F7: return mods == Qt::NoModifier ? std::function<void()>([this] { debugStepInto(); })
			   : mods == Qt::ControlModifier ? std::function<void()>([this] { debugStepOut(); }) : nullptr;
		case Qt::Key_F8: return mods == Qt::NoModifier ? std::function<void()>([this] { debugStepOver(); }) : nullptr;
		default: return nullptr;
		}
	}();
	if (!action) {
		return false;
	}
	if (event->type() == QEvent::KeyPress) {
		action();
	}
	event->accept(); // on ShortcutOverride: the key comes here as a key press instead of going to the app's shortcuts
	return true;
}

bool ReverseView::eventFilter(QObject *watched, QEvent *event)
{
	if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) && handleKey(static_cast<QKeyEvent *>(event))) {
		return true;
	}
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
	m_lineRefs.clear();
	m_lineAddress.clear();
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
		m_lineAddress.insert(int(lines.size()), b.start);
		if (b.start == address) {
			QString header = QStringLiteral("; ── %1 ──").arg(m_function.name);
			if (const QString prototype = m_db.prototypes.value(address); !prototype.isEmpty()) {
				header += QStringLiteral("   ") + prototype;
			}
			if (const qsizetype refs = FunctionScanner::refsTo(m_xrefs, address).size()) {
				header += tr("   · references: %1 (X)").arg(refs);
			}
			lines << header;
		} else {
			const QString label = nameOf(b.start);
			lines << QStringLiteral("%1:").arg(label.isEmpty() ? QStringLiteral("loc_%1").arg(b.start, 0, 16) : label);
		}
		for (const Disasm::Insn &i : b.insns) {
			const int line = int(lines.size());
			QStringList notes;
			if (i.target) {
				if (const QString name = nameOf(i.target); !name.isEmpty()) {
					notes << name;
				}
				m_lineTargets.insert(line, i.target);
			}
			if (i.ref && !read(i.ref, 1).isEmpty()) { // only addresses inside the image
				m_lineRefs.insert(line, i.ref);
				if (const QString name = nameOf(i.ref); !name.isEmpty()) {
					notes << name;
				} else if (m_stringAt.contains(i.ref)) {
					notes << quoted(m_stringAt.value(i.ref));
				}
			}
			if (const QString comment = m_db.comments.value(i.address); !comment.isEmpty()) {
				notes << comment;
			}
			if (AnalysisDb::isPatched(m_db, i.address, i.size)) {
				notes << tr("patched");
			}
			if (m_db.breakpoints.contains(i.address)) {
				notes << tr("breakpoint");
			}
			m_lineAddress.insert(line, i.address);
			lines << QStringLiteral("%1  %2  %3 %4").arg(hex(i.address), -14).arg(i.bytes, -bytesWidth).arg(i.mnemonic, -8).arg(i.operands)
					+ (notes.isEmpty() ? QString() : QStringLiteral("    ; ") + notes.join(QStringLiteral(" · ")));
			++count;
		}
	}
	if (m_function.blocks.isEmpty()) {
		lines << tr("Nothing to disassemble at %1 (not in a code section?)").arg(hex(address));
	}
	m_listing->setPlainText(lines.join(QLatin1Char('\n')));
	markLines();
	m_status->setText(tr("%1 at %2 · %3 blocks, %4 instructions · %5").arg(m_function.name, hex(address)).arg(m_function.blocks.size()).arg(count).arg(Disasm::archName(m_arch))
		+ (m_function.truncated ? tr(" · stopped at the instruction limit") : QString()));
	selectFunctionRow(address);
	m_decompiled->clear();
	drawGraph();
	drawCalls();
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
		const QString blockName = nameOf(it.key());
		QStringList lines { it.key() == m_function.address ? m_function.name : blockName.isEmpty() ? QStringLiteral("loc_%1").arg(it.key(), 0, 16) : blockName };
		for (const Disasm::Insn &i : b.insns) {
			QString op = i.operands;
			if (i.target && !nameOf(i.target).isEmpty()) {
				op = nameOf(i.target);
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

void ReverseView::drawCalls()
{
	m_callScene->clear();
	if (m_function.blocks.isEmpty()) {
		return;
	}
	QList<quint64> callers;
	for (const FunctionScanner::Xref &x : FunctionScanner::refsTo(m_xrefs, m_function.address)) {
		if (x.kind == FunctionScanner::Xref::Call && !callers.contains(x.function)) {
			callers << x.function;
		}
	}
	QList<quint64> callees;
	for (quint64 c : std::as_const(m_function.calls)) {
		if (!callees.contains(c)) {
			callees << c;
		}
	}
	const Theme &theme = RYTE_THEME.theme();
	const QFont font = codeFont();
	const QFontMetricsF fm(font);
	const QColor box = theme.color(QStringLiteral("surfaceAlt"));
	const QColor border = theme.color(QStringLiteral("border"));
	const QColor text = theme.color(QStringLiteral("editorText"));
	const QColor accent = theme.color(QStringLiteral("accent"));
	const qreal pad = 8, gapY = 14, column = 250;
	const qreal height = 2 * fm.lineSpacing() + 2 * pad;
	constexpr int kMaxShown = 200; // a function everything calls (a logger) would bury the rest
	const auto node = [&](quint64 address, QPointF center, bool current) {
		const QString name = nameAt(address);
		const qreal width = qMin<qreal>(column - 60, qMax(fm.horizontalAdvance(name), fm.horizontalAdvance(hex(address))) + 2 * pad);
		const QRectF rect(center - QPointF(width / 2, height / 2), QSizeF(width, height));
		auto *item = m_callScene->addRect(rect, QPen(current ? accent : border, current ? 2 : 1.2), box);
		item->setData(0, address);
		item->setToolTip(QStringLiteral("%1  %2").arg(name, hex(address)));
		auto *label = new QGraphicsSimpleTextItem(fm.elidedText(name, Qt::ElideRight, width - 2 * pad) + QLatin1Char('\n') + hex(address), item);
		label->setFont(font);
		label->setBrush(text);
		label->setPos(rect.topLeft() + QPointF(pad, pad));
		return rect;
	};
	const auto edge = [&](QPointF from, QPointF to) {
		QPainterPath path(from);
		path.cubicTo(from + QPointF(40, 0), to - QPointF(40, 0), to);
		m_callScene->addPath(path, QPen(accent, 1.2))->setZValue(-1);
		m_callScene->addPolygon(QPolygonF { to, to + QPointF(-8, -4), to + QPointF(-8, 4) }, QPen(accent), accent)->setZValue(-1);
	};
	const auto columnOf = [&](const QList<quint64> &list, qreal x, bool left, const QRectF &middle) {
		const qsizetype shown = qMin<qsizetype>(list.size(), kMaxShown);
		qreal y = -(shown * (height + gapY)) / 2 + height / 2;
		for (qsizetype i = 0; i < shown; ++i, y += height + gapY) {
			const QRectF r = node(list.at(i), QPointF(x, y), false);
			left ? edge(QPointF(r.right(), r.center().y()), QPointF(middle.left(), middle.center().y()))
				 : edge(QPointF(middle.right(), middle.center().y()), QPointF(r.left(), r.center().y()));
		}
		if (list.size() > shown) {
			m_callScene->addSimpleText(tr("… %n more", nullptr, int(list.size() - shown)), font)->setPos(x - column / 4, y);
		}
	};
	const QRectF middle = node(m_function.address, QPointF(0, 0), true);
	columnOf(callers, -column, true, middle);
	columnOf(callees, column, false, middle);
	const qreal top = m_callScene->itemsBoundingRect().top() - fm.lineSpacing() - 12;
	const auto heading = [&](const QString &title, qreal x) {
		auto *t = m_callScene->addSimpleText(title, font);
		t->setBrush(theme.color(QStringLiteral("textMuted")));
		t->setPos(x - t->boundingRect().width() / 2, top);
	};
	heading(callers.isEmpty() ? tr("No callers found") : tr("Called by %1").arg(callers.size()), -column);
	heading(callees.isEmpty() ? tr("Calls nothing") : tr("Calls %1").arg(callees.size()), column);
	m_callScene->setSceneRect(m_callScene->itemsBoundingRect().adjusted(-20, -20, 20, 20));
	m_callView->centerOn(m_callScene->sceneRect().center().x(), 0);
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
	// Functions only: a data label in the image would make the decompiler see a function there.
	QHash<quint64, QString> names = m_names;
	for (auto it = m_db.names.cbegin(); it != m_db.names.cend(); ++it) {
		if (names.contains(it.key())) {
			names.insert(it.key(), it.value());
		}
	}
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
	const int pointerBytes = m_info.bits ? m_info.bits / 8 : 8;
	const int longBytes = m_info.format == QLatin1String("PE") ? 4 : pointerBytes; // Windows keeps long at 32 bits
	QStringList declarations;
	for (const QString &d : Decompiler::declarations(m_db.types)) {
		declarations << Decompiler::ghidraTypes(d, longBytes, pointerBytes);
	}
	if (const QString prototype = m_db.prototypes.value(m_function.address); !prototype.isEmpty()) {
		declarations << Decompiler::prototypeDeclaration(Decompiler::ghidraTypes(prototype, longBytes, pointerBytes), m_function.name);
	}
	process->write(Decompiler::script(image, m_function.name, declarations));
	process->closeWriteChannel();
}

// ---------------------------------------------------------------- analysis database

QString ReverseView::loadDb()
{
	m_sha256 = AnalysisDb::hashOf(m_data);
	QString error;
	m_db = AnalysisDb::load(m_path, m_sha256, &m_dbPath, &error);
	m_dbBroken = !error.isEmpty();
	if (m_dbBroken) {
		return tr("%1. Names and comments made now won't be saved, so the file is left as it is.").arg(error);
	}
	if (!m_db.sha256.isEmpty() && m_db.sha256 != m_sha256) {
		return tr("The file changed since its analysis database was saved; names and comments may point at the wrong places.");
	}
	return QString();
}

void ReverseView::saveDb()
{
	if (m_dbBroken) {
		m_status->setText(tr("Not saved: %1 couldn't be read, so it is left as it is").arg(QDir::toNativeSeparators(m_dbPath)));
		return;
	}
	m_db.arch = Disasm::archName(m_arch); // the open dialog picks it next time
	m_db.sha256 = m_sha256;
	QString error;
	if (!AnalysisDb::save(m_db, m_path, &m_dbPath, &error)) {
		m_status->setText(tr("Could not save the analysis database: %1").arg(error));
	}
}

void ReverseView::edited(bool names)
{
	m_decompiledAddress = 0; // the C is out of date
	if (names) {
		m_imageLanguage.clear(); // the decompiler's image carries the names
		for (int i = 0; i < m_functions->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_functions->topLevelItem(i);
			item->setText(NameColumn, nameAt(item->data(0, kAddressRole).toULongLong()));
		}
	}
	const int line = m_listing->textCursor().blockNumber();
	const int scroll = m_listing->verticalScrollBar()->value();
	showFunction(m_function.address, false);
	m_listing->setTextCursor(QTextCursor(m_listing->document()->findBlockByNumber(line)));
	m_listing->verticalScrollBar()->setValue(scroll);
	saveDb(); // after the redraw, so an error stays in the status bar
}

quint64 ReverseView::here() const
{
	const QWidget *focus = focusWidget();
	if (focus == m_functions && m_functions->currentItem()) {
		return m_functions->currentItem()->data(0, kAddressRole).toULongLong();
	}
	if (focus == m_strings && m_strings->currentItem()) {
		return m_strings->currentItem()->data(0, kAddressRole).toULongLong();
	}
	if (m_pages->currentIndex() == Disassembly) {
		const QTextBlock block = m_listing->textCursor().block();
		const int line = block.blockNumber();
		if (m_lineRefs.contains(line)) {
			return m_lineRefs.value(line);
		}
		if (m_lineTargets.contains(line)) {
			return m_lineTargets.value(line);
		}
		if (m_lineAddress.contains(line) && !block.text().startsWith(QLatin1String("0x"))) {
			return m_lineAddress.value(line); // a loc_ label
		}
	}
	return m_function.address;
}

quint64 ReverseView::lineAddress() const
{
	if (m_pages->currentIndex() == Disassembly && focusWidget() != m_functions) {
		return m_lineAddress.value(m_listing->textCursor().blockNumber(), m_function.address);
	}
	return m_function.address;
}

void ReverseView::goToIn(quint64 function, quint64 address)
{
	if (function != m_function.address) {
		showFunction(function, true);
	}
	goTo(address);
}

void ReverseView::fillStrings()
{
	m_strings->setSortingEnabled(false);
	m_strings->clear();
	m_stringAt.clear();
	QList<QTreeWidgetItem *> items;
	for (const BinaryFile::StringHit &hit : std::as_const(m_stringHits)) {
		const qint64 address = BinaryFile::addressOf(m_info, hit.offset);
		if (address < 0) {
			continue; // in the headers or debug info, which no code refers to
		}
		m_stringAt.insert(quint64(address), hit.text);
		const qsizetype refs = FunctionScanner::refsTo(m_xrefs, quint64(address)).size();
		auto *item = new FunctionItem;
		item->setText(0, QStringLiteral("%1").arg(address, 8, 16, QLatin1Char('0')));
		item->setText(1, QString::number(hit.text.size()));
		item->setText(2, hit.wide ? QStringLiteral("UTF-16") : QStringLiteral("ASCII"));
		item->setText(3, refs ? QString::number(refs) : QString());
		item->setText(4, hit.text);
		item->setData(0, kAddressRole, address);
		item->setData(0, kSortRole, address);
		item->setData(1, kSortRole, hit.text.size());
		item->setData(3, kSortRole, refs);
		items << item;
	}
	m_strings->addTopLevelItems(items);
	m_strings->setSortingEnabled(true);
	m_pageButtons.at(Strings)->setText(items.isEmpty() ? tr("Strings") : tr("Strings · %1").arg(items.size()));
	if (!m_stringFilter->text().isEmpty()) {
		emit m_stringFilter->textChanged(m_stringFilter->text());
	}
}

void ReverseView::renameHere()
{
	const quint64 address = here();
	bool ok = false;
	QString name = QInputDialog::getText(this, tr("Rename"), tr("Name for %1 (empty for the default):").arg(hex(address)), QLineEdit::Normal, nameOf(address), &ok);
	if (!ok) {
		return;
	}
	name = name.simplified().replace(QLatin1Char(' '), QLatin1Char('_'));
	// Unique, because Go to and the decompiler find functions by name.
	for (const QHash<quint64, QString> *map : { &m_db.names, &m_names, &m_dataNames }) {
		for (auto it = map->cbegin(); !name.isEmpty() && it != map->cend(); ++it) {
			if (it.value() == name && it.key() != address && nameOf(it.key()) == name) {
				m_status->setText(tr("%1 already names %2").arg(name, hex(it.key())));
				return;
			}
		}
	}
	if (name.isEmpty()) {
		m_db.names.remove(address);
	} else {
		m_db.names.insert(address, name);
	}
	edited(true);
}

void ReverseView::commentHere()
{
	const quint64 address = lineAddress();
	bool ok = false;
	const QString text = QInputDialog::getText(this, tr("Comment"), tr("Comment at %1:").arg(hex(address)), QLineEdit::Normal, m_db.comments.value(address), &ok);
	if (!ok) {
		return;
	}
	if (text.simplified().isEmpty()) {
		m_db.comments.remove(address);
	} else {
		m_db.comments.insert(address, text.simplified());
	}
	edited(false);
}

void ReverseView::setPrototype()
{
	const quint64 address = focusWidget() == m_functions && m_functions->currentItem() ? m_functions->currentItem()->data(0, kAddressRole).toULongLong() : m_function.address;
	QString prototype = m_db.prototypes.value(address);
	if (prototype.isEmpty() && m_decompiledAddress == address) {
		// Start from the decompiler's own signature, the first line of its C.
		for (const QString &line : m_decompiled->toPlainText().split(QLatin1Char('\n'))) {
			if (line.contains(QLatin1Char('(')) && !line.startsWith(QLatin1String("//"))) {
				prototype = line.trimmed();
				break;
			}
		}
	}
	bool ok = false;
	prototype = QInputDialog::getText(this, tr("Function prototype"),
		tr("C prototype of %1, for example: int %1(const char *path, int flags)\nEmpty lets the decompiler guess.").arg(nameAt(address)), QLineEdit::Normal, prototype, &ok)
					.simplified();
	if (!ok) {
		return;
	}
	if (!prototype.isEmpty() && Decompiler::prototypeDeclaration(prototype, QStringLiteral("f")).isEmpty()) {
		m_status->setText(tr("Not a prototype: %1").arg(prototype));
		return;
	}
	if (prototype.isEmpty()) {
		m_db.prototypes.remove(address);
	} else {
		m_db.prototypes.insert(address, prototype);
	}
	edited(false);
}

void ReverseView::editTypes()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Types"));
	auto *layout = new QVBoxLayout(&dialog);
	auto *label = new QLabel(tr("C structs, enums and typedefs for the decompiler. Use them in function prototypes (Y)."), &dialog);
	label->setWordWrap(true);
	auto *edit = new QPlainTextEdit(&dialog);
	edit->setFont(codeFont());
	edit->setPlainText(m_db.types);
	edit->setPlaceholderText(QStringLiteral("struct point {\n    int x;\n    int y;\n};\ntypedef struct point point_t;"));
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addWidget(label);
	layout->addWidget(edit, 1);
	layout->addWidget(buttons);
	dialog.resize(560, 420);
	if (dialog.exec() != QDialog::Accepted || edit->toPlainText() == m_db.types) {
		return;
	}
	m_db.types = edit->toPlainText();
	edited(false);
}

void ReverseView::showXrefs()
{
	const quint64 address = here();
	const QString name = nameOf(address).isEmpty() ? hex(address) : nameOf(address);
	const QList<FunctionScanner::Xref> refs = FunctionScanner::refsTo(m_xrefs, address);
	if (refs.isEmpty()) {
		m_status->setText(m_scan.isRunning() ? tr("Still analyzing; references are ready when the function list is") : tr("Nothing found refers to %1").arg(name));
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("References to %1").arg(name));
	auto *layout = new QVBoxLayout(&dialog);
	auto *list = new QTreeWidget(&dialog);
	list->setObjectName(QStringLiteral("Table"));
	list->setHeaderLabels({ tr("Type"), tr("Address"), tr("Function"), tr("Instruction") });
	list->setRootIsDecorated(false);
	list->setAllColumnsShowFocus(true);
	list->setFont(codeFont());
	const QStringList kinds { tr("call"), tr("jump"), tr("data") };
	for (const FunctionScanner::Xref &x : refs) {
		const QList<Disasm::Insn> insn = Disasm::disassemble(m_arch, read(x.from, 16), x.from, 1);
		auto *item = new QTreeWidgetItem(list);
		item->setText(0, kinds.value(x.kind));
		item->setText(1, hex(x.from));
		item->setText(2, x.from == x.function ? nameAt(x.function) : QStringLiteral("%1+%2").arg(nameAt(x.function)).arg(x.from - x.function, 0, 16));
		item->setText(3, insn.isEmpty() ? QString() : QStringLiteral("%1 %2").arg(insn.first().mnemonic, insn.first().operands));
		item->setData(0, kAddressRole, x.from);
		item->setData(1, kAddressRole, x.function);
	}
	for (int c = 0; c < 3; ++c) {
		list->resizeColumnToContents(c);
	}
	list->setCurrentItem(list->topLevelItem(0));
	connect(list, &QTreeWidget::itemActivated, &dialog, [&](QTreeWidgetItem *item) {
		dialog.accept();
		goToIn(item->data(1, kAddressRole).toULongLong(), item->data(0, kAddressRole).toULongLong());
	});
	layout->addWidget(new QLabel(tr("References: %1 · Enter or double-click goes there").arg(refs.size()), &dialog));
	layout->addWidget(list, 1);
	dialog.resize(720, 360);
	dialog.exec();
}

void ReverseView::makeSignatures()
{
	if (m_scan.isRunning() || m_scanned.isEmpty()) {
		m_status->setText(tr("Still analyzing; signatures can be made when the function list is ready"));
		return;
	}
	Signatures::File file;
	file.arch = Disasm::archName(m_arch);
	file.source = QFileInfo(m_path).fileName();
	file.functions = Signatures::makeAll(m_arch, m_info, m_data, m_scanned);
	if (file.functions.isEmpty()) {
		m_status->setText(tr("No signatures made: this binary has no named functions long enough to recognize (stripped?)"));
		return;
	}
	const QString path = Signatures::folder() + QLatin1Char('/') + QFileInfo(m_path).fileName() + QLatin1Char('-') + file.arch + QStringLiteral(".rytesig");
	QDir().mkpath(Signatures::folder());
	QSaveFile f(path);
	const QByteArray json = Signatures::toJson(file);
	if (!f.open(QIODevice::WriteOnly) || f.write(json) != json.size() || !f.commit()) {
		m_status->setText(tr("Could not save signatures to %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return;
	}
	m_status->setText(tr("Saved %n signature(s) to %1; %2 binaries opened from now on are matched against them", nullptr, int(file.functions.size()))
						  .arg(QDir::toNativeSeparators(path), file.arch));
}
