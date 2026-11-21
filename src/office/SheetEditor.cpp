#include "office/SheetEditor.h"

#include "office/EditorKit.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTableView>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <climits>
#include <cmath>

using namespace Sheets;

// ---- Model ------------------------------------------------------------------------------------

class SheetModel : public QAbstractTableModel
{
public:
	explicit SheetModel(Workbook *wb, QObject *parent) : QAbstractTableModel(parent), m_wb(wb) { }

	int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_rows; }
	int columnCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_cols; }
	const Sheet &sheet() const { return m_wb->sheets[qBound(0, m_wb->active, int(m_wb->sheets.size()) - 1)]; }

	void fitToSheet()
	{
		const QRect used = sheet().usedRange();
		const int rows = qMax(200, used.isValid() ? used.bottom() + 60 : 0);
		const int cols = qMax(26, used.isValid() ? used.right() + 6 : 0);
		beginResetModel();
		m_rows = qMin(rows, kMaxRows);
		m_cols = qMin(cols, kMaxCols);
		endResetModel();
	}
	void grow(int rows, int cols)
	{
		if (rows > m_rows) {
			beginInsertRows(QModelIndex(), m_rows, qMin(rows, kMaxRows) - 1);
			m_rows = qMin(rows, kMaxRows);
			endInsertRows();
		}
		if (cols > m_cols) {
			beginInsertColumns(QModelIndex(), m_cols, qMin(cols, kMaxCols) - 1);
			m_cols = qMin(cols, kMaxCols);
			endInsertColumns();
		}
	}
	void changedAll()
	{
		emit dataChanged(index(0, 0), index(m_rows - 1, m_cols - 1));
	}

	QVariant data(const QModelIndex &i, int role) const override
	{
		const Cell *c = sheet().cell(i.row(), i.column());
		if (!c) {
			return QVariant();
		}
		const Style &st = m_wb->styles.value(c->style);
		switch (role) {
		case Qt::DisplayRole:
			return format(c->value, st.numberFormat);
		case Qt::EditRole:
			return c->input;
		case Qt::TextAlignmentRole: {
			Qt::Alignment h = Qt::AlignLeft;
			if (st.align == 2) h = Qt::AlignHCenter;
			else if (st.align == 3) h = Qt::AlignRight;
			else if (st.align == 0) h = (c->value.type == Value::Number) ? Qt::AlignRight : (c->value.type == Value::Bool || c->value.type == Value::Error) ? Qt::AlignHCenter : Qt::AlignLeft;
			const Qt::Alignment v = st.valign == 0 ? Qt::AlignTop : st.valign == 1 ? Qt::AlignVCenter : Qt::AlignBottom;
			return int(h | v);
		}
		case Qt::FontRole: {
			if (!st.bold && !st.italic && !st.underline && !st.strike && st.fontSize <= 0 && st.fontFamily.isEmpty()) {
				return QVariant();
			}
			QFont f;
			f.setBold(st.bold);
			f.setItalic(st.italic);
			f.setUnderline(st.underline);
			f.setStrikeOut(st.strike);
			if (st.fontSize > 0) f.setPointSizeF(st.fontSize);
			if (!st.fontFamily.isEmpty()) f.setFamily(st.fontFamily);
			return f;
		}
		case Qt::ForegroundRole:
			if (c->value.type == Value::Error) return QColor(0xc0, 0x30, 0x30);
			return st.foreground.isValid() ? QVariant(st.foreground) : QVariant();
		case Qt::BackgroundRole:
			return st.background.isValid() ? QVariant(st.background) : QVariant();
		case Qt::ToolTipRole:
			return c->isFormula() ? c->input : QVariant();
		case Qt::UserRole:
			return st.borders;
		default:
			return QVariant();
		}
	}

	QVariant headerData(int section, Qt::Orientation o, int role) const override
	{
		if (role == Qt::DisplayRole) {
			return o == Qt::Horizontal ? columnName(section) : QString::number(section + 1);
		}
		if (role == Qt::TextAlignmentRole) {
			return int(Qt::AlignCenter);
		}
		return QVariant();
	}

	Qt::ItemFlags flags(const QModelIndex &) const override { return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable; }

	std::function<void(int, int, const QString &)> onEdit;
	bool setData(const QModelIndex &i, const QVariant &v, int role) override
	{
		if (role != Qt::EditRole || !onEdit) {
			return false;
		}
		onEdit(i.row(), i.column(), v.toString());
		return true;
	}

private:
	Workbook *m_wb;
	int m_rows = 200;
	int m_cols = 26;
};

// Cells with the borders style get a thin box; everything else is the usual item painting.
class SheetDelegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;
	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &i) const override
	{
		QStyleOptionViewItem o = option;
		const QVariant bg = i.data(Qt::BackgroundRole);
		if (bg.isValid()) {
			p->fillRect(option.rect, bg.value<QColor>());
		}
		QStyledItemDelegate::paint(p, o, i);
		if (i.data(Qt::UserRole).toBool()) {
			p->save();
			p->setPen(QPen(QColor(0x40, 0x40, 0x40), 1));
			p->drawRect(option.rect.adjusted(0, 0, -1, -1));
			p->restore();
		}
	}
};

// ---- Chart ------------------------------------------------------------------------------------

namespace {

struct Series {
	QString name;
	QList<double> values;
};

class ChartView : public QWidget
{
public:
	ChartView(const QStringList &labels, const QList<Series> &series, QWidget *parent) : QWidget(parent), m_labels(labels), m_series(series)
	{
		setMinimumSize(560, 360);
	}
	int kind = 0; // 0 columns, 1 lines, 2 pie, 3 bars
	QString title;

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		draw(p, rect());
	}

