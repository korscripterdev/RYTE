#include "data/CsvTableView.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QTableView>
#include <QTextBlock>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>

namespace {

bool toNumber(const QString &text, double *value)
{
	QString t = text.trimmed();
	t.remove(QLatin1Char(','));
	if (t.endsWith(QLatin1Char('%'))) {
		t.chop(1);
	}
	bool ok = false;
	*value = t.toDouble(&ok);
	return ok && !t.isEmpty();
}

} // namespace

// ---------------------------------------------------------------------------
// Parsing
// ---------------------------------------------------------------------------

CsvData CsvData::parse(const QString &text, QChar delimiter, int maxRows)
{
	CsvData data;
	QList<Field> row;
	Field field;
	QString value;
	int line = 0;
	int rowLine = 0;
	int i = 0;
	const int n = int(text.size());
	field.start = 0;
	bool inQuotes = false;
	bool quoted = false;
	const auto endField = [&](int end) {
		field.text = value;
		field.end = end;
		row << field;
		value.clear();
		quoted = false;
	};
	const auto endRow = [&] {
		data.rows << row;
		data.lines << rowLine;
		data.columns = qMax(data.columns, int(row.size()));
		row.clear();
	};
	while (i < n) {
		const QChar ch = text.at(i);
		if (inQuotes) {
			if (ch == QLatin1Char('"')) {
				if (i + 1 < n && text.at(i + 1) == QLatin1Char('"')) {
					value += QLatin1Char('"');
					i += 2;
					continue;
				}
				inQuotes = false;
				++i;
				continue;
			}
			if (ch == QLatin1Char('\n')) {
				++line;
			}
			value += ch;
			++i;
			continue;
		}
		if (ch == QLatin1Char('"') && value.trimmed().isEmpty() && !quoted) {
			inQuotes = true;
			quoted = true;
			value.clear();
			++i;
			continue;
		}
		if (ch == delimiter) {
			endField(i);
			field.start = i + 1;
			++i;
			continue;
		}
		if (ch == QLatin1Char('\r') && i + 1 < n && text.at(i + 1) == QLatin1Char('\n')) {
			++i;
			continue;
		}
		if (ch == QLatin1Char('\n')) {
			endField(i);
			endRow();
			++line;
			rowLine = line;
			field.start = i + 1;
			++i;
			if (data.rows.size() >= maxRows) {
				return data;
			}
			continue;
		}
		value += ch;
		++i;
	}
	// The last row (unless the text ends with a line break).
	if (!value.isEmpty() || !row.isEmpty() || quoted) {
		endField(n);
		endRow();
	}
	return data;
}

QChar CsvData::guessDelimiter(const QString &text, const QString &suffix)
{
	if (suffix == QLatin1String("tsv") || suffix == QLatin1String("tab")) {
		return QLatin1Char('\t');
	}
	// The candidate that splits the first lines into the same number of fields (more than one).
	const QStringList lines = text.left(20000).split(QLatin1Char('\n')).mid(0, 20);
	QChar best = QLatin1Char(',');
	int bestScore = -1;
	for (const QChar candidate : { QLatin1Char(','), QLatin1Char('\t'), QLatin1Char(';'), QLatin1Char('|') }) {
		int first = -1;
		int consistent = 0;
		for (const QString &l : lines) {
			if (l.trimmed().isEmpty()) {
				continue;
			}
			const int count = int(l.count(candidate));
			if (first < 0) {
				first = count;
			}
			consistent += count > 0 && count == first;
		}
		const int score = first > 0 ? consistent * 100 + first : -1;
		if (score > bestScore) {
			bestScore = score;
			best = candidate;
		}
	}
	return best;
}

QString CsvData::quoted(const QString &value, QChar delimiter)
{
	if (value.contains(delimiter) || value.contains(QLatin1Char('"')) || value.contains(QLatin1Char('\n')) || value != value.trimmed()) {
		return QLatin1Char('"') + QString(value).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
	}
	return value;
}

// ---------------------------------------------------------------------------
// Models
// ---------------------------------------------------------------------------

void CsvModel::setData(const CsvData &data, bool header)
{
	beginResetModel();
	m_data = data;
	m_header = header;
	endResetModel();
}

int CsvModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : qMax(0, int(m_data.rows.size()) - (m_header ? 1 : 0));
}

int CsvModel::columnCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : m_data.columns;
}

