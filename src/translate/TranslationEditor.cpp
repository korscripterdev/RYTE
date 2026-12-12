#include "translate/TranslationEditor.h"

#include "ai/AiClient.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include "ui/EmptyState.h"

#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

constexpr int KeyRole = Qt::UserRole;
constexpr int FixedColumns = 2; // key, source
constexpr int BatchSize = 40;

} // namespace

TranslationEditor::TranslationEditor(const QString &root, const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *bar = new QHBoxLayout;
	auto *openButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("folder-open")), tr("Open…"), this);
	auto *openMenu = new QMenu(openButton);
	openMenu->addAction(tr("Translation File…"), this, [this] {
		const QString p = QFileDialog::getOpenFileName(this, tr("Translation File…"), m_root, tr("Translations (*.json *.arb *.po *.ts)"));
		if (!p.isEmpty()) {
			open(p);
		}
	});
	openMenu->addAction(tr("Folder of Translations…"), this, [this] {
		const QString p = QFileDialog::getExistingDirectory(this, tr("Folder of Translations…"), m_root);
		if (!p.isEmpty()) {
			open(p);
		}
	});
	openButton->setMenu(openMenu);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter"));
	m_filter->setClearButtonEnabled(true);
	m_onlyMissing = new QCheckBox(tr("Only missing"), this);
	m_ai = new QPushButton(RYTE_THEME.icon(QStringLiteral("sparkle")), tr("Fill Missing with AI"), this);
	m_ai->setToolTip(tr("Translates up to %1 missing strings of the selected language column with the AI chat's model").arg(BatchSize));
	m_save = new QPushButton(RYTE_THEME.icon(QStringLiteral("save")), tr("Save"), this);
	bar->addWidget(openButton);
	bar->addWidget(m_filter, 1);
	bar->addWidget(m_onlyMissing);
	bar->addWidget(m_ai);
	bar->addWidget(m_save);
	layout->addLayout(bar);

	m_table = new QTableWidget(this);
	m_table->setWordWrap(true);
	m_table->verticalHeader()->hide();
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
	m_table->horizontalHeader()->setStretchLastSection(true);
	layout->addWidget(m_table, 1);
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	new EmptyState(m_table, m_status, QStringLiteral("translate"));

	connect(m_filter, &QLineEdit::textChanged, this, &TranslationEditor::applyFilter);
	connect(m_onlyMissing, &QCheckBox::toggled, this, &TranslationEditor::applyFilter);
	connect(m_table, &QTableWidget::itemChanged, this, &TranslationEditor::edited);
	connect(m_ai, &QPushButton::clicked, this, &TranslationEditor::fillWithAi);
	connect(m_save, &QPushButton::clicked, this, [this] { save(); });
	if (!path.isEmpty()) {
		open(path);
	} else {
		m_status->setText(tr("Open a translation file (.json, .arb, .po, .ts) or the folder that holds them; the other languages next to it open too."));
	}
}

QString TranslationEditor::title() const
{
	return m_path.isEmpty() ? tr("Translations") : tr("Translations · %1").arg(QFileInfo(m_path).fileName());
}

bool TranslationEditor::isModified() const
{
	return std::any_of(m_set.files.cbegin(), m_set.files.cend(), [](const Translations::File &f) { return !f.changed.isEmpty(); });
}

void TranslationEditor::open(const QString &path)
{
	if (isModified() && QMessageBox::question(this, title(), tr("Discard the unsaved translations?")) != QMessageBox::Yes) {
		return;
	}
	m_path = path;
	m_set = Translations::open(path);
	if (!m_set.error.isEmpty()) {
		m_status->setText(tr("Could not open: %1").arg(m_set.error));
	}
	fill();
	emit titleChanged();
	emit modificationChanged(false);
}

void TranslationEditor::reload()
{
	if (!m_path.isEmpty()) {
		open(m_path);
	}
}

int TranslationEditor::fileOfColumn(int column) const
{
	int c = FixedColumns;
	for (int i = 0; i < m_set.files.size(); ++i) {
		if (i == m_set.reference) {
			continue;
		}
		if (c == column) {
			return i;
		}
		++c;
	}
	return -1;
}