	void draw(QPainter &p, const QRect &area) const
	{
		p.setRenderHint(QPainter::Antialiasing);
		p.fillRect(area, Qt::white);
		static const QList<QColor> palette { QColor(0x43, 0x72, 0xc4), QColor(0xed, 0x7d, 0x31), QColor(0xa5, 0xa5, 0xa5), QColor(0xff, 0xc0, 0x00),
			QColor(0x5b, 0x9b, 0xd5), QColor(0x70, 0xad, 0x47), QColor(0x26, 0x44, 0x78), QColor(0x9e, 0x48, 0x0e) };
		QRect r = area.adjusted(56, title.isEmpty() ? 16 : 40, -150, -40);
		p.setPen(Qt::black);
		if (!title.isEmpty()) {
			QFont f = p.font();
			f.setPointSizeF(f.pointSizeF() * 1.3);
			f.setBold(true);
			p.setFont(f);
			p.drawText(QRect(area.left(), area.top() + 8, area.width(), 26), Qt::AlignCenter, title);
			p.setFont(font());
		}
		// Legend.
		for (int s = 0; s < m_series.size() && kind != 2; ++s) {
			const QRect sw(area.right() - 140, area.top() + 40 + s * 20, 12, 12);
			p.fillRect(sw, palette[s % palette.size()]);
			p.drawText(sw.right() + 6, sw.bottom(), m_series[s].name);
		}
		if (m_series.isEmpty()) {
			return;
		}
		if (kind == 2) {
			const Series &s = m_series.first();
			double total = 0;
			for (double v : s.values) total += qMax(0.0, v);
			if (total <= 0) return;
			const int d = qMin(r.width(), r.height());
			const QRectF pie(r.left() + (r.width() - d) / 2.0, r.top() + (r.height() - d) / 2.0, d, d);
			double angle = 90 * 16;
			for (int i = 0; i < s.values.size(); ++i) {
				const double span = -qMax(0.0, s.values[i]) / total * 360 * 16;
				p.setBrush(palette[i % palette.size()]);
				p.setPen(Qt::white);
				p.drawPie(pie, int(angle), int(span));
				angle += span;
				const QRect sw(area.right() - 140, area.top() + 40 + i * 20, 12, 12);
				p.fillRect(sw, palette[i % palette.size()]);
				p.setPen(Qt::black);
				p.drawText(sw.right() + 6, sw.bottom(), QStringLiteral("%1 (%2%)").arg(m_labels.value(i)).arg(qRound(s.values[i] / total * 100)));
			}
			return;
		}
		double lo = 0, hi = 0;
		int n = 0;
		for (const Series &s : m_series) {
			for (double v : s.values) {
				lo = qMin(lo, v);
				hi = qMax(hi, v);
			}
			n = qMax(n, int(s.values.size()));
		}
		if (hi == lo) hi = lo + 1;
		// Nice ticks.
		const double span = hi - lo;
		const double step = std::pow(10, std::floor(std::log10(span / 5)));
		const double niceStep = span / step > 25 ? step * 5 : span / step > 10 ? step * 2 : step;
		lo = std::floor(lo / niceStep) * niceStep;
		hi = std::ceil(hi / niceStep) * niceStep;
		const bool horizontal = kind == 3;
		const auto valuePos = [&](double v) {
			return horizontal ? r.left() + (v - lo) / (hi - lo) * r.width() : r.bottom() - (v - lo) / (hi - lo) * r.height();
		};
		p.setPen(QColor(0xd9, 0xd9, 0xd9));
		for (double t = lo; t <= hi + niceStep / 2; t += niceStep) {
			const double pos = valuePos(t);
			if (horizontal) {
				p.drawLine(QPointF(pos, r.top()), QPointF(pos, r.bottom()));
			} else {
				p.drawLine(QPointF(r.left(), pos), QPointF(r.right(), pos));
			}
			p.setPen(Qt::black);
			const QString label = valueText(Value::num(std::round(t / niceStep) * niceStep));
			if (horizontal) {
				p.drawText(QRectF(pos - 30, r.bottom() + 4, 60, 16), Qt::AlignCenter, label);
			} else {
				p.drawText(QRectF(area.left(), pos - 8, 50, 16), Qt::AlignRight | Qt::AlignVCenter, label);
			}
			p.setPen(QColor(0xd9, 0xd9, 0xd9));
		}
		const double band = (horizontal ? r.height() : r.width()) / double(qMax(1, n));
		for (int i = 0; i < n; ++i) {
			p.setPen(Qt::black);
			const QString label = m_labels.value(i);
			if (horizontal) {
				p.drawText(QRectF(area.left(), r.top() + band * i, 52, band), Qt::AlignRight | Qt::AlignVCenter, label);
			} else {
				p.drawText(QRectF(r.left() + band * i, r.bottom() + 4, band, 16), Qt::AlignCenter, label);
			}
		}
		const int count = int(m_series.size());
		for (int s = 0; s < count; ++s) {
			const QColor color = palette[s % palette.size()];
			if (kind == 1) {
				QPainterPath path;
				for (int i = 0; i < m_series[s].values.size(); ++i) {
					const QPointF pt(r.left() + band * (i + 0.5), valuePos(m_series[s].values[i]));
					i == 0 ? path.moveTo(pt) : path.lineTo(pt);
				}
				p.setPen(QPen(color, 2.5));
				p.setBrush(Qt::NoBrush);
				p.drawPath(path);
				for (int i = 0; i < m_series[s].values.size(); ++i) {
					p.setBrush(color);
					p.drawEllipse(QPointF(r.left() + band * (i + 0.5), valuePos(m_series[s].values[i])), 3.5, 3.5);
				}
				continue;
			}
			const double barW = band * 0.8 / count;
			for (int i = 0; i < m_series[s].values.size(); ++i) {
				const double v = m_series[s].values[i];
				const double a = valuePos(qMax(0.0, lo)), b = valuePos(v);
				const double off = band * 0.1 + barW * s + band * i;
				const QRectF bar = horizontal ? QRectF(qMin(a, b), r.top() + off, std::fabs(b - a), barW) : QRectF(r.left() + off, qMin(a, b), barW, std::fabs(b - a));
				p.fillRect(bar, color);
			}
		}
		p.setPen(Qt::black);
		p.drawLine(r.bottomLeft(), r.bottomRight());
		p.drawLine(r.bottomLeft(), r.topLeft());
	}

private:
	QStringList m_labels;
	QList<Series> m_series;
};

} // namespace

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

void SheetEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("Save a copy as XLSX, CSV, TSV or PDF"), [this] { exportAs(); });
	bar->addSeparator();
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	QToolButton *b = EditorKit::button(bar, QStringLiteral("B"), tr("Bold (Ctrl+B)"), [this] { styleSelection([](Style &s) { s.bold = !s.bold; }); });
	QFont f = b->font();
	f.setBold(true);
	b->setFont(f);
	b = EditorKit::button(bar, QStringLiteral("I"), tr("Italic (Ctrl+I)"), [this] { styleSelection([](Style &s) { s.italic = !s.italic; }); });
	f = b->font();
	f.setItalic(true);
	b->setFont(f);
	b = EditorKit::button(bar, QStringLiteral("U"), tr("Underline (Ctrl+U)"), [this] { styleSelection([](Style &s) { s.underline = !s.underline; }); });
	f = b->font();
	f.setUnderline(true);
	b->setFont(f);
	EditorKit::button(bar, tr("Color"), tr("Text colour"), [this] {
		const QColor c = EditorKit::pickColor(this, Qt::black, tr("Text Colour"));
		if (c.isValid()) styleSelection([c](Style &s) { s.foreground = c; });
	});
	EditorKit::button(bar, tr("Fill"), tr("Cell colour (cancel for none)"), [this] {
		const QColor c = EditorKit::pickColor(this, QColor(255, 242, 204), tr("Cell Colour"));
		styleSelection([c](Style &s) { s.background = c; });
	});
	EditorKit::button(bar, tr("Borders"), tr("Thin borders around the cells (again to remove)"), [this] { styleSelection([](Style &s) { s.borders = !s.borders; }); });
	QMenu *align = EditorKit::menuButton(bar, tr("Align"), tr("Horizontal and vertical alignment, wrapping"));
	EditorKit::add(align, tr("General"), [this] { styleSelection([](Style &s) { s.align = 0; }); });
	EditorKit::add(align, tr("Left"), [this] { styleSelection([](Style &s) { s.align = 1; }); });
	EditorKit::add(align, tr("Centre"), [this] { styleSelection([](Style &s) { s.align = 2; }); });
	EditorKit::add(align, tr("Right"), [this] { styleSelection([](Style &s) { s.align = 3; }); });
	align->addSeparator();
	EditorKit::add(align, tr("Top"), [this] { styleSelection([](Style &s) { s.valign = 0; }); });
	EditorKit::add(align, tr("Middle"), [this] { styleSelection([](Style &s) { s.valign = 1; }); });
	EditorKit::add(align, tr("Bottom"), [this] { styleSelection([](Style &s) { s.valign = 2; }); });
	align->addSeparator();
	EditorKit::add(align, tr("Wrap Text"), [this] { styleSelection([](Style &s) { s.wrap = !s.wrap; }); });
	EditorKit::add(align, tr("Merge Cells"), [this] {
		const QRect r = selectedRange();
		if (r.width() * r.height() <= 1) return;
		edit(tr("Merge"), [r](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int i = int(s.merges.size()) - 1; i >= 0; --i) if (s.merges[i].intersects(r)) s.merges.removeAt(i);
			s.merges << r;
		});
		applyViewState();
	});
	EditorKit::add(align, tr("Unmerge Cells"), [this] {
		const QRect r = selectedRange();
		edit(tr("Unmerge"), [r](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int i = int(s.merges.size()) - 1; i >= 0; --i) if (s.merges[i].intersects(r)) s.merges.removeAt(i);
		});
		applyViewState();
	});
	m_numberFormat = new QComboBox(bar);
	m_numberFormat->setEditable(true);
	m_numberFormat->addItems(builtInFormats());
	m_numberFormat->setToolTip(tr("Number format (type your own, like 0.0\"kg\")"));
	m_numberFormat->setMinimumWidth(110);
	bar->addWidget(m_numberFormat);
	connect(m_numberFormat, &QComboBox::textActivated, this, [this](const QString &fmt) {
		if (!m_updating) styleSelection([fmt](Style &s) { s.numberFormat = fmt.isEmpty() ? QStringLiteral("General") : fmt; });
	});
	const auto decimals = [this](int delta) {
		styleSelection([delta](Style &s) {
			QString f = s.numberFormat == QLatin1String("General") ? QStringLiteral("0") : s.numberFormat;
			const qsizetype dot = f.indexOf(QLatin1Char('.'));
			int places = 0;
			if (dot >= 0) {
				qsizetype k = dot + 1;
				while (k < f.size() && (f[k] == QLatin1Char('0') || f[k] == QLatin1Char('#'))) ++k;
				places = int(k - dot - 1);
				f.remove(dot, places + 1);
			}
			places = qBound(0, places + delta, 15);
			qsizetype end = f.lastIndexOf(QLatin1Char('0'));
			if (end < 0) end = f.size() - 1;
			if (places > 0) f.insert(end + 1, QLatin1Char('.') + QString(places, QLatin1Char('0')));
			s.numberFormat = f;
		});
	};
	EditorKit::button(bar, QStringLiteral(".0←"), tr("Fewer decimals"), [decimals] { decimals(-1); });
	EditorKit::button(bar, QStringLiteral("→.00"), tr("More decimals"), [decimals] { decimals(1); });
	bar->addSeparator();
	QMenu *cells = EditorKit::menuButton(bar, tr("Cells"), tr("Rows, columns, fill"));
	EditorKit::add(cells, tr("Insert Row Above"), [this] { insertRows(true, false); });
	EditorKit::add(cells, tr("Insert Column Left"), [this] { insertRows(false, false); });
	EditorKit::add(cells, tr("Delete Rows"), [this] { insertRows(true, true); });
	EditorKit::add(cells, tr("Delete Columns"), [this] { insertRows(false, true); });
	cells->addSeparator();
	EditorKit::add(cells, tr("Fill Down (Ctrl+D)"), [this] { fill(true); });
	EditorKit::add(cells, tr("Fill Right (Ctrl+R)"), [this] { fill(false); });
	EditorKit::add(cells, tr("Fill Series"), [this] { fillSeries(); });
	cells->addSeparator();
	EditorKit::add(cells, tr("Column Width…"), [this] {
		const QRect r = selectedRange();
		QList<EditorKit::Field> fields { { tr("Width"), double(m_view->columnWidth(r.left())), 10, 2000, 0, tr(" px") } };
		if (!EditorKit::askNumbers(this, tr("Column Width"), fields)) return;
		edit(tr("Column Width"), [r, w = int(fields[0].value)](Workbook &wb) {
			for (int c = r.left(); c <= r.right(); ++c) wb.sheets[wb.active].colWidths.insert(c, w);
		});
		applyViewState();
	});
	EditorKit::add(cells, tr("Freeze Panes Here"), [this] {
		const QModelIndex cur = m_view->currentIndex();
		edit(tr("Freeze Panes"), [cur](Workbook &wb) {
			wb.sheets[wb.active].frozenRows = cur.row();
			wb.sheets[wb.active].frozenCols = cur.column();
		});
		m_status->setText(tr("Panes are frozen in the saved file at %1 (the grid here scrolls as a whole)").arg(cellName(cur.row(), cur.column())));
	});
	QMenu *data = EditorKit::menuButton(bar, tr("Data"), tr("Sum, sort, filter, find"));
	EditorKit::add(data, tr("AutoSum (Alt+=)"), [this] { autoSum(QStringLiteral("SUM")); });
	EditorKit::add(data, tr("Average"), [this] { autoSum(QStringLiteral("AVERAGE")); });
	EditorKit::add(data, tr("Count"), [this] { autoSum(QStringLiteral("COUNT")); });
	EditorKit::add(data, tr("Maximum"), [this] { autoSum(QStringLiteral("MAX")); });
	EditorKit::add(data, tr("Minimum"), [this] { autoSum(QStringLiteral("MIN")); });
	data->addSeparator();
	EditorKit::add(data, tr("Sort A → Z"), [this] { sort(true); });
	EditorKit::add(data, tr("Sort Z → A"), [this] { sort(false); });
	EditorKit::add(data, tr("Filter…"), [this] { filter(); });
	EditorKit::add(data, tr("Show All Rows"), [this] {
		edit(tr("Show All Rows"), [](Workbook &wb) { wb.sheets[wb.active].hiddenRows.clear(); });
		applyViewState();
	});
	data->addSeparator();
	EditorKit::add(data, tr("Find and Replace… (Ctrl+F)"), [this] { findReplace(); });
	EditorKit::button(bar, tr("Chart"), tr("A chart of the selected cells"), [this] { chart(); });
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