QVariant CsvModel::data(const QModelIndex &index, int role) const
{
	if (!index.isValid()) {
		return {};
	}
	const QList<CsvData::Field> &row = m_data.rows.at(sourceRow(index.row()));
	const QString text = index.column() < row.size() ? row.at(index.column()).text : QString();
	if (role == Qt::DisplayRole || role == Qt::EditRole || role == Qt::ToolTipRole) {
		if (role == Qt::DisplayRole && text.contains(QLatin1Char('\n'))) {
			return QString(text).replace(QLatin1Char('\n'), QStringLiteral(" ⏎ "));
		}
		return role == Qt::ToolTipRole && text.size() < 40 ? QVariant() : QVariant(text);
	}
	if (role == Qt::TextAlignmentRole) {
		double v = 0;
		return toNumber(text, &v) ? QVariant(int(Qt::AlignRight | Qt::AlignVCenter)) : QVariant(int(Qt::AlignLeft | Qt::AlignVCenter));
	}
	return {};
}

QVariant CsvModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (role != Qt::DisplayRole) {
		return {};
	}
	if (orientation == Qt::Vertical) {
		return section + 1;
	}
	if (m_header && !m_data.rows.isEmpty() && section < m_data.rows.first().size()) {
		const QString name = m_data.rows.first().at(section).text;
		if (!name.isEmpty()) {
			return name;
		}
	}
	// A, B … Z, AA, AB … like a spreadsheet.
	QString name;
	for (int n = section + 1; n > 0; n = (n - 1) / 26) {
		name.prepend(QChar(QLatin1Char('A').unicode() + (n - 1) % 26));
	}
	return name;
}

Qt::ItemFlags CsvModel::flags(const QModelIndex &index) const
{
	return QAbstractTableModel::flags(index) | Qt::ItemIsEditable;
}

bool CsvModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
	if (role != Qt::EditRole || !index.isValid()) {
		return false;
	}
	if (value.toString() == data(index, Qt::EditRole).toString()) {
		return false;
	}
	emit cellEdited(sourceRow(index.row()), index.column(), value.toString());
	return true;
}

void CsvFilterModel::setFilter(const QString &text, int column)
{
	m_text = text;
	m_column = column;
	invalidateFilter();
}

bool CsvFilterModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
	const QString a = left.data(Qt::EditRole).toString();
	const QString b = right.data(Qt::EditRole).toString();
	double x = 0;
	double y = 0;
	const bool xn = toNumber(a, &x);
	const bool yn = toNumber(b, &y);
	if (xn && yn) {
		return x < y;
	}
	if (xn != yn) {
		return xn; // numbers before text
	}
	return QString::localeAwareCompare(a, b) < 0;
}

