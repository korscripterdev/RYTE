#include "dbclient/DbView.h"

#include "core/Secrets.h"
#include "data/CsvData.h"
#include "editor/CodeEditor.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"

#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include "ui/EmptyState.h"

#include <QPushButton>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTableView>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {

constexpr int NullRole = Qt::UserRole + 1;
constexpr int SchemaRole = Qt::UserRole + 2;
constexpr int TableRole = Qt::UserRole + 3;

QStandardItem *cell(const QVariant &value)
{
	auto *item = new QStandardItem;
	if (!value.isValid()) {
		item->setText(QStringLiteral("NULL"));
		item->setData(true, NullRole);
		item->setForeground(RYTE_THEME.theme().color("textMuted"));
		QFont f = item->font();
		f.setItalic(true);
		item->setFont(f);
	} else {
		QString text = value.toString();
		item->setToolTip(text.size() > 80 || text.contains(QLatin1Char('\n')) ? text.left(4000) : QString());
		item->setText(text);
	}
	return item;
}

} // namespace

DbView::DbView(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);

	auto *bar = new QHBoxLayout;
	m_connections = new QComboBox(this);
	m_connections->setMinimumWidth(260);
	auto *add = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("New Connection…"), this);
	auto *edit = new QPushButton(RYTE_THEME.icon(QStringLiteral("settings")), tr("Edit…"), this);
	auto *refresh = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Refresh"), this);
	refresh->setToolTip(tr("Read the schema again"));
	bar->addWidget(m_connections);
	bar->addWidget(add);
	bar->addWidget(edit);
	bar->addWidget(refresh);
	bar->addStretch(1);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_schema = new QTreeWidget(split);
	m_schema->setHeaderHidden(true);
	m_schema->setToolTip(tr("Double-click a table to show its rows"));

	auto *right = new QSplitter(Qt::Vertical, split);
	auto *editorBox = new QWidget(right);
	auto *editorLayout = new QVBoxLayout(editorBox);
	editorLayout->setContentsMargins(0, 0, 0, 0);
	m_sql = new CodeEditor(editorBox);
	m_sql->setLanguage(Languages::byId(QStringLiteral("sql")));
	m_sql->setMinimapVisible(false);
	m_sql->installEventFilter(this);
	editorLayout->addWidget(m_sql, 1);
	auto *runBar = new QHBoxLayout;
	auto *hint = new QLabel(tr("Ctrl+Enter runs the statement at the cursor (or the selection)."), editorBox);
	hint->setObjectName(QStringLiteral("Muted"));
	m_cancel = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Cancel"), editorBox);
	m_cancel->setEnabled(false);
	auto *run = new QPushButton(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accentText")), tr("Run (Ctrl+Enter)"), editorBox);
	run->setObjectName(QStringLiteral("Primary"));
	runBar->addWidget(hint, 1);
	runBar->addWidget(m_cancel);
	runBar->addWidget(run);
	editorLayout->addLayout(runBar);

	auto *gridBox = new QWidget(right);
	auto *gridLayout = new QVBoxLayout(gridBox);
	gridLayout->setContentsMargins(0, 0, 0, 0);
	m_model = new QStandardItemModel(this);
	m_grid = new QTableView(gridBox);
	m_grid->setModel(m_model);
	m_grid->setAlternatingRowColors(true);
	m_grid->setWordWrap(false);
	m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
	m_grid->verticalHeader()->setDefaultSectionSize(qMax(20, fontMetrics().height() + 8));
	m_grid->horizontalHeader()->setMaximumSectionSize(480);
	gridLayout->addWidget(m_grid, 1);
	auto *gridBar = new QHBoxLayout;
	m_save = new QPushButton(RYTE_THEME.icon(QStringLiteral("check")), tr("Save Changes"), gridBox);
	m_revert = new QPushButton(RYTE_THEME.icon(QStringLiteral("undo")), tr("Revert"), gridBox);
	auto *exportButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("download")), tr("Export CSV…"), gridBox);
	m_save->setEnabled(false);
	m_revert->setEnabled(false);
	gridBar->addStretch(1);
	gridBar->addWidget(exportButton);
	gridBar->addWidget(m_revert);
	gridBar->addWidget(m_save);
	gridLayout->addLayout(gridBar);

	right->addWidget(editorBox);
	right->addWidget(gridBox);
	right->setSizes({ 200, 420 });
	split->addWidget(m_schema);
	split->addWidget(right);
	split->setStretchFactor(1, 3);
	split->setSizes({ 240, 760 });
	layout->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	new EmptyState(m_grid, m_status, QStringLiteral("files"));

	connect(add, &QPushButton::clicked, this, [this] { editConnection(true); });
	connect(edit, &QPushButton::clicked, this, [this] { editConnection(false); });
	connect(refresh, &QPushButton::clicked, this, &DbView::loadSchema);
	connect(run, &QPushButton::clicked, this, &DbView::runAtCursor);
	connect(m_cancel, &QPushButton::clicked, this, [this] {
		if (m_client) {
			m_client->cancel();
		}
	});
	connect(m_save, &QPushButton::clicked, this, &DbView::save);
	connect(m_revert, &QPushButton::clicked, this, &DbView::revert);
	connect(exportButton, &QPushButton::clicked, this, &DbView::exportCsv);
	connect(m_connections, &QComboBox::activated, this, [this](int index) {
		const QString id = m_connections->itemData(index).toString();
		if (!m_client || m_client->info().id != id) {
			if (!askDiscard()) {
				fillConnections(m_client ? m_client->info().id : QString());
				return;
			}
			connectTo(id);
		}
	});
	connect(m_schema, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		if (!item->data(0, TableRole).toString().isEmpty()) {
			openTable(item->data(0, SchemaRole).toString(), item->data(0, TableRole).toString());
		}
	});
	connect(m_model, &QStandardItemModel::itemChanged, this, [this](QStandardItem *item) {
		if (m_filling) {
			return;
		}
		// Typed text is never NULL; Set to NULL records that one itself.
		markEdited(item->row(), item->column(), QVariant(item->text()));
	});
	connect(m_grid, &QTableView::customContextMenuRequested, this, [this](const QPoint &pos) {
		const QModelIndex index = m_grid->indexAt(pos);
		if (!index.isValid()) {
			return;
		}
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy"), this, [this, index] {
			QGuiApplication::clipboard()->setText(m_model->itemFromIndex(index)->data(NullRole).toBool() ? QString() : index.data().toString());
		});
		if (m_grid->editTriggers() != QAbstractItemView::NoEditTriggers) {
			menu.addAction(tr("Set to NULL"), this, [this, index] {
				{
					const QScopedValueRollback filling(m_filling, true);
					m_model->setItem(index.row(), index.column(), cell(QVariant()));
				}
				markEdited(index.row(), index.column(), QVariant());
			});
		}
		menu.exec(m_grid->viewport()->mapToGlobal(pos));
	});

	fillConnections(QString());
	if (m_connections->count() > 0) {
		connectTo(m_connections->itemData(0).toString());
	} else {
		setStatus(tr("Add a connection to a PostgreSQL or MySQL / MariaDB server with New Connection…"), false);
	}
}