void SheetEditor::exportAs()
{
	QString filter;
	const QString path = EditorKit::saveFileName(this, tr("Export Workbook"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".xlsx"),
		tr("Excel Workbook (*.xlsx);;CSV, this sheet (*.csv);;TSV, this sheet (*.tsv);;HTML table, this sheet (*.html)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	if (QFileInfo(path).suffix().compare(QLatin1String("html"), Qt::CaseInsensitive) == 0) {
		const Sheet &s = m_wb.sheets[m_wb.active];
		const QRect used = s.usedRange();
		QString html = QStringLiteral("<!doctype html><meta charset=\"utf-8\"><title>%1</title><table border=\"1\" style=\"border-collapse:collapse\">").arg(s.name.toHtmlEscaped());
		for (int r = used.top(); used.isValid() && r <= used.bottom(); ++r) {
			html += QStringLiteral("<tr>");
			for (int c = 0; c <= used.right(); ++c) {
				const Cell *cell = s.cell(r, c);
				const Style st = m_wb.styles.value(cell ? cell->style : 0);
				QString css;
				if (st.bold) css += QStringLiteral("font-weight:bold;");
				if (st.italic) css += QStringLiteral("font-style:italic;");
				if (st.background.isValid()) css += QStringLiteral("background:%1;").arg(st.background.name());
				if (st.foreground.isValid()) css += QStringLiteral("color:%1;").arg(st.foreground.name());
				if (cell && (st.align == 3 || (st.align == 0 && cell->value.type == Value::Number))) css += QStringLiteral("text-align:right;");
				html += QStringLiteral("<td style=\"%1\">%2</td>").arg(css, cell ? format(cell->value, st.numberFormat).toHtmlEscaped() : QString());
			}
			html += QStringLiteral("</tr>");
		}
		html += QStringLiteral("</table>");
		EditorKit::writeFile(this, path, html.toUtf8());
		return;
	}
	QString error;
	if (!Sheets::save(path, m_wb, &error)) {
		EditorKit::showError(this, tr("Export"), error);
	}
}

void SheetEditor::copy(bool cut)
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	QStringList lines;
	QJsonArray cells;
	for (int row = r.top(); row <= r.bottom(); ++row) {
		QStringList fields;
		for (int c = r.left(); c <= r.right(); ++c) {
			const Cell *cell = s.cell(row, c);
			fields << (cell ? format(cell->value, m_wb.styles.value(cell->style).numberFormat) : QString());
			if (cell) {
				cells.append(QJsonObject { { "r", row - r.top() }, { "c", c - r.left() }, { "input", cell->input }, { "style", cell->style } });
			}
		}
		lines << fields.join(QLatin1Char('\t'));
	}
	auto *mime = new QMimeData;
	mime->setText(lines.join(QLatin1Char('\n')));
	mime->setData(QStringLiteral("application/x-ryte-cells"),
		QJsonDocument(QJsonObject { { "row", r.top() }, { "col", r.left() }, { "rows", r.height() }, { "cols", r.width() }, { "cells", cells } }).toJson(QJsonDocument::Compact));
	QApplication::clipboard()->setMimeData(mime);
	if (cut) {
		edit(tr("Cut"), [r](Workbook &wb) {
			for (int row = r.top(); row <= r.bottom(); ++row)
				for (int c = r.left(); c <= r.right(); ++c) wb.sheets[wb.active].cells.remove(key(row, c));
		});
	}
}