void TranslationEditor::fill()
{
	m_filling = true;
	m_table->clear();
	QStringList headers { tr("Key"), m_set.reference >= 0 ? tr("Source (%1)").arg(m_set.files.at(m_set.reference).language) : tr("Source") };
	for (int i = 0; i < m_set.files.size(); ++i) {
		if (i != m_set.reference) {
			headers << m_set.files.at(i).language;
		}
	}
	m_table->setColumnCount(headers.size());
	m_table->setHorizontalHeaderLabels(headers);
	m_table->setRowCount(m_set.keys.size());
	const QColor missingColor = [] {
		QColor c = RYTE_THEME.theme().color("warning");
		c.setAlpha(45);
		return c;
	}();
	for (int row = 0; row < m_set.keys.size(); ++row) {
		const QString &key = m_set.keys.at(row);
		auto *keyItem = new QTableWidgetItem(QString(key).replace(QChar(0x1f), QLatin1Char('.')).section(QChar(0x04), 0, 0));
		keyItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		keyItem->setData(KeyRole, key);
		m_table->setItem(row, 0, keyItem);
		auto *source = new QTableWidgetItem(m_set.source(key));
		source->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		m_table->setItem(row, 1, source);
		for (int col = FixedColumns; col < headers.size(); ++col) {
			const Translations::File &f = m_set.files.at(fileOfColumn(col));
			auto *item = new QTableWidgetItem(f.values.value(key));
			if (f.readOnly.contains(key)) {
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
				item->setToolTip(tr("Plural forms: edit them in the file"));
			}
			if (Translations::missing(f, key)) {
				item->setBackground(missingColor);
			}
			m_table->setItem(row, col, item);
		}
	}
	// Key and source narrower; the languages share the rest.
	m_table->setColumnWidth(0, 200);
	m_table->setColumnWidth(1, 260);
	for (int col = FixedColumns; col < headers.size(); ++col) {
		m_table->setColumnWidth(col, 220);
	}
	if (m_set.files.size() && m_set.files.first().format != Translations::Format::Json && m_set.files.first().format != Translations::Format::Arb) {
		m_table->setColumnHidden(0, m_set.keys.isEmpty() || std::none_of(m_set.keys.cbegin(), m_set.keys.cend(), [](const QString &k) { return k.contains(QChar(0x04)); }));
	}
	m_filling = false;
	applyFilter();
	updateStatus();
}

void TranslationEditor::applyFilter()
{
	const QString filter = m_filter->text().trimmed();
	const bool onlyMissing = m_onlyMissing->isChecked();
	for (int row = 0; row < m_table->rowCount(); ++row) {
		bool match = filter.isEmpty();
		bool missing = false;
		for (int col = 0; col < m_table->columnCount(); ++col) {
			const QTableWidgetItem *item = m_table->item(row, col);
			if (!item) {
				continue;
			}
			match = match || item->text().contains(filter, Qt::CaseInsensitive);
			missing = missing || (col >= FixedColumns && item->text().trimmed().isEmpty());
		}
		m_table->setRowHidden(row, !match || (onlyMissing && !missing));
	}
}

void TranslationEditor::edited(QTableWidgetItem *item)
{
	if (m_filling || item->column() < FixedColumns) {
		return;
	}
	const int fi = fileOfColumn(item->column());
	if (fi < 0) {
		return;
	}
	Translations::File &f = m_set.files[fi];
	const QString key = m_table->item(item->row(), 0)->data(KeyRole).toString();
	if (f.values.value(key) == item->text()) {
		return;
	}
	const bool wasModified = isModified();
	f.values.insert(key, item->text());
	f.changed.insert(key);
	m_filling = true;
	item->setBackground(item->text().trimmed().isEmpty() ? QBrush(QColor(RYTE_THEME.theme().color("warning").red(), RYTE_THEME.theme().color("warning").green(), RYTE_THEME.theme().color("warning").blue(), 45)) : QBrush());
	m_filling = false;
	if (!wasModified) {
		emit modificationChanged(true);
	}
	updateStatus();
}

void TranslationEditor::updateStatus()
{
	QStringList parts;
	for (int i = 0; i < m_set.files.size(); ++i) {
		if (i == m_set.reference) {
			continue;
		}
		const Translations::File &f = m_set.files.at(i);
		int missing = 0;
		for (const QString &k : m_set.keys) {
			missing += Translations::missing(f, k);
		}
		parts << QStringLiteral("%1 %2").arg(f.language).arg(missing ? tr("%n missing", nullptr, missing) : tr("complete"));
	}
	if (!m_set.files.isEmpty()) {
		m_status->setText(tr("%n string(s)", nullptr, int(m_set.keys.size())) + QStringLiteral(" · ") + parts.join(QStringLiteral(" · ")));
	}
	m_save->setEnabled(isModified());
}