bool CsvFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
	if (m_text.isEmpty()) {
		return true;
	}
	const int columns = sourceModel()->columnCount(sourceParent);
	for (int c = 0; c < columns; ++c) {
		if (m_column >= 0 && c != m_column) {
			continue;
		}
		if (sourceModel()->index(sourceRow, c, sourceParent).data(Qt::EditRole).toString().contains(m_text, Qt::CaseInsensitive)) {
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// The view
// ---------------------------------------------------------------------------

CsvTableView::CsvTableView(CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	auto *bar = new QHBoxLayout;
	bar->setSpacing(6);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter rows"));
	m_filter->setClearButtonEnabled(true);
	m_column = new QComboBox(this);
	m_delimiter = new QComboBox(this);
	m_delimiter->addItem(tr("Comma"), QStringLiteral(","));
	m_delimiter->addItem(tr("Tab"), QStringLiteral("\t"));
	m_delimiter->addItem(tr("Semicolon"), QStringLiteral(";"));
	m_delimiter->addItem(tr("Pipe"), QStringLiteral("|"));
	m_header = new QCheckBox(tr("First row is the header"), this);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_filter, 1);
	bar->addWidget(m_column);
	bar->addWidget(m_delimiter);
	bar->addWidget(m_header);
	layout->addLayout(bar);

	m_model = new CsvModel(this);
	m_proxy = new CsvFilterModel(this);
	m_proxy->setSourceModel(m_model);
	m_table = new QTableView(this);
	m_table->setModel(m_proxy);
	m_table->setSortingEnabled(true);
	m_table->sortByColumn(-1, Qt::AscendingOrder);
	m_table->setAlternatingRowColors(true);
	m_table->setWordWrap(false);
	m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_table->horizontalHeader()->setSectionsMovable(true);
	m_table->horizontalHeader()->setDefaultSectionSize(140);
	m_table->verticalHeader()->setDefaultSectionSize(qMax(20, fontMetrics().height() + 8));
	m_table->setContextMenuPolicy(Qt::CustomContextMenu);
	m_table->installEventFilter(this);
	layout->addWidget(m_table, 1);
	layout->addWidget(m_info);

	// The delimiter from the file's name and content; the header when the first row is all text.
	const QString suffix = QFileInfo(source->filePath()).suffix().toLower();
	const QChar guess = CsvData::guessDelimiter(source->editor()->toPlainText(), suffix);
	m_delimiter->setCurrentIndex(qMax(0, m_delimiter->findData(QString(guess))));
	m_header->setChecked(true);

	connect(m_filter, &QLineEdit::textChanged, this, [this] {
		m_proxy->setFilter(m_filter->text(), m_column->currentIndex() - 1);
		updateInfo();
	});
	connect(m_column, &QComboBox::currentIndexChanged, this, [this] {
		m_proxy->setFilter(m_filter->text(), m_column->currentIndex() - 1);
		updateInfo();
	});
	connect(m_delimiter, &QComboBox::currentIndexChanged, this, &CsvTableView::reparse);
	connect(m_header, &QCheckBox::toggled, this, &CsvTableView::reparse);
	connect(m_model, &CsvModel::cellEdited, this, &CsvTableView::applyEdit);
	connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CsvTableView::updateInfo);
	connect(m_table, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		const QModelIndex index = m_table->indexAt(pos);
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy"), this, &CsvTableView::copySelection);
		if (index.isValid()) {
			const int row = m_model->sourceRow(m_proxy->mapToSource(index).row());
			menu.addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Show Row in the Source"), this, [this, row] {
				if (m_source && row < m_model->csv().lines.size()) {
					emit showLineRequested(m_source, m_model->csv().lines.at(row));
				}
			});
			const int column = m_proxy->mapToSource(index).column();
			menu.addAction(tr("Filter by This Value"), this, [this, index, column] {
				m_column->setCurrentIndex(column + 1);
				m_filter->setText(index.data(Qt::EditRole).toString());
			});
		}
		menu.addAction(tr("Fit Columns to Content"), this, [this] { m_table->resizeColumnsToContents(); });
		menu.exec(m_table->viewport()->mapToGlobal(pos));
	});

	m_timer.setSingleShot(true);
	m_timer.setInterval(300);
	connect(&m_timer, &QTimer::timeout, this, &CsvTableView::reparse);
	connect(source->editor()->document(), &QTextDocument::contentsChanged, this, [this] {
		if (!m_editing) {
			m_timer.start();
		}
	});
	connect(source, &QObject::destroyed, this, [this] { m_info->setText(tr("The source editor was closed; this table no longer changes.")); });
	reparse();
	// The header guess: a first row without numbers over a second row with some.
	const CsvData &d = m_model->csv();
	if (d.rows.size() > 1) {
		double v = 0;
		bool firstNumbers = false;
		bool secondNumbers = false;
		for (const auto &f : d.rows.at(0)) {
			firstNumbers = firstNumbers || toNumber(f.text, &v);
		}
		for (const auto &f : d.rows.at(1)) {
			secondNumbers = secondNumbers || toNumber(f.text, &v);
		}
		if (firstNumbers && secondNumbers) {
			m_header->setChecked(false);
		}
	}
	m_table->resizeColumnsToContents();
	for (int c = 0; c < m_model->columnCount(); ++c) {
		m_table->setColumnWidth(c, qBound(60, m_table->columnWidth(c) + 12, 360));
	}
}

QString CsvTableView::title() const
{
	return tr("Table %1").arg(m_source ? QFileInfo(m_source->filePath()).fileName() : QString());
}

QChar CsvTableView::delimiter() const
{
	const QString d = m_delimiter->currentData().toString();
	return d.isEmpty() ? QLatin1Char(',') : d.at(0);
}