void SheetEditor::paste()
{
	const QMimeData *mime = QApplication::clipboard()->mimeData();
	if (!mime) {
		return;
	}
	const QModelIndex cur = m_view->currentIndex();
	const int row0 = qMax(0, cur.row()), col0 = qMax(0, cur.column());
	if (mime->hasFormat(QStringLiteral("application/x-ryte-cells"))) {
		const QJsonObject o = QJsonDocument::fromJson(mime->data(QStringLiteral("application/x-ryte-cells"))).object();
		const int dr = row0 - o.value(QStringLiteral("row")).toInt(), dc = col0 - o.value(QStringLiteral("col")).toInt();
		const int rows = o.value(QStringLiteral("rows")).toInt(), cols = o.value(QStringLiteral("cols")).toInt();
		const QJsonArray cells = o.value(QStringLiteral("cells")).toArray();
		const int styles = int(m_wb.styles.size());
		edit(tr("Paste"), [=](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int r = 0; r < rows; ++r)
				for (int c = 0; c < cols; ++c) s.cells.remove(key(row0 + r, col0 + c));
			for (const QJsonValue &v : cells) {
				const QJsonObject j = v.toObject();
				Cell cell;
				cell.input = j.value(QStringLiteral("input")).toString();
				if (cell.isFormula()) {
					cell.input = shiftFormula(cell.input, dr, dc);
				} else {
					cell.value = parseInput(cell.input);
				}
				cell.style = qBound(0, j.value(QStringLiteral("style")).toInt(), styles - 1);
				s.cells.insert(key(row0 + j.value(QStringLiteral("r")).toInt(), col0 + j.value(QStringLiteral("c")).toInt()), cell);
			}
		});
		return;
	}
	if (!mime->hasText()) {
		return;
	}
	const QStringList lines = mime->text().split(QRegularExpression(QStringLiteral("\r?\n")));
	edit(tr("Paste"), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		for (int r = 0; r < lines.size(); ++r) {
			if (r == lines.size() - 1 && lines[r].isEmpty()) break;
			const QStringList fields = lines[r].split(QLatin1Char('\t'));
			for (int c = 0; c < fields.size(); ++c) {
				Cell &cell = s.cells[key(row0 + r, col0 + c)];
				cell.input = fields[c];
				cell.value = cell.isFormula() ? Value() : parseInput(fields[c]);
			}
		}
	});
}

void SheetEditor::fill(bool down)
{
	const QRect r = selectedRange();
	if ((down && r.height() < 2) || (!down && r.width() < 2)) {
		return;
	}
	edit(down ? tr("Fill Down") : tr("Fill Right"), [r, down](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		for (int i = 0; i < (down ? r.width() : r.height()); ++i) {
			const int srcRow = down ? r.top() : r.top() + i, srcCol = down ? r.left() + i : r.left();
			const Cell *src = s.cell(srcRow, srcCol);
			const Cell copy = src ? *src : Cell();
			for (int k = 1; k < (down ? r.height() : r.width()); ++k) {
				const int row = down ? srcRow + k : srcRow, col = down ? srcCol : srcCol + k;
				Cell c = copy;
				if (c.isFormula()) c.input = shiftFormula(c.input, down ? k : 0, down ? 0 : k);
				if (c.input.isEmpty() && c.style == 0) s.cells.remove(key(row, col)); else s.cells.insert(key(row, col), c);
			}
		}
	});
}

void SheetEditor::fillSeries()
{
	const QRect r = selectedRange();
	edit(tr("Fill Series"), [r](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		const bool down = r.height() >= r.width();
		for (int i = 0; i < (down ? r.width() : r.height()); ++i) {
			const auto at = [&](int k) { return down ? key(r.top() + k, r.left() + i) : key(r.top() + i, r.left() + k); };
			const Cell *a = s.cells.contains(at(0)) ? &s.cells[at(0)] : nullptr;
			if (!a || a->value.type != Value::Number) continue;
			const double first = a->value.number;
			double step = 1;
			if (s.cells.contains(at(1)) && s.cells[at(1)].value.type == Value::Number) step = s.cells[at(1)].value.number - first;
			const int style = a->style;
			for (int k = 1; k < (down ? r.height() : r.width()); ++k) {
				Cell c;
				c.value = Value::num(first + step * k);
				c.input = valueText(c.value);
				c.style = style;
				s.cells.insert(at(k), c);
			}
		}
	});
}

