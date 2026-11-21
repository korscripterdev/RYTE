#include "office/sheet/SheetEditor.h"
#include "office/sheet/SheetEditorParts.h"

#include "office/common/EditorKit.h"

#include <QApplication>
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QScrollBar>
#include <QTabBar>
#include <QTableView>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <climits>
#include <cmath>

using namespace Sheets;
using namespace SheetParts;

// ---- Model ------------------------------------------------------------------------------------

// ---- Chart ------------------------------------------------------------------------------------

// ---- Editor -----------------------------------------------------------------------------------

bool SheetEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("xlsx"), QStringLiteral("xlsm"), QStringLiteral("xls") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

bool SheetEditor::createEmpty(const QString &path, QString *error)
{
	return Sheets::save(path, makeNew(), error);
}

SheetEditor::SheetEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_wb = makeNew();
	m_undo->setUndoLimit(200);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_model = new SheetModel(&m_wb, this);
	m_model->onEdit = [this](int r, int c, const QString &input) { setInput(r, c, input); };
	buildToolbar();

	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	auto *bar = new QWidget(this);
	auto *bl = new QHBoxLayout(bar);
	bl->setContentsMargins(6, 4, 6, 4);
	m_nameBox = new QLineEdit(bar);
	m_nameBox->setFixedWidth(90);
	m_nameBox->setToolTip(tr("Cell or range: type B7 or A1:C9 and press Enter"));
	auto *fx = new QToolButton(bar);
	fx->setText(QStringLiteral("fx"));
	fx->setAutoRaise(true);
	fx->setPopupMode(QToolButton::InstantPopup);
	fx->setToolTip(tr("Insert a function"));
	auto *fxMenu = new QMenu(fx);
	fx->setMenu(fxMenu);
	connect(fxMenu, &QMenu::aboutToShow, this, [this, fxMenu] {
		fxMenu->clear();
		// Grouped by first letter so the menu stays short.
		QMap<QChar, QMenu *> groups;
		for (const QString &name : functionNames()) {
			QMenu *&g = groups[name.at(0)];
			if (!g) {
				g = fxMenu->addMenu(QString(name.at(0)));
			}
			g->addAction(name, this, [this, name] {
				if (!m_formula->text().startsWith(QLatin1Char('='))) {
					m_formula->setText(QStringLiteral("="));
				}
				m_formula->insert(name + QStringLiteral("()"));
				m_formula->cursorBackward(false);
				m_formula->setFocus();
			});
		}
	});
	m_formula = new QLineEdit(bar);
	m_formula->setPlaceholderText(tr("Value or formula (=SUM(A1:A9))"));
	bl->addWidget(m_nameBox);
	bl->addWidget(fx);
	bl->addWidget(m_formula, 1);
	layout->addWidget(bar);

	m_view = new QTableView(this);
	m_view->setModel(m_model);
	m_view->setItemDelegate(new SheetDelegate(m_view));
	m_view->horizontalHeader()->setDefaultSectionSize(90);
	m_view->verticalHeader()->setDefaultSectionSize(24);
	m_view->verticalHeader()->setMinimumWidth(44);
	m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
	m_view->setSelectionMode(QAbstractItemView::ContiguousSelection);
	m_view->setGridStyle(Qt::SolidLine);
	m_view->setWordWrap(true);
	m_view->setContextMenuPolicy(Qt::CustomContextMenu);
	m_view->setStyleSheet(QStringLiteral("QTableView { background: white; color: #1f1f1f; gridline-color: #e1e1e1; selection-background-color: rgba(33,115,70,60); selection-color: #1f1f1f; }"));
	layout->addWidget(m_view, 1);

	auto *bottom = new QWidget(this);
	auto *bot = new QHBoxLayout(bottom);
	bot->setContentsMargins(4, 0, 8, 0);
	auto *addSheet = new QToolButton(bottom);
	addSheet->setText(QStringLiteral("+"));
	addSheet->setAutoRaise(true);
	addSheet->setToolTip(tr("New sheet"));
	m_tabs = new QTabBar(bottom);
	m_tabs->setDrawBase(false);
	m_tabs->setExpanding(false);
	m_tabs->setMovable(true);
	m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
	m_status = new QLabel(bottom);
	m_status->setObjectName(QStringLiteral("Muted"));
	bot->addWidget(addSheet);
	bot->addWidget(m_tabs, 1);
	bot->addWidget(m_status);
	layout->addWidget(bottom);

	connect(addSheet, &QToolButton::clicked, this, [this] {
		edit(tr("New Sheet"), [](Workbook &wb) {
			Sheet s;
			int n = int(wb.sheets.size()) + 1;
			while (wb.sheetIndex(QStringLiteral("Sheet%1").arg(n)) >= 0) ++n;
			s.name = QStringLiteral("Sheet%1").arg(n);
			wb.sheets << s;
			wb.active = int(wb.sheets.size()) - 1;
		});
		refresh(true);
	});
	connect(m_tabs, &QTabBar::currentChanged, this, [this](int i) {
		if (!m_updating && i >= 0) {
			setSheet(i);
		}
	});
	connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
		if (m_updating) {
			return;
		}
		edit(tr("Move Sheet"), [from, to](Workbook &wb) {
			wb.sheets.move(from, to);
			wb.active = to;
		});
	});
	connect(m_tabs, &QTabBar::tabBarDoubleClicked, this, [this](int i) {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Rename Sheet"), tr("Name"), QLineEdit::Normal, m_wb.sheets.value(i).name, &ok).trimmed().left(31);
		if (!ok || name.isEmpty() || (m_wb.sheetIndex(name) >= 0 && m_wb.sheetIndex(name) != i)) {
			return;
		}
		const QString old = m_wb.sheets[i].name;
		edit(tr("Rename Sheet"), [i, name, old](Workbook &wb) {
			wb.sheets[i].name = name;
			// Formulas that name the sheet follow it.
			for (Sheet &s : wb.sheets) {
				for (Cell &c : s.cells) {
					if (c.isFormula() && c.input.contains(old, Qt::CaseInsensitive)) {
						c.input.replace(QLatin1Char('\'') + old + QStringLiteral("'!"), QLatin1Char('\'') + name + QStringLiteral("'!"), Qt::CaseInsensitive);
						c.input.replace(old + QLatin1Char('!'), (name.contains(QLatin1Char(' ')) ? QLatin1Char('\'') + name + QLatin1Char('\'') : name) + QLatin1Char('!'), Qt::CaseInsensitive);
					}
				}
			}
		});
		refresh(true);
	});
	connect(m_tabs, &QTabBar::customContextMenuRequested, this, [this](const QPoint &pt) {
		const int i = m_tabs->tabAt(pt);
		if (i < 0) {
			return;
		}
		QMenu menu(this);
		menu.addAction(tr("Rename…"), this, [this, i] { emit m_tabs->tabBarDoubleClicked(i); });
		menu.addAction(tr("Duplicate"), this, [this, i] {
			edit(tr("Duplicate Sheet"), [i](Workbook &wb) {
				Sheet copy = wb.sheets[i];
				int n = 2;
				while (wb.sheetIndex(QStringLiteral("%1 (%2)").arg(copy.name).arg(n)) >= 0) ++n;
				copy.name = QStringLiteral("%1 (%2)").arg(copy.name).arg(n).left(31);
				wb.sheets.insert(i + 1, copy);
				wb.active = i + 1;
			});
			refresh(true);
		});
		QAction *del = menu.addAction(tr("Delete"), this, [this, i] {
			edit(tr("Delete Sheet"), [i](Workbook &wb) {
				wb.sheets.removeAt(i);
				wb.active = qBound(0, wb.active, int(wb.sheets.size()) - 1);
			});
			refresh(true);
		});
		del->setEnabled(m_wb.sheets.size() > 1);
		menu.exec(m_tabs->mapToGlobal(pt));
	});

	connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] { updateFormulaBar(); });
	connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { updateStatus(); });
	connect(m_formula, &QLineEdit::returnPressed, this, [this] {
		commitFormulaBar();
		const QModelIndex cur = m_view->currentIndex();
		m_view->setCurrentIndex(m_model->index(qMin(cur.row() + 1, m_model->rowCount() - 1), cur.column()));
		m_view->setFocus();
	});
	connect(m_nameBox, &QLineEdit::returnPressed, this, [this] {
		QRect r;
		if (!parseRange(m_nameBox->text().remove(QLatin1Char('$')), &r)) {
			updateFormulaBar();
			return;
		}
		m_model->grow(r.bottom() + 20, r.right() + 4);
		m_view->setCurrentIndex(m_model->index(r.top(), r.left()));
		m_view->selectionModel()->select(QItemSelection(m_model->index(r.top(), r.left()), m_model->index(r.bottom(), r.right())), QItemSelectionModel::ClearAndSelect);
		m_view->setFocus();
	});
	connect(m_view->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
		if (v > m_view->verticalScrollBar()->maximum() - 20) {
			m_model->grow(m_model->rowCount() + 200, 0);
		}
	});
	connect(m_view->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
		if (v > m_view->horizontalScrollBar()->maximum() - 3) {
			m_model->grow(0, m_model->columnCount() + 10);
		}
	});
	connect(m_view->horizontalHeader(), &QHeaderView::sectionResized, this, [this](int col, int, int size) {
		if (m_updating) {
			return;
		}
		m_wb.sheets[m_wb.active].colWidths.insert(col, size);
		m_modified = true;
		emit modificationChanged(true);
	});
	connect(m_view, &QTableView::customContextMenuRequested, this, [this](const QPoint &pt) {
		QMenu menu(this);
		menu.addAction(tr("Cut"), this, [this] { copy(true); });
		menu.addAction(tr("Copy"), this, [this] { copy(false); });
		menu.addAction(tr("Paste"), this, [this] { paste(); });
		menu.addSeparator();
		menu.addAction(tr("Insert Row"), this, [this] { insertRows(true, false); });
		menu.addAction(tr("Insert Column"), this, [this] { insertRows(false, false); });
		menu.addAction(tr("Delete Row"), this, [this] { insertRows(true, true); });
		menu.addAction(tr("Delete Column"), this, [this] { insertRows(false, true); });
		menu.addSeparator();
		menu.addAction(tr("Clear Contents"), this, [this] {
			const QRect r = selectedRange();
			edit(tr("Clear"), [r](Workbook &wb) {
				for (int row = r.top(); row <= r.bottom(); ++row)
					for (int c = r.left(); c <= r.right(); ++c) wb.sheets[wb.active].cells.remove(key(row, c));
			});
		});
		menu.exec(m_view->viewport()->mapToGlobal(pt));
	});

	// Keys.
	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence::Copy, [this] { copy(false); });
	shortcut(QKeySequence::Cut, [this] { copy(true); });
	shortcut(QKeySequence::Paste, [this] { paste(); });
	shortcut(QKeySequence::Undo, [this] { m_undo->undo(); });
	shortcut(QKeySequence::Redo, [this] { m_undo->redo(); });
	shortcut(QKeySequence::Find, [this] { findReplace(); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+D")), [this] { fill(true); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+R")), [this] { fill(false); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+B")), [this] { styleSelection([](Style &s) { s.bold = !s.bold; }); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+I")), [this] { styleSelection([](Style &s) { s.italic = !s.italic; }); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+U")), [this] { styleSelection([](Style &s) { s.underline = !s.underline; }); });
	shortcut(QKeySequence(QStringLiteral("Alt+=")), [this] { autoSum(QStringLiteral("SUM")); });
	shortcut(QKeySequence(Qt::Key_Delete), [this] {
		if (QApplication::focusWidget() != m_view) {
			return; // typing in a cell or the formula bar
		}
		const QRect r = selectedRange();
		edit(tr("Clear"), [r](Workbook &wb) {
			for (int row = r.top(); row <= r.bottom(); ++row)
				for (int c = r.left(); c <= r.right(); ++c) {
					auto it = wb.sheets[wb.active].cells.find(key(row, c));
					if (it != wb.sheets[wb.active].cells.end()) {
						if (it->style) { it->input.clear(); it->value = Value(); } else wb.sheets[wb.active].cells.erase(it);
					}
				}
		});
	});
	reload();
}