DbView::~DbView()
{
	if (m_saving && m_client) {
		m_client->waitForIdle(15000); // closing right after Save: let the UPDATEs finish
	}
}

QString DbView::title() const
{
	return m_client ? tr("Database: %1").arg(m_client->info().name.isEmpty() ? m_client->info().label() : m_client->info().name) : tr("Database");
}

void DbView::setStatus(const QString &text, bool error)
{
	m_status->setText(text);
	m_status->setStyleSheet(error ? QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()) : QString());
}

void DbView::fillConnections(const QString &select)
{
	const QSignalBlocker block(m_connections);
	m_connections->clear();
	for (const DbConnectionInfo &c : DbConnectionInfo::loadAll()) {
		m_connections->addItem(c.kind == QLatin1String("mysql") ? QStringLiteral("MySQL · ") + c.label() : QStringLiteral("PostgreSQL · ") + c.label(), c.id);
	}
	const int at = m_connections->findData(select);
	if (at >= 0) {
		m_connections->setCurrentIndex(at);
	}
}

bool DbView::editConnection(bool create)
{
	QList<DbConnectionInfo> all = DbConnectionInfo::loadAll();
	const QString currentId = m_connections->currentData().toString();
	int index = -1;
	for (int i = 0; i < all.size() && !create; ++i) {
		if (all.at(i).id == currentId) {
			index = i;
		}
	}
	if (!create && index < 0) {
		create = true;
	}
	DbConnectionInfo info = create ? DbConnectionInfo() : all.at(index);
	if (create) {
		info.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		info.kind = QStringLiteral("postgres");
	}

	QDialog dialog(this);
	dialog.setWindowTitle(create ? tr("New Database Connection") : tr("Edit Database Connection"));
	auto *form = new QFormLayout(&dialog);
	auto *kind = new QComboBox(&dialog);
	kind->addItem(QStringLiteral("PostgreSQL"), QStringLiteral("postgres"));
	kind->addItem(QStringLiteral("MySQL / MariaDB"), QStringLiteral("mysql"));
	kind->setCurrentIndex(qMax(0, kind->findData(info.kind)));
	auto *name = new QLineEdit(info.name, &dialog);
	auto *host = new QLineEdit(info.host, &dialog);
	host->setPlaceholderText(tr("localhost"));
	auto *port = new QSpinBox(&dialog);
	port->setRange(0, 65535);
	port->setSpecialValueText(tr("Default"));
	port->setValue(info.port);
	auto *user = new QLineEdit(info.user, &dialog);
	auto *password = new QLineEdit(&dialog);
	password->setEchoMode(QLineEdit::Password);
	const bool hasPassword = !create && !Secrets::get(info.secretName()).isEmpty();
	password->setPlaceholderText(hasPassword ? tr("Saved in the %1 (type to change)").arg(Secrets::storeName())
											 : tr("Saved in the %1").arg(Secrets::storeName()));
	auto *database = new QLineEdit(info.database, &dialog);
	form->addRow(tr("Type"), kind);
	form->addRow(tr("Name"), name);
	form->addRow(tr("Host"), host);
	form->addRow(tr("Port"), port);
	form->addRow(tr("User"), user);
	form->addRow(tr("Password"), password);
	form->addRow(tr("Database"), database);
	auto *tool = new QLabel(&dialog);
	tool->setObjectName(QStringLiteral("Muted"));
	tool->setWordWrap(true);
	const auto updateTool = [kind, tool] {
		const QString path = DbClient::findTool(kind->currentData().toString());
		tool->setText(path.isEmpty() ? tr("Its command-line client (psql or mysql) was not found; install it to connect.") : tr("Connects with %1").arg(path));
	};
	updateTool();
	connect(kind, &QComboBox::currentIndexChanged, &dialog, updateTool);
	form->addRow(tool);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
	QPushButton *remove = nullptr;
	if (!create) {
		remove = buttons->addButton(tr("Delete Connection"), QDialogButtonBox::DestructiveRole);
	}
	form->addRow(buttons);
	bool removed = false;
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (remove) {
		connect(remove, &QPushButton::clicked, &dialog, [&] {
			if (QMessageBox::question(&dialog, tr("Delete Connection"), tr("Delete the connection %1? Its saved password is removed too.").arg(info.label()))
				== QMessageBox::Yes) {
				removed = true;
				dialog.accept();
			}
		});
	}
	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}
	if (removed) {
		Secrets::remove(info.secretName());
		all.removeAt(index);
		DbConnectionInfo::saveAll(all);
		if (m_client && m_client->info().id == info.id) {
			delete m_client;
			m_schema->clear();
			m_model->clear();
			m_result = DbResult();
			m_edits.clear();
			emit titleChanged();
		}
		fillConnections(QString());
		return false;
	}
	info.kind = kind->currentData().toString();
	info.name = name->text().trimmed();
	info.host = host->text().trimmed();
	info.port = port->value();
	info.user = user->text().trimmed();
	info.database = database->text().trimmed();
	if (!password->text().isEmpty() && !Secrets::set(info.secretName(), password->text())) {
		setStatus(tr("Could not save the password in the %1.").arg(Secrets::storeName()), true);
	}
	if (create) {
		all.append(info);
	} else {
		all[index] = info;
	}
	if (!DbConnectionInfo::saveAll(all)) {
		setStatus(tr("Could not save the connections."), true);
		return false;
	}
	fillConnections(info.id);
	if (askDiscard()) {
		connectTo(info.id);
	}
	return true;
}