void SheetEditor::autoSum(const QString &function)
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	if (r.width() == 1 && r.height() == 1) {
		// The numbers right above (or to the left) of the cell.
		int top = r.top() - 1;
		while (top >= 0 && s.cell(top, r.left()) && s.cell(top, r.left())->value.type == Value::Number) --top;
		QString formula;
		if (top < r.top() - 1) {
			formula = QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(r.left(), top + 1), QPoint(r.left(), r.top() - 1))));
		} else {
			int left = r.left() - 1;
			while (left >= 0 && s.cell(r.top(), left) && s.cell(r.top(), left)->value.type == Value::Number) --left;
			formula = left < r.left() - 1 ? QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(left + 1, r.top()), QPoint(r.left() - 1, r.top()))))
										  : QStringLiteral("=%1()").arg(function);
		}
		setInput(r.top(), r.left(), formula);
		return;
	}
	// A range: one result under each column.
	edit(tr("AutoSum"), [r, function](Workbook &wb) {
		for (int c = r.left(); c <= r.right(); ++c) {
			Cell &cell = wb.sheets[wb.active].cells[key(r.bottom() + 1, c)];
			cell.input = QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(c, r.top()), QPoint(c, r.bottom()))));
		}
	});
}

void SheetEditor::insertRows(bool rows, bool remove)
{
	const QRect r = selectedRange();
	const int at = rows ? r.top() : r.left();
	const int count = rows ? r.height() : r.width();
	edit(remove ? (rows ? tr("Delete Rows") : tr("Delete Columns")) : (rows ? tr("Insert Rows") : tr("Insert Columns")), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		QHash<quint64, Cell> moved;
		for (auto it = s.cells.cbegin(); it != s.cells.cend(); ++it) {
			int row = int(it.key() >> 32), col = int(it.key() & 0xffffffff);
			int &v = rows ? row : col;
			if (v >= at) {
				if (remove) {
					if (v < at + count) continue;
					v -= count;
				} else {
					v += count;
				}
			}
			moved.insert(key(row, col), it.value());
		}
		s.cells = moved;
		const auto shiftMap = [&](QHash<int, int> &m) {
			QHash<int, int> out;
			for (auto it = m.cbegin(); it != m.cend(); ++it) {
				int k = it.key();
				if (k >= at) {
					if (remove) { if (k < at + count) continue; k -= count; } else k += count;
				}
				out.insert(k, it.value());
			}
			m = out;
		};
		shiftMap(rows ? s.rowHeights : s.colWidths);
		QList<QRect> merges;
		for (QRect m : s.merges) {
			const int start = rows ? m.top() : m.left();
			if (start >= at) {
				if (remove && start < at + count) continue;
				rows ? m.translate(0, remove ? -count : count) : m.translate(remove ? -count : count, 0);
			}
			merges << m;
		}
		s.merges = merges;
		adjustReferences(wb, s.name, rows, at, remove ? -count : count);
	});
	applyViewState();
}

void SheetEditor::sort(bool ascending)
{
	QRect r = selectedRange();
	const int byColumn = m_view->currentIndex().column();
	if (r.width() == 1 && r.height() == 1) {
		r = m_wb.sheets[m_wb.active].usedRange(); // the whole table
	}
	if (!r.isValid()) {
		return;
	}
	// A first row of text over numbers is a header.
	const Sheet &s = m_wb.sheets[m_wb.active];
	const Cell *first = s.cell(r.top(), byColumn);
	const Cell *second = s.cell(r.top() + 1, byColumn);
	const bool header = first && second && first->value.type == Value::Text && second->value.type != Value::Text;
	edit(ascending ? tr("Sort A → Z") : tr("Sort Z → A"), [r, byColumn, ascending, header](Workbook &wb) { sortRange(wb.sheets[wb.active], r, byColumn, ascending, header); });
}

void SheetEditor::filter()
{
	const QRect used = m_wb.sheets[m_wb.active].usedRange();
	if (!used.isValid()) {
		return;
	}
	QDialog d(this);
	d.setWindowTitle(tr("Filter"));
	auto *form = new QFormLayout(&d);
	auto *column = new QComboBox(&d);
	for (int c = used.left(); c <= used.right(); ++c) {
		const Cell *h = m_wb.sheets[m_wb.active].cell(used.top(), c);
		column->addItem(columnName(c) + (h && h->value.type == Value::Text ? QStringLiteral(" — ") + h->value.text : QString()), c);
	}
	column->setCurrentIndex(qMax(0, m_view->currentIndex().column() - used.left()));
	auto *criteria = new QLineEdit(&d);
	criteria->setPlaceholderText(tr(">100, <>done, Seoul*, or a value"));
	auto *header = new QComboBox(&d);
	header->addItems({ tr("The first row is a header"), tr("No header row") });
	form->addRow(tr("Column"), column);
	form->addRow(tr("Show rows where"), criteria);
	form->addRow(QString(), header);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	const int col = column->currentData().toInt();
	const QString crit = criteria->text();
	const int first = used.top() + (header->currentIndex() == 0 ? 1 : 0);
	edit(tr("Filter"), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		s.hiddenRows.clear();
		const QString formula = QStringLiteral("=COUNTIF(%1,\"%2\")").arg(cellName(0, 0), QString(crit).replace(QLatin1Char('"'), QStringLiteral("\"\"")));
		for (int r = first; r <= used.bottom(); ++r) {
			// Each row is tested with COUNTIF against its own cell, the same rules as formulas.
			Workbook probe;
			probe.sheets = { Sheet() };
			const Cell *c = s.cell(r, col);
			if (c) probe.sheets[0].cells.insert(key(0, 0), *c);
			const Value v = evaluate(probe, 0, formula);
			if (!(v.type == Value::Number && v.number > 0)) s.hiddenRows.insert(r);
		}
	});
	applyViewState();
	m_status->setText(tr("%n row(s) hidden by the filter", nullptr, int(m_wb.sheets[m_wb.active].hiddenRows.size())));
}