QString SheetEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool SheetEditor::isModified() const
{
	return m_modified;
}

void SheetEditor::reload()
{
	QStringList warnings;
	QString error;
	Workbook wb;
	if (!QFileInfo::exists(m_path)) {
		wb = makeNew();
		m_nativeSave = true;
	} else if (!Sheets::open(m_path, &wb, &warnings, &m_nativeSave, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
		wb = makeNew();
	}
	if (!m_nativeSave && error.isEmpty()) {
		warnings.prepend(tr("RYTE cannot write .%1 files: saving asks for a new file (XLSX keeps the most).").arg(QFileInfo(m_path).suffix().toLower()));
	}
	if (error.isEmpty()) {
		m_notice->setText(warnings.join(QStringLiteral(" · ")));
		m_notice->setVisible(!warnings.isEmpty());
	}
	m_wb = wb;
	m_wb.active = qBound(0, m_wb.active, int(m_wb.sheets.size()) - 1);
	m_undo->clear();
	m_modified = false;
	refresh(true);
	m_view->setCurrentIndex(m_model->index(0, 0));
	emit modificationChanged(false);
}

void SheetEditor::recalculateNow()
{
	Sheets::recalculate(m_wb);
	refresh(false);
}

void SheetEditor::refresh(bool structure)
{
	m_updating = true;
	if (structure) {
		while (m_tabs->count()) {
			m_tabs->removeTab(0);
		}
		for (const Sheet &s : m_wb.sheets) {
			m_tabs->addTab(s.name);
		}
		m_tabs->setCurrentIndex(m_wb.active);
		const QModelIndex cur = m_view->currentIndex();
		m_model->fitToSheet();
		applyViewState();
		if (cur.isValid()) {
			m_view->setCurrentIndex(m_model->index(qMin(cur.row(), m_model->rowCount() - 1), qMin(cur.column(), m_model->columnCount() - 1)));
		}
	} else {
		m_model->changedAll();
	}
	m_updating = false;
	updateFormulaBar();
	updateStatus();
}

void SheetEditor::applyViewState()
{
	const bool was = m_updating;
	m_updating = true;
	const Sheet &s = m_wb.sheets[m_wb.active];
	m_view->clearSpans();
	for (const QRect &m : s.merges) {
		m_model->grow(m.bottom() + 1, m.right() + 1);
		m_view->setSpan(m.top(), m.left(), m.height(), m.width());
	}
	for (int c = 0; c < m_model->columnCount(); ++c) {
		m_view->setColumnWidth(c, s.colWidths.value(c, 90));
	}
	for (int r = 0; r < m_model->rowCount(); ++r) {
		if (s.rowHeights.contains(r)) {
			m_view->setRowHeight(r, s.rowHeights.value(r));
		}
		m_view->setRowHidden(r, s.hiddenRows.contains(r));
	}
	m_updating = was;
}

void SheetEditor::setSheet(int index)
{
	if (index < 0 || index >= m_wb.sheets.size()) {
		return;
	}
	m_wb.active = index;
	m_updating = true;
	m_model->fitToSheet();
	applyViewState();
	m_updating = false;
	m_view->setCurrentIndex(m_model->index(0, 0));
	updateFormulaBar();
}

void SheetEditor::edit(const QString &label, const std::function<void(Workbook &)> &fn)
{
	class Step : public QUndoCommand
	{
	public:
		Step(SheetEditor *e, const Workbook &before, const Workbook &after, const QString &text) : QUndoCommand(text), m_e(e), m_before(before), m_after(after) { }
		void undo() override { apply(m_before); }
		void redo() override
		{
			if (m_first) {
				m_first = false;
				return;
			}
			apply(m_after);
		}

	private:
		void apply(const Workbook &wb)
		{
			const bool structure = wb.sheets.size() != m_e->m_wb.sheets.size() || wb.active != m_e->m_wb.active;
			m_e->m_wb = wb;
			m_e->m_modified = true;
			m_e->refresh(true);
			Q_UNUSED(structure);
			emit m_e->modificationChanged(true);
		}
		SheetEditor *m_e;
		Workbook m_before, m_after;
		bool m_first = true;
	};
	const Workbook before = m_wb;
	fn(m_wb);
	recalculate(m_wb);
	m_undo->push(new Step(this, before, m_wb, label));
	m_modified = true;
	const QRect used = m_wb.sheets[m_wb.active].usedRange();
	if (used.isValid()) {
		m_model->grow(used.bottom() + 20, used.right() + 4);
	}
	refresh(false);
	emit modificationChanged(true);
}

void SheetEditor::setInput(int row, int col, const QString &input)
{
	const Cell *existing = m_wb.sheets[m_wb.active].cell(row, col);
	if ((existing ? existing->input : QString()) == input) {
		return;
	}
	edit(tr("Edit %1").arg(cellName(row, col)), [row, col, input](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		Cell &c = s.cells[key(row, col)];
		QString suggested;
		c.input = input;
		c.value = c.isFormula() ? Value() : parseInput(input, &suggested);
		// Typing "12%" or "2024-03-01" also picks the matching format, as spreadsheets do.
		if (!suggested.isEmpty() && wb.styles.value(c.style).numberFormat == QLatin1String("General")) {
			Style st = wb.styles.value(c.style);
			st.numberFormat = suggested;
			c.style = wb.styleIndex(st);
		}
		if (c.input.isEmpty() && c.style == 0) {
			s.cells.remove(key(row, col));
		}
	});
}

QRect SheetEditor::selectedRange() const
{
	const QModelIndexList sel = m_view->selectionModel()->selectedIndexes();
	if (sel.isEmpty()) {
		const QModelIndex cur = m_view->currentIndex();
		return QRect(qMax(0, cur.column()), qMax(0, cur.row()), 1, 1);
	}
	int r0 = INT_MAX, c0 = INT_MAX, r1 = -1, c1 = -1;
	for (const QModelIndex &i : sel) {
		r0 = qMin(r0, i.row());
		c0 = qMin(c0, i.column());
		r1 = qMax(r1, i.row());
		c1 = qMax(c1, i.column());
	}
	return QRect(QPoint(c0, r0), QPoint(c1, r1));
}

void SheetEditor::styleSelection(const std::function<void(Style &)> &fn)
{
	const QRect r = selectedRange();
	edit(tr("Format"), [r, fn](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		// The first cell decides toggles (bold on for all, or off for all).
		const Cell *first = s.cell(r.top(), r.left());
		Style base = wb.styles.value(first ? first->style : 0);
		fn(base);
		const Style reference = wb.styles.value(first ? first->style : 0);
		for (int row = r.top(); row <= r.bottom(); ++row) {
			for (int c = r.left(); c <= r.right(); ++c) {
				Cell &cell = s.cells[key(row, c)];
				Style st = wb.styles.value(cell.style);
				// Copy only what fn changed on the first cell.
				if (base.bold != reference.bold) st.bold = base.bold;
				if (base.italic != reference.italic) st.italic = base.italic;
				if (base.underline != reference.underline) st.underline = base.underline;
				if (base.strike != reference.strike) st.strike = base.strike;
				if (base.wrap != reference.wrap) st.wrap = base.wrap;
				if (base.borders != reference.borders) st.borders = base.borders;
				if (base.foreground != reference.foreground) st.foreground = base.foreground;
				if (base.background != reference.background) st.background = base.background;
				if (base.align != reference.align) st.align = base.align;
				if (base.valign != reference.valign) st.valign = base.valign;
				if (base.numberFormat != reference.numberFormat) st.numberFormat = base.numberFormat;
				if (base.fontSize != reference.fontSize) st.fontSize = base.fontSize;
				cell.style = wb.styleIndex(st);
				if (cell.input.isEmpty() && cell.style == 0) {
					s.cells.remove(key(row, c));
				}
			}
		}
	});
}

void SheetEditor::updateFormulaBar()
{
	const QModelIndex cur = m_view->currentIndex();
	if (!cur.isValid()) {
		return;
	}
	m_nameBox->setText(cellName(cur.row(), cur.column()));
	const Cell *c = m_wb.sheets[m_wb.active].cell(cur.row(), cur.column());
	m_formula->setText(c ? c->input : QString());
	m_updating = true;
	m_numberFormat->setEditText(c ? m_wb.styles.value(c->style).numberFormat : QStringLiteral("General"));
	m_updating = false;
}

void SheetEditor::commitFormulaBar()
{
	const QModelIndex cur = m_view->currentIndex();
	if (cur.isValid()) {
		setInput(cur.row(), cur.column(), m_formula->text());
	}
}

void SheetEditor::updateStatus()
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	double sum = 0;
	int numbers = 0, filled = 0;
	if (qint64(r.width()) * r.height() <= 2'000'000) {
		for (auto it = s.cells.cbegin(); it != s.cells.cend(); ++it) {
			const int row = int(it.key() >> 32), col = int(it.key() & 0xffffffff);
			if (!r.contains(col, row)) {
				continue;
			}
			if (it->value.type != Value::Empty) ++filled;
			if (it->value.type == Value::Number) {
				sum += it->value.number;
				++numbers;
			}
		}
	}
	if (filled > 1) {
		QString text = tr("Count: %1").arg(filled);
		if (numbers) {
			text += QStringLiteral("   ") + tr("Sum: %1").arg(valueText(Value::num(sum))) + QStringLiteral("   ") + tr("Average: %1").arg(valueText(Value::num(sum / numbers)));
		}
		m_status->setText(text);
	} else {
		m_status->setText(rangeName(r));
	}
}

bool SheetEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Workbook"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".xlsx"), tr("Excel Workbook (*.xlsx);;CSV (*.csv)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool SheetEditor::saveAs(const QString &path)
{
	if (QApplication::focusWidget() && m_view->isAncestorOf(QApplication::focusWidget())) {
		m_view->setFocus(); // ends a cell editor so the typed value counts
	}
	QString error;
	if (!Sheets::save(path, m_wb, &error)) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("xlsx") || (m_wb.sheets.size() == 1 && (suffix == QLatin1String("csv") || suffix == QLatin1String("tsv")))) {
		m_path = path;
		m_nativeSave = true;
		m_modified = false;
		m_notice->hide();
		emit titleChanged();
		emit modificationChanged(false);
	}
	return true;
}

// ---- Scripting -------------------------------------------------------------------------------

