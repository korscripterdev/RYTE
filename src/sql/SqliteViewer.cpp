#include "sql/SqliteViewer.h"

#include "theme/ThemeManager.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlRecord>
#include <QSqlTableModel>
#include <QTabWidget>
#include <QTableView>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {

QString quotedName(const QString &name)
{
	return QLatin1Char('"') + QString(name).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
}

} // namespace

bool SqliteViewer::isDatabase(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) && f.read(16) == QByteArray("SQLite format 3\0", 16);
}

SqliteViewer::SqliteViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_connection(QStringLiteral("ryte-sqlite-") + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	auto *split = new QSplitter(Qt::Horizontal, this);
	m_objects = new QTreeWidget(split);
	m_objects->setHeaderLabels({ tr("Table"), tr("Rows") });
	m_objects->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_objects->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_objects->header()->setStretchLastSection(false);
	m_tabs = new QTabWidget(split);
	m_tabs->setDocumentMode(true);

	const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);

	// Data
	auto *data = new QWidget(m_tabs);
	auto *dataLayout = new QVBoxLayout(data);
	dataLayout->setContentsMargins(0, 6, 0, 0);
	auto *dataBar = new QHBoxLayout;
	m_where = new QLineEdit(data);
	m_where->setPlaceholderText(tr("WHERE …  (e.g. age > 30 AND name LIKE 'K%'), Enter to apply"));
	m_where->setClearButtonEnabled(true);
	m_where->setFont(mono);
	m_edit = new QPushButton(tr("Edit"), data);
	m_edit->setCheckable(true);
	m_saveRows = new QPushButton(RYTE_THEME.icon(QStringLiteral("check")), tr("Save Changes"), data);
	m_revert = new QPushButton(RYTE_THEME.icon(QStringLiteral("undo")), tr("Revert"), data);
	dataBar->addWidget(m_where, 1);
	dataBar->addWidget(m_edit);
	dataBar->addWidget(m_saveRows);
	dataBar->addWidget(m_revert);
	dataLayout->addLayout(dataBar);
	m_rows = new QTableView(data);
	m_rows->setAlternatingRowColors(true);
	m_rows->setSortingEnabled(true);
	m_rows->setWordWrap(false);
	m_rows->verticalHeader()->setDefaultSectionSize(qMax(20, fontMetrics().height() + 8));
	dataLayout->addWidget(m_rows, 1);
	m_tabs->addTab(data, RYTE_THEME.icon(QStringLiteral("list-tree")), tr("Data"));

	// Structure
	m_structure = new QPlainTextEdit(m_tabs);
	m_structure->setReadOnly(true);
	m_structure->setFont(mono);
	m_tabs->addTab(m_structure, RYTE_THEME.icon(QStringLiteral("file-code")), tr("Structure"));

	// SQL
	auto *sql = new QSplitter(Qt::Vertical, m_tabs);
	auto *editorBox = new QWidget(sql);
	auto *editorLayout = new QVBoxLayout(editorBox);
	editorLayout->setContentsMargins(0, 6, 0, 0);
	m_sql = new QPlainTextEdit(editorBox);
	m_sql->setFont(mono);
	m_sql->setPlaceholderText(tr("SELECT * FROM table LIMIT 100;\n\nCtrl+Enter runs the statement at the cursor (or the selection)."));
	m_sql->installEventFilter(this);
	auto *run = new QPushButton(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accentText")), tr("Run (Ctrl+Enter)"), editorBox);
	run->setObjectName(QStringLiteral("Primary"));
	editorLayout->addWidget(m_sql, 1);
	editorLayout->addWidget(run, 0, Qt::AlignRight);
	m_results = new QTableView(sql);
	m_results->setAlternatingRowColors(true);
	m_results->setWordWrap(false);
	sql->addWidget(editorBox);
	sql->addWidget(m_results);
	sql->setSizes({ 160, 400 });
	m_tabs->addTab(sql, RYTE_THEME.icon(QStringLiteral("terminal")), tr("SQL"));

	split->addWidget(m_objects);
	split->addWidget(m_tabs);
	split->setStretchFactor(1, 3);
	split->setSizes({ 220, 700 });
	layout->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_status);

	connect(m_objects, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		if (item && !item->data(0, Qt::UserRole).toString().isEmpty()) {
			openTable(item->data(0, Qt::UserRole).toString(), item->data(0, Qt::UserRole + 1).toBool());
		}
	});
	connect(m_where, &QLineEdit::returnPressed, this, &SqliteViewer::applyFilter);
	connect(m_edit, &QPushButton::toggled, this, &SqliteViewer::setEditing);
	connect(m_saveRows, &QPushButton::clicked, this, &SqliteViewer::save);
	connect(m_revert, &QPushButton::clicked, this, [this] {
		if (m_table) {
			m_table->revertAll();
			emit modificationChanged(false);
		}
	});
	connect(run, &QPushButton::clicked, this, &SqliteViewer::runSql);

	QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
	db.setDatabaseName(m_path);
	if (!db.open()) {
		m_status->setText(tr("Could not open the database: %1").arg(db.lastError().text()));
		return;
	}
	setEditing(false);
	loadSchema();
}