void SheetEditor::chart()
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	if (r.width() * r.height() < 2) {
		m_status->setText(tr("Select the cells to chart first (labels in the first column or row)"));
		return;
	}
	// Labels: a first column of text; series names: a first row of text.
	const Cell *corner = s.cell(r.top(), r.left());
	const Cell *below = s.cell(r.top() + 1, r.left());
	const bool labelCol = below && below->value.type == Value::Text;
	const Cell *right = s.cell(r.top(), r.left() + 1);
	const bool nameRow = right && right->value.type == Value::Text;
	Q_UNUSED(corner);
	QStringList labels;
	QList<Series> series;
	for (int c = r.left() + (labelCol ? 1 : 0); c <= r.right(); ++c) {
		Series se;
		const Cell *n = s.cell(r.top(), c);
		se.name = nameRow && n ? valueText(n->value) : columnName(c);
		for (int row = r.top() + (nameRow ? 1 : 0); row <= r.bottom(); ++row) {
			const Cell *v = s.cell(row, c);
			se.values << (v && v->value.type == Value::Number ? v->value.number : 0);
		}
		series << se;
	}
	for (int row = r.top() + (nameRow ? 1 : 0); row <= r.bottom(); ++row) {
		const Cell *l = s.cell(row, r.left());
		labels << (labelCol && l ? format(l->value, m_wb.styles.value(l->style).numberFormat) : QString::number(row + 1));
	}
	QDialog d(this);
	d.setWindowTitle(tr("Chart"));
	auto *layout = new QVBoxLayout(&d);
	auto *top = new QHBoxLayout;
	auto *kind = new QComboBox(&d);
	kind->addItems({ tr("Columns"), tr("Lines"), tr("Pie"), tr("Bars") });
	auto *titleEdit = new QLineEdit(&d);
	titleEdit->setPlaceholderText(tr("Chart title"));
	top->addWidget(kind);
	top->addWidget(titleEdit, 1);
	layout->addLayout(top);
	auto *view = new ChartView(labels, series, &d);
	layout->addWidget(view, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &d);
	QPushButton *savePng = buttons->addButton(tr("Save as PNG…"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);
	connect(kind, &QComboBox::currentIndexChanged, &d, [view](int k) {
		view->kind = k;
		view->update();
	});
	connect(titleEdit, &QLineEdit::textChanged, &d, [view](const QString &t) {
		view->title = t;
		view->update();
	});
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	connect(savePng, &QPushButton::clicked, &d, [this, view] {
		const QString path = EditorKit::saveFileName(this, tr("Save Chart"), QStringLiteral("chart.png"), tr("PNG image (*.png)"));
		if (path.isEmpty()) return;
		QImage img(1200, 760, QImage::Format_ARGB32);
		QPainter p(&img);
		view->draw(p, img.rect());
		p.end();
		img.save(path);
	});
	d.resize(820, 520);
	d.exec();
}

void SheetEditor::findReplace()
{
	QDialog d(this);
	d.setWindowTitle(tr("Find and Replace"));
	auto *form = new QFormLayout(&d);
	auto *find = new QLineEdit(&d);
	auto *replace = new QLineEdit(&d);
	form->addRow(tr("Find"), find);
	form->addRow(tr("Replace with"), replace);
	auto *buttons = new QDialogButtonBox(&d);
	QPushButton *next = buttons->addButton(tr("Find Next"), QDialogButtonBox::ActionRole);
	QPushButton *all = buttons->addButton(tr("Replace All"), QDialogButtonBox::ActionRole);
	buttons->addButton(QDialogButtonBox::Close);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	connect(next, &QPushButton::clicked, &d, [this, find] {
		const QString needle = find->text();
		if (needle.isEmpty()) return;
		const Sheet &s = m_wb.sheets[m_wb.active];
		QList<quint64> keys = s.cells.keys();
		std::sort(keys.begin(), keys.end());
		const QModelIndex cur = m_view->currentIndex();
		const quint64 from = key(qMax(0, cur.row()), qMax(0, cur.column()));
		for (int pass = 0; pass < 2; ++pass) {
			for (quint64 k : keys) {
				if (pass == 0 && k <= from) continue;
				const Cell &c = s.cells[k];
				if (c.input.contains(needle, Qt::CaseInsensitive) || format(c.value, m_wb.styles.value(c.style).numberFormat).contains(needle, Qt::CaseInsensitive)) {
					m_model->grow(int(k >> 32) + 20, int(k & 0xffffffff) + 4);
					m_view->setCurrentIndex(m_model->index(int(k >> 32), int(k & 0xffffffff)));
					return;
				}
			}
		}
		m_status->setText(tr("\"%1\" was not found").arg(needle));
	});
	connect(all, &QPushButton::clicked, &d, [this, find, replace] {
		const QString needle = find->text(), with = replace->text();
		if (needle.isEmpty()) return;
		int n = 0;
		edit(tr("Replace All"), [&](Workbook &wb) {
			for (Cell &c : wb.sheets[wb.active].cells) {
				if (c.input.contains(needle, Qt::CaseInsensitive)) {
					c.input.replace(needle, with, Qt::CaseInsensitive);
					if (!c.isFormula()) c.value = parseInput(c.input);
					++n;
				}
			}
		});
		m_status->setText(tr("Replaced in %n cell(s)", nullptr, n));
	});
	d.exec();
}

// ---- Scripting -------------------------------------------------------------------------------