bool TranslationEditor::save()
{
	QStringList failed;
	for (Translations::File &f : m_set.files) {
		QString error;
		if (!Translations::save(f, &error)) {
			failed << QStringLiteral("%1: %2").arg(QFileInfo(f.path).fileName(), error);
		}
	}
	if (!failed.isEmpty()) {
		QMessageBox::warning(this, title(), tr("Could not save:\n%1").arg(failed.join(QLatin1Char('\n'))));
		return false;
	}
	emit modificationChanged(false);
	updateStatus();
	return true;
}

void TranslationEditor::fillWithAi()
{
	if (m_client && m_client->busy()) {
		m_client->abort();
		return;
	}
	const int column = m_table->currentColumn();
	const int fi = fileOfColumn(column);
	if (fi < 0) {
		m_status->setText(tr("Click a cell in the language column to fill first."));
		return;
	}
	Ai::Provider provider = Ai::provider(Settings::stringValue("ai.chat.provider"));
	if (provider.model.isEmpty()) {
		m_status->setText(tr("Choose a model in the AI chat first (AI › AI Chat)."));
		return;
	}
	if (provider.needsKey && Ai::apiKey(provider).isEmpty()) {
		m_status->setText(tr("%1 needs an API key: run AI: Set API Key… first.").arg(provider.name));
		return;
	}
	const Translations::File &f = m_set.files.at(fi);
	QJsonObject strings;
	QHash<QString, int> rows;
	for (int row = 0; row < m_table->rowCount() && strings.size() < BatchSize; ++row) {
		const QString key = m_table->item(row, 0)->data(KeyRole).toString();
		const QString source = m_set.source(key);
		if (m_table->isRowHidden(row) || !Translations::missing(f, key) || f.readOnly.contains(key) || source.trimmed().isEmpty()) {
			continue;
		}
		const QString id = QString::number(row);
		strings.insert(id, source);
		rows.insert(id, row);
	}
	if (strings.isEmpty()) {
		m_status->setText(tr("Nothing is missing in %1.").arg(f.language));
		return;
	}
	if (!m_client) {
		m_client = new Ai::Client(this);
	}
	disconnect(m_client, nullptr, this, nullptr);
	auto answer = QSharedPointer<QString>::create();
	connect(m_client, &Ai::Client::textDelta, this, [answer](const QString &t) { *answer += t; });
	connect(m_client, &Ai::Client::failed, this, [this](const QString &error) {
		m_ai->setText(tr("Fill Missing with AI"));
		m_status->setText(tr("The AI request failed: %1").arg(error));
	});
	const QString language = f.language;
	connect(m_client, &Ai::Client::finished, this, [this, answer, rows, column, language] {
		m_ai->setText(tr("Fill Missing with AI"));
		const int open = answer->indexOf(QLatin1Char('{')), close = answer->lastIndexOf(QLatin1Char('}'));
		const QJsonObject result = open >= 0 && close > open ? QJsonDocument::fromJson(answer->mid(open, close - open + 1).toUtf8()).object() : QJsonObject();
		int filled = 0;
		for (auto it = result.begin(); it != result.end(); ++it) {
			const QString text = it.value().toString();
			if (rows.contains(it.key()) && !text.trimmed().isEmpty()) {
				m_table->item(rows.value(it.key()), column)->setText(text); // goes through edited()
				++filled;
			}
		}
		m_status->setText(filled ? tr("Filled %n string(s) in %1. Check them, then Save; press again for more.", nullptr, filled).arg(language)
								 : tr("The answer had no translations I could read."));
		updateStatus();
	});
	Ai::Options o;
	o.system = QStringLiteral("You translate the user-interface strings of a software application. Answer with one JSON object only, no code fence, no comments.");
	o.temperature = 0.2;
	o.maxTokens = 8192;
	// Built by concatenation: the text itself mentions %1-style placeholders.
	const QString prompt = QStringLiteral("Translate each value into the language with the locale code \"") + language
		+ QStringLiteral("\". Keep placeholders and markup exactly as they are: numbered ones like %1, %n, %s, %d, {name}, {{name}}, <tags>, &amp; entities, "
						 "\\n line breaks, leading and trailing spaces, and keyboard accelerators such as &File. Use the usual terms of software in that language and keep it "
						 "as short as the source. Answer with a JSON object that maps each id to its translation.\n\n")
		+ QString::fromUtf8(QJsonDocument(strings).toJson(QJsonDocument::Indented));
	m_ai->setText(tr("Stop"));
	m_status->setText(tr("Asking %1 to translate %n string(s)…", nullptr, int(strings.size())).arg(provider.name));
	m_client->send(provider, Ai::requestBody(provider, { Ai::Message { QStringLiteral("user"), prompt } }, {}, o));
}
