#pragma once

// The spreadsheet editor's pieces shared by its files: the grid model and delegate, and helpers.
#include "office/sheet/SheetEditor.h"

#include "office/common/EditorKit.h"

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

namespace SheetParts {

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

} // namespace SheetParts