void DbView::connectTo(const QString &id)
{
	for (const DbConnectionInfo &c : DbConnectionInfo::loadAll()) {
		if (c.id == id) {
			delete m_client;
			m_client = new DbClient(c, Secrets::get(c.secretName()), this);
			m_edits.clear();
			m_model->clear();
			m_result = DbResult();
			m_save->setEnabled(false);
			m_revert->setEnabled(false);
			emit titleChanged();
			emit modificationChanged(false);
			loadSchema();
			return;
		}
	}
}

void DbView::loadSchema()
{
	if (!m_client) {
		return;
	}
	setStatus(tr("Connecting to %1…").arg(m_client->info().label()), false);
	m_cancel->setEnabled(true);
	m_client->run(m_client->schemaSql(), [this](const DbResult &r) {
		m_cancel->setEnabled(m_client && m_client->isBusy());
		m_schema->clear();
		if (!r.error.isEmpty()) {
			setStatus(r.error, true);
			return;
		}
		QHash<QString, QTreeWidgetItem *> schemas;
		QHash<QString, QTreeWidgetItem *> tables;
		for (const QVariantList &row : r.rows) {
			const QString schema = row.value(0).toString();
			const QString table = row.value(1).toString();
			QTreeWidgetItem *&s = schemas[schema];
			if (!s) {
				s = new QTreeWidgetItem(m_schema, { schema });
				s->setIcon(0, RYTE_THEME.icon(QStringLiteral("folder")));
			}
			QTreeWidgetItem *&t = tables[schema + QLatin1Char('.') + table];
			if (!t) {
				t = new QTreeWidgetItem(s, { table });
				const bool view = row.value(2).toString().contains(QLatin1String("VIEW"));
				t->setIcon(0, RYTE_THEME.icon(view ? QStringLiteral("eye") : QStringLiteral("grid")));
				t->setData(0, SchemaRole, schema);
				t->setData(0, TableRole, table);
			}
			auto *column = new QTreeWidgetItem(t, { QStringLiteral("%1  %2").arg(row.value(3).toString(), row.value(4).toString()) });
			column->setForeground(0, RYTE_THEME.theme().color("textMuted"));
		}
		if (schemas.size() == 1) {
			m_schema->expandItem(schemas.begin().value());
		} else if (QTreeWidgetItem *pub = schemas.value(QStringLiteral("public"))) {
			m_schema->expandItem(pub);
		}
		setStatus(tr("Connected to %1: %n table(s)", nullptr, int(tables.size())).arg(m_client->info().label()), false);
	});
}