QJsonObject SheetEditor::scriptState(const QJsonObject &query) const
{
	QJsonArray names;
	for (const Sheet &s : m_wb.sheets) {
		names.append(s.name);
	}
	int sheet = m_wb.active;
	if (query.contains(QStringLiteral("sheet"))) {
		sheet = qMax(0, m_wb.sheetIndex(query.value(QStringLiteral("sheet")).toString()));
	}
	const Sheet &s = m_wb.sheets[sheet];
	QRect r = s.usedRange();
	if (query.contains(QStringLiteral("range"))) {
		parseRange(query.value(QStringLiteral("range")).toString(), &r);
	}
	QJsonArray values, inputs;
	if (r.isValid() && qint64(r.width()) * r.height() <= 100000) {
		for (int row = r.top(); row <= r.bottom(); ++row) {
			QJsonArray vr, ir;
			for (int c = r.left(); c <= r.right(); ++c) {
				const Cell *cell = s.cell(row, c);
				const Value v = cell ? cell->value : Value();
				vr.append(v.type == Value::Number ? QJsonValue(v.number) : v.type == Value::Bool ? QJsonValue(v.number != 0) : v.type == Value::Empty ? QJsonValue() : QJsonValue(v.text));
				ir.append(cell ? cell->input : QString());
			}
			values.append(vr);
			inputs.append(ir);
		}
	}
	const QModelIndex cur = m_view->currentIndex();
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "sheets", names }, { "sheet", s.name }, { "range", r.isValid() ? rangeName(r) : QString() },
		{ "values", values }, { "inputs", inputs }, { "selection", rangeName(selectedRange()) }, { "current", cur.isValid() ? cellName(cur.row(), cur.column()) : QString() } };
}

// Operations: { "op": "set", "cell": "B2", "value": "=A1*2" }, { "op": "setRange", "range": "A1", "values": [[…]] },
// { "op": "format", "range", "bold"?, "italic"?, "color"?, "fill"?, "numberFormat"?, "align"? }, { "op": "addSheet", "name" },
// { "op": "renameSheet", "from", "to" }, { "op": "insertRows"/"insertColumns"/"deleteRows"/"deleteColumns", "at", "count" },
// { "op": "sort", "range", "column", "ascending" }, { "op": "activate", "sheet" }
bool SheetEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	const QJsonArray ops = operations.value(QStringLiteral("operations")).toArray();
	Workbook wb = m_wb;
	int changed = 0;
	for (const QJsonValue &v : ops) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		Sheet *s = &wb.sheets[wb.active];
		if (o.contains(QStringLiteral("sheet")) && op != QLatin1String("addSheet")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("sheet")).toString());
			if (i < 0) {
				*error = QStringLiteral("No sheet named \"%1\"").arg(o.value(QStringLiteral("sheet")).toString());
				return false;
			}
			s = &wb.sheets[i];
		}
		const auto toInput = [](const QJsonValue &j) {
			if (j.isDouble()) return valueText(Value::num(j.toDouble()));
			if (j.isBool()) return j.toBool() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
			return j.toString();
		};
		if (op == QLatin1String("set")) {
			int row, col;
			if (!parseCell(o.value(QStringLiteral("cell")).toString(), &row, &col)) {
				*error = QStringLiteral("\"%1\" is not a cell").arg(o.value(QStringLiteral("cell")).toString());
				return false;
			}
			Cell &c = s->cells[key(row, col)];
			c.input = toInput(o.value(QStringLiteral("value")));
			c.value = c.isFormula() ? Value() : parseInput(c.input);
		} else if (op == QLatin1String("setRange")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r)) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			const QJsonArray rows = o.value(QStringLiteral("values")).toArray();
			for (int i = 0; i < rows.size(); ++i) {
				const QJsonArray cols = rows[i].toArray();
				for (int k = 0; k < cols.size(); ++k) {
					Cell &c = s->cells[key(r.top() + i, r.left() + k)];
					c.input = toInput(cols[k]);
					c.value = c.isFormula() ? Value() : parseInput(c.input);
				}
			}
		} else if (op == QLatin1String("format")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r) || qint64(r.width()) * r.height() > 1'000'000) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			for (int row = r.top(); row <= r.bottom(); ++row) {
				for (int c = r.left(); c <= r.right(); ++c) {
					Cell &cell = s->cells[key(row, c)];
					Style st = wb.styles.value(cell.style);
					if (o.contains(QStringLiteral("bold"))) st.bold = o.value(QStringLiteral("bold")).toBool();
					if (o.contains(QStringLiteral("italic"))) st.italic = o.value(QStringLiteral("italic")).toBool();
					if (o.contains(QStringLiteral("color"))) st.foreground = QColor(o.value(QStringLiteral("color")).toString());
					if (o.contains(QStringLiteral("fill"))) st.background = QColor(o.value(QStringLiteral("fill")).toString());
					if (o.contains(QStringLiteral("numberFormat"))) st.numberFormat = o.value(QStringLiteral("numberFormat")).toString();
					if (o.contains(QStringLiteral("align"))) st.align = QStringList { QStringLiteral("general"), QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right") }.indexOf(o.value(QStringLiteral("align")).toString());
					st.align = qMax(0, st.align);
					cell.style = wb.styleIndex(st);
				}
			}
		} else if (op == QLatin1String("addSheet")) {
			const QString name = o.value(QStringLiteral("name")).toString().left(31);
			if (name.isEmpty() || wb.sheetIndex(name) >= 0) {
				*error = QStringLiteral("A new sheet needs a name that is not taken");
				return false;
			}
			Sheet ns;
			ns.name = name;
			wb.sheets << ns;
		} else if (op == QLatin1String("renameSheet")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("from")).toString());
			const QString to = o.value(QStringLiteral("to")).toString().left(31);
			if (i < 0 || to.isEmpty() || wb.sheetIndex(to) >= 0) {
				*error = QStringLiteral("Cannot rename the sheet");
				return false;
			}
			wb.sheets[i].name = to;
		} else if (op == QLatin1String("activate")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("sheet")).toString());
			if (i >= 0) wb.active = i;
		} else if (op == QLatin1String("sort")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r)) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			const int col = columnIndex(o.value(QStringLiteral("column")).toString());
			sortRange(*s, r, col < 0 ? r.left() : col, o.value(QStringLiteral("ascending")).toBool(true), o.value(QStringLiteral("header")).toBool(false));
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&wb](Workbook &target) { target = wb; });
	refresh(true);
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