SqliteViewer::~SqliteViewer()
{
	// Models hold queries on the connection: they go first.
	delete m_table;
	m_table = nullptr;
	delete m_resultModel;
	m_resultModel = nullptr;
	{
		QSqlDatabase db = QSqlDatabase::database(m_connection, false);
		db.close();
	}
	QSqlDatabase::removeDatabase(m_connection);
}

QString SqliteViewer::title() const
{
	return QFileInfo(m_path).fileName() + (isModified() ? QStringLiteral(" ●") : QString());
}

bool SqliteViewer::isModified() const
{
	return m_table && m_table->isDirty();
}

bool SqliteViewer::save()
{
	if (!m_table || !m_table->isDirty()) {
		return true;
	}
	if (!m_table->submitAll()) {
		QMessageBox::warning(this, tr("Save Changes"), tr("The database refused the changes: %1").arg(m_table->lastError().text()));
		return false;
	}
	m_status->setText(tr("Saved the changes to %1").arg(m_current));
	emit modificationChanged(false);
	emit titleChanged();
	loadSchema();
	return true;
}

void SqliteViewer::reload()
{
	loadSchema();
	if (!m_current.isEmpty() && m_table) {
		m_table->select();
	}
}

void SqliteViewer::loadSchema()
{
	QSqlDatabase db = QSqlDatabase::database(m_connection, false);
	const QString keep = m_current;
	m_objects->blockSignals(true);
	m_objects->clear();
	QHash<QString, QTreeWidgetItem *> groups;
	const auto group = [&](const QString &type) {
		if (!groups.contains(type)) {
			auto *g = new QTreeWidgetItem(m_objects);
			g->setText(0, type == QLatin1String("table") ? tr("Tables") : type == QLatin1String("view") ? tr("Views")
				: type == QLatin1String("index") ? tr("Indexes") : tr("Triggers"));
			g->setExpanded(type == QLatin1String("table") || type == QLatin1String("view"));
			g->setFlags(Qt::ItemIsEnabled);
			groups.insert(type, g);
		}
		return groups.value(type);
	};
	QSqlQuery q(db);
	q.exec(QStringLiteral("SELECT type, name, sql FROM sqlite_master WHERE name NOT LIKE 'sqlite_%' "
						  "ORDER BY CASE type WHEN 'table' THEN 0 WHEN 'view' THEN 1 WHEN 'index' THEN 2 ELSE 3 END, name"));
	QString schema;
	QTreeWidgetItem *select = nullptr;
	int tables = 0;
	while (q.next()) {
		const QString type = q.value(0).toString();
		const QString name = q.value(1).toString();
		schema += q.value(2).toString() + QStringLiteral(";\n\n");
		auto *item = new QTreeWidgetItem(group(type));
		item->setText(0, name);
		item->setToolTip(0, q.value(2).toString());
		if (type == QLatin1String("table") || type == QLatin1String("view")) {
			item->setData(0, Qt::UserRole, name);
			item->setData(0, Qt::UserRole + 1, type == QLatin1String("view"));
			item->setIcon(0, RYTE_THEME.icon(type == QLatin1String("table") ? QStringLiteral("list-tree") : QStringLiteral("eye")));
			QSqlQuery count(db);
			if (type == QLatin1String("table") && count.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(quotedName(name))) && count.next()) {
				item->setText(1, QLocale().toString(count.value(0).toLongLong()));
			}
			tables += type == QLatin1String("table");
			if (name == keep || (!select && keep.isEmpty())) {
				select = item;
			}
		} else {
			item->setFlags(Qt::ItemIsEnabled);
		}
	}
	m_structure->setPlainText(schema.trimmed());
	m_objects->blockSignals(false);
	m_status->setText(tr("%1 · %n table(s)", nullptr, tables).arg(QFileInfo(m_path).fileName()) + QStringLiteral("  ·  ") + QLocale().formattedDataSize(QFileInfo(m_path).size()));
	if (select) {
		m_objects->setCurrentItem(select);
	}
}