bool DbView::askDiscard()
{
	if (m_edits.isEmpty()) {
		return true;
	}
	return QMessageBox::question(this, tr("Unsaved Changes"), tr("Discard the %n changed cell(s)?", nullptr, int(m_edits.size()))) == QMessageBox::Yes;
}

bool DbView::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_sql && (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ControlModifier)) {
			if (event->type() == QEvent::ShortcutOverride) {
				event->accept();
			} else {
				runAtCursor();
			}
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}

void DbView::runAtCursor()
{
	QString sql = m_sql->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	if (sql.trimmed().isEmpty()) {
		sql = DbClient::statementAt(m_sql->toPlainText(), m_sql->textCursor().position(), m_client && m_client->info().kind == QLatin1String("mysql"));
	}
	if (!sql.trimmed().isEmpty()) {
		runSql(sql.trimmed());
	}
}

void DbView::openTable(const QString &schema, const QString &table)
{
	if (!m_client || !askDiscard()) {
		return;
	}
	const QString name = m_client->quoteIdentifier(schema) + QLatin1Char('.') + m_client->quoteIdentifier(table);
	const QString sql = QStringLiteral("SELECT * FROM %1 LIMIT 1000").arg(name);
	m_sql->setPlainText(sql + QLatin1Char(';'));
	runSql(sql, schema, table);
}