void CsvTableView::reparse()
{
	if (!m_source) {
		return;
	}
	const int limit = 200000;
	CsvData data = CsvData::parse(m_source->editor()->toPlainText(), delimiter(), limit + 1);
	m_truncated = data.rows.size() > limit;
	if (m_truncated) {
		data.rows.removeLast();
		data.lines.removeLast();
	}
	// Keep the sort and the scroll position across edits.
	const int scroll = m_table->verticalScrollBar()->value();
	m_model->setData(data, m_header->isChecked());
	m_table->verticalScrollBar()->setValue(scroll);
	const int keep = m_column->currentIndex();
	m_column->blockSignals(true);
	m_column->clear();
	m_column->addItem(tr("All columns"));
	for (int c = 0; c < m_model->columnCount(); ++c) {
		m_column->addItem(m_model->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString());
	}
	m_column->setCurrentIndex(qBound(0, keep, m_column->count() - 1));
	m_column->blockSignals(false);
	updateInfo();
}

void CsvTableView::applyEdit(int sourceRow, int column, const QString &value)
{
	if (!m_source || m_source->editor()->isReadOnly()) {
		return;
	}
	const CsvData &d = m_model->csv();
	if (sourceRow >= d.rows.size()) {
		return;
	}
	QTextDocument *doc = m_source->editor()->document();
	QTextCursor c(doc);
	m_editing = true;
	c.beginEditBlock();
	const QList<CsvData::Field> &row = d.rows.at(sourceRow);
	if (column < row.size()) {
		c.setPosition(row.at(column).start);
		c.setPosition(row.at(column).end, QTextCursor::KeepAnchor);
		c.insertText(CsvData::quoted(value, delimiter()));
	} else {
		// A cell past the end of a short row: add the missing fields.
		c.setPosition(row.isEmpty() ? 0 : row.last().end);
		c.insertText(QString(column - int(row.size()) + 1, delimiter()) + CsvData::quoted(value, delimiter()));
	}
	c.endEditBlock();
	m_editing = false;
	reparse();
}

void CsvTableView::updateInfo()
{
	QString text = tr("%1 rows, %2 columns").arg(m_model->rowCount()).arg(m_model->columnCount());
	if (m_proxy->rowCount() != m_model->rowCount()) {
		text += QStringLiteral("  ·  ") + tr("%1 shown").arg(m_proxy->rowCount());
	}
	if (m_truncated) {
		text += QStringLiteral("  ·  ") + tr("only the first 200,000 rows");
	}
	// Numbers in the selection: count, sum and average.
	const QModelIndexList selected = m_table->selectionModel() ? m_table->selectionModel()->selectedIndexes() : QModelIndexList();
	if (selected.size() > 1) {
		double sum = 0;
		int numbers = 0;
		for (const QModelIndex &i : selected) {
			double v = 0;
			if (toNumber(i.data(Qt::EditRole).toString(), &v)) {
				sum += v;
				++numbers;
			}
		}
		text += QStringLiteral("  ·  ") + tr("%1 cells selected").arg(selected.size());
		if (numbers > 0) {
			text += QStringLiteral("  ·  ") + tr("Sum %1  Avg %2").arg(QLocale().toString(sum, 'g', 12), QLocale().toString(sum / numbers, 'g', 12));
		}
	}
	m_info->setText(text);
}

void CsvTableView::copySelection()
{
	QModelIndexList selected = m_table->selectionModel()->selectedIndexes();
	if (selected.isEmpty()) {
		return;
	}
	std::sort(selected.begin(), selected.end(), [](const QModelIndex &a, const QModelIndex &b) {
		return a.row() != b.row() ? a.row() < b.row() : a.column() < b.column();
	});
	// Tab-separated, so it pastes into a spreadsheet as cells.
	QString out;
	int row = selected.first().row();
	bool firstInRow = true;
	for (const QModelIndex &i : selected) {
		if (i.row() != row) {
			out += QLatin1Char('\n');
			row = i.row();
			firstInRow = true;
		}
		if (!firstInRow) {
			out += QLatin1Char('\t');
		}
		out += i.data(Qt::EditRole).toString().replace(QLatin1Char('\t'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QLatin1Char(' '));
		firstInRow = false;
	}
	QApplication::clipboard()->setText(out);
}

bool CsvTableView::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_table && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->matches(QKeySequence::Copy)) {
			copySelection();
			return true;
		}
		if (key->matches(QKeySequence::Find)) {
			m_filter->setFocus();
			m_filter->selectAll();
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}