void SqliteViewer::openTable(const QString &name, bool view)
{
	if (m_table && m_table->isDirty()) {
		const auto answer = QMessageBox::question(this, tr("Unsaved Changes"), tr("Save the changes to %1 first?").arg(m_current),
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
		if (answer == QMessageBox::Cancel || (answer == QMessageBox::Save && !save())) {
			return;
		}
		m_table->revertAll();
	}
	delete m_table;
	m_table = new QSqlTableModel(this, QSqlDatabase::database(m_connection, false));
	m_table->setEditStrategy(QSqlTableModel::OnManualSubmit);
	m_table->setTable(name);
	connect(m_table, &QSqlTableModel::dataChanged, this, [this] {
		emit modificationChanged(true);
		emit titleChanged();
	});
	m_current = name;
	m_where->clear();
	m_table->select();
	m_rows->setModel(m_table);
	m_rows->resizeColumnsToContents();
	for (int c = 0; c < m_table->columnCount(); ++c) {
		m_rows->setColumnWidth(c, qBound(50, m_rows->columnWidth(c) + 10, 320));
	}
	m_edit->setEnabled(!view);
	m_edit->setChecked(false);
	setEditing(false);
	// The CREATE statement of this one first.
	QSqlQuery q(QSqlDatabase::database(m_connection, false));
	q.prepare(QStringLiteral("SELECT sql FROM sqlite_master WHERE name = ?"));
	q.addBindValue(name);
	if (q.exec() && q.next()) {
		m_structure->setPlainText(q.value(0).toString() + QLatin1Char(';'));
	}
	if (m_sql->toPlainText().trimmed().isEmpty()) {
		m_sql->setPlainText(QStringLiteral("SELECT * FROM %1 LIMIT 100;").arg(quotedName(name)));
	}
}

void SqliteViewer::applyFilter()
{
	if (!m_table) {
		return;
	}
	m_table->setFilter(m_where->text().trimmed());
	if (!m_table->select()) {
		m_status->setText(tr("Filter error: %1").arg(m_table->lastError().text()));
		return;
	}
	m_status->setText(m_where->text().trimmed().isEmpty() ? QString() : tr("Rows of %1 where %2").arg(m_current, m_where->text().trimmed()));
}

void SqliteViewer::setEditing(bool on)
{
	m_rows->setEditTriggers(on ? QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed
							   : QAbstractItemView::NoEditTriggers);
	m_saveRows->setVisible(on);
	m_revert->setVisible(on);
}

void SqliteViewer::runSql()
{
	QString text = m_sql->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	if (text.trimmed().isEmpty()) {
		// The statement around the cursor: from the ';' before it to the one after.
		const QString all = m_sql->toPlainText();
		const int at = m_sql->textCursor().position();
		int from = int(all.lastIndexOf(QLatin1Char(';'), qMax(0, at - 1)));
		if (from >= 0 && all.mid(from + 1, at - from - 1).trimmed().isEmpty() && at > 0) {
			from = int(all.lastIndexOf(QLatin1Char(';'), qMax(0, from - 1))); // the cursor is right after a ';'
		}
		int to = int(all.indexOf(QLatin1Char(';'), qMax(0, at - 1)));
		text = all.mid(from + 1, (to < 0 ? int(all.size()) : to) - from - 1);
	}
	text = text.trimmed();
	if (text.isEmpty()) {
		return;
	}
	QSqlDatabase db = QSqlDatabase::database(m_connection, false);
	QSqlQuery q(db);
	QElapsedTimer timer;
	timer.start();
	if (!q.exec(text)) {
		m_status->setText(tr("Error: %1").arg(q.lastError().text()));
		m_status->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
		return;
	}
	m_status->setStyleSheet(QString());
	if (q.isSelect()) {
		if (!m_resultModel) {
			m_resultModel = new QSqlQueryModel(this);
			m_results->setModel(m_resultModel);
		}
		m_resultModel->setQuery(std::move(q));
		while (m_resultModel->canFetchMore() && m_resultModel->rowCount() < 10000) {
			m_resultModel->fetchMore();
		}
		m_results->resizeColumnsToContents();
		m_status->setText(tr("%n row(s)", nullptr, m_resultModel->rowCount()) + (m_resultModel->canFetchMore() ? QStringLiteral("+") : QString())
			+ QStringLiteral("  ·  %1 ms").arg(timer.elapsed()));
	} else {
		m_status->setText(tr("%n row(s) changed", nullptr, q.numRowsAffected()) + QStringLiteral("  ·  %1 ms").arg(timer.elapsed()));
		loadSchema(); // CREATE, DROP, INSERT … change the list and the counts
		if (m_table) {
			m_table->select();
		}
	}
}

bool SqliteViewer::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_sql && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) {
			runSql();
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}