void DbView::runSql(const QString &sql, const QString &schema, const QString &table)
{
	if (!m_client) {
		setStatus(tr("Add a connection to a PostgreSQL or MySQL / MariaDB server with New Connection…"), true);
		return;
	}
	if (!askDiscard()) {
		return;
	}
	setStatus(tr("Running…"), false);
	m_cancel->setEnabled(true);
	m_client->run(sql, [this, schema, table](const DbResult &r) {
		if (table.isEmpty() || !r.error.isEmpty()) {
			showResult(r, {}, {}, {});
			return;
		}
		// The table's primary key decides whether its rows can be edited.
		m_client->run(m_client->primaryKeySql(schema, table), [this, r, schema, table](const DbResult &keys) {
			QStringList names;
			for (const QVariantList &row : keys.rows) {
				names << row.value(0).toString();
			}
			showResult(r, schema, table, names);
		});
	});
}

void DbView::showResult(const DbResult &r, const QString &schema, const QString &table, const QStringList &keys)
{
	m_cancel->setEnabled(m_client && m_client->isBusy());
	if (!r.error.isEmpty()) {
		setStatus(r.error, true);
		return;
	}
	m_result = r;
	m_tableSchema = schema;
	m_table = table;
	m_keys.clear();
	for (const QString &k : keys) {
		if (r.columns.contains(k)) {
			m_keys << k;
		}
	}
	if (m_keys.size() != keys.size()) {
		m_keys.clear();
	}
	m_edits.clear();
	{
		const QScopedValueRollback filling(m_filling, true);
		m_model->clear();
		m_model->setHorizontalHeaderLabels(r.columns);
		for (const QVariantList &row : r.rows) {
			QList<QStandardItem *> items;
			for (const QVariant &v : row) {
				items << cell(v);
			}
			m_model->appendRow(items);
		}
	}
	m_grid->resizeColumnsToContents();
	const bool editable = !m_keys.isEmpty();
	m_grid->setEditTriggers(editable ? QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed : QAbstractItemView::NoEditTriggers);
	m_save->setEnabled(false);
	m_revert->setEnabled(false);
	emit modificationChanged(false);
	QString text = r.columns.isEmpty() ? r.status : tr("%n row(s)", nullptr, int(r.rows.size()));
	if (r.truncated) {
		text += QStringLiteral(" · ") + tr("only the first %1 rows are shown").arg(DbClient::kMaxRows);
	}
	text += QStringLiteral(" · %1 ms").arg(r.elapsedMs);
	if (!table.isEmpty()) {
		text += QStringLiteral(" · ") + (editable ? tr("double-click a cell to edit it") : tr("read-only: the table has no primary key"));
	}
	setStatus(text, false);
}

bool DbView::save()
{
	if (m_edits.isEmpty() || !m_client || m_keys.isEmpty()) {
		return true;
	}
	// One UPDATE per changed row, all in one transaction.
	QMap<int, QList<int>> rows;
	for (auto it = m_edits.cbegin(); it != m_edits.cend(); ++it) {
		rows[it.key().first] << it.key().second;
	}
	const bool mysql = m_client->info().kind == QLatin1String("mysql");
	QStringList statements { mysql ? QStringLiteral("START TRANSACTION") : QStringLiteral("BEGIN") };
	const QString name = m_client->quoteIdentifier(m_tableSchema) + QLatin1Char('.') + m_client->quoteIdentifier(m_table);
	for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
		QStringList sets;
		for (int column : it.value()) {
			sets << m_client->quoteIdentifier(m_result.columns.at(column)) + QStringLiteral(" = ") + m_client->quoteLiteral(m_edits.value({ it.key(), column }));
		}
		QStringList where;
		for (const QString &key : std::as_const(m_keys)) {
			const QVariant v = m_result.rows.at(it.key()).value(int(m_result.columns.indexOf(key)));
			where << m_client->quoteIdentifier(key) + (v.isValid() ? QStringLiteral(" = ") + m_client->quoteLiteral(v) : QStringLiteral(" IS NULL"));
		}
		statements << QStringLiteral("UPDATE %1 SET %2 WHERE %3").arg(name, sets.join(QStringLiteral(", ")), where.join(QStringLiteral(" AND ")));
	}
	statements << QStringLiteral("COMMIT");
	// shortcut: values go back as text literals (the server casts them); binary (bytea / BLOB) columns can't be edited this way.
	const auto edits = m_edits;
	const int rowCount = int(rows.size());
	setStatus(tr("Saving…"), false);
	m_saving = true;
	m_client->run(statements.join(QStringLiteral(";\n")), [this, edits, rowCount](const DbResult &r) {
		m_saving = false;
		if (!r.error.isEmpty()) {
			setStatus(tr("Nothing was saved: %1").arg(r.error), true);
			return;
		}
		for (auto it = edits.cbegin(); it != edits.cend(); ++it) {
			m_result.rows[it.key().first][it.key().second] = it.value();
			if (QStandardItem *item = m_model->item(it.key().first, it.key().second)) {
				const QScopedValueRollback filling(m_filling, true);
				item->setBackground(QBrush());
			}
		}
		m_edits.clear();
		m_save->setEnabled(false);
		m_revert->setEnabled(false);
		emit modificationChanged(false);
		setStatus(tr("Saved %n row(s)", nullptr, rowCount), false);
	});
	return true;
}

void DbView::markEdited(int row, int column, const QVariant &value)
{
	if (row >= m_result.rows.size() || column >= m_result.columns.size()) {
		return;
	}
	const QVariant original = m_result.rows.at(row).value(column);
	const auto key = qMakePair(row, column);
	if (value.isValid() == original.isValid() && value.toString() == original.toString()) {
		m_edits.remove(key);
	} else {
		m_edits.insert(key, value);
	}
	if (QStandardItem *item = m_model->item(row, column)) {
		const QScopedValueRollback filling(m_filling, true);
		QColor changed = RYTE_THEME.theme().color("warning");
		changed.setAlpha(60);
		item->setBackground(m_edits.contains(key) ? QBrush(changed) : QBrush());
		if (value.isValid()) { // typed over a NULL: plain text again
			item->setData(false, NullRole);
			item->setFont(m_grid->font());
			item->setData(QVariant(), Qt::ForegroundRole);
		}
	}
	m_save->setEnabled(!m_edits.isEmpty());
	m_revert->setEnabled(!m_edits.isEmpty());
	emit modificationChanged(isModified());
}

void DbView::revert()
{
	const QScopedValueRollback filling(m_filling, true);
	for (auto it = m_edits.cbegin(); it != m_edits.cend(); ++it) {
		const QVariant original = m_result.rows.at(it.key().first).value(it.key().second);
		m_model->setItem(it.key().first, it.key().second, cell(original));
	}
	m_edits.clear();
	m_save->setEnabled(false);
	m_revert->setEnabled(false);
	m_grid->viewport()->update();
	emit modificationChanged(false);
}

void DbView::exportCsv()
{
	if (m_result.columns.isEmpty()) {
		return;
	}
	const QString path = QFileDialog::getSaveFileName(this, tr("Export CSV"), m_table.isEmpty() ? QStringLiteral("result.csv") : m_table + QStringLiteral(".csv"),
		tr("CSV files (*.csv)"));
	if (path.isEmpty()) {
		return;
	}
	QString text;
	const auto line = [&text](const QStringList &fields) {
		QStringList quoted;
		for (const QString &f : fields) {
			quoted << CsvData::quoted(f, QLatin1Char(','));
		}
		text += quoted.join(QLatin1Char(',')) + QLatin1Char('\n');
	};
	line(m_result.columns);
	for (int row = 0; row < m_model->rowCount(); ++row) {
		QStringList fields;
		for (int column = 0; column < m_model->columnCount(); ++column) {
			const QStandardItem *item = m_model->item(row, column);
			fields << (!item || item->data(NullRole).toBool() ? QString() : item->text()); // NULL is an empty field
		}
		line(fields);
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
		setStatus(tr("Could not write %1").arg(path), true);
		return;
	}
	setStatus(tr("Exported %n row(s) to %1", nullptr, m_model->rowCount()).arg(path), false);
}
