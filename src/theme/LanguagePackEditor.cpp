#include "theme/LanguagePackEditor.h"

#include "core/I18n.h"
#include "core/LanguagePack.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTranslator>
#include <QVBoxLayout>

namespace {
enum Column { English, Ryte, Yours };
}

LanguagePackEditor::LanguagePackEditor(QWidget *parent)
	: QDialog(parent)
	, m_language(I18n::effectiveLanguage())
{
	setWindowTitle(tr("Language Pack"));
	resize(980, 640);
	auto *layout = new QVBoxLayout(this);
	auto *intro = new QLabel(tr("Write your own wording for any text of RYTE in %1. Your changes are kept in a file of their own, so updates of RYTE never overwrite them; texts you didn't change keep RYTE's translation.")
								 .arg(I18n::displayName(m_language)),
		this);
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *row = new QHBoxLayout;
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search the English text or a translation"));
	m_search->setClearButtonEnabled(true);
	m_onlyMine = new QCheckBox(tr("Only my changes"), this);
	row->addWidget(m_search, 1);
	row->addWidget(m_onlyMine);
	layout->addLayout(row);

	m_table = new QTableWidget(this);
	m_table->setColumnCount(3);
	m_table->setHorizontalHeaderLabels({ tr("English"), tr("RYTE"), tr("Yours") });
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_table->verticalHeader()->hide();
	m_table->setWordWrap(true);
	layout->addWidget(m_table, 1);

	// Every text RYTE has: the English tables' keys are the same in every language.
	QMap<QString, QString> builtIn = LanguagePack::builtIn(m_language == QLatin1String("en") ? QStringLiteral("ko") : m_language);
	if (m_language == QLatin1String("en")) {
		for (auto it = builtIn.begin(); it != builtIn.end(); ++it) {
			it.value() = it.key();
		}
	}
	const QMap<QString, QString> mine = LanguagePack::loadOverrides(m_language);
	m_table->setRowCount(int(builtIn.size()));
	int r = 0;
	for (auto it = builtIn.constBegin(); it != builtIn.constEnd(); ++it, ++r) {
		auto *english = new QTableWidgetItem(it.key());
		english->setFlags(english->flags() & ~Qt::ItemIsEditable);
		auto *ryte = new QTableWidgetItem(it.value());
		ryte->setFlags(ryte->flags() & ~Qt::ItemIsEditable);
		m_table->setItem(r, English, english);
		m_table->setItem(r, Ryte, ryte);
		m_table->setItem(r, Yours, new QTableWidgetItem(mine.value(it.key())));
	}

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close, this);
	QPushButton *import = buttons->addButton(tr("Import…"), QDialogButtonBox::ActionRole);
	QPushButton *exportButton = buttons->addButton(tr("Export…"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		if (save()) {
			accept();
		}
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_search, &QLineEdit::textChanged, this, &LanguagePackEditor::filter);
	connect(m_onlyMine, &QCheckBox::toggled, this, &LanguagePackEditor::filter);
	connect(exportButton, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Export Language Pack Changes"), QStringLiteral("ryte-%1.json").arg(m_language), tr("JSON (*.json)"));
		if (path.isEmpty()) {
			return;
		}
		QJsonObject o;
		for (int i = 0; i < m_table->rowCount(); ++i) {
			if (!m_table->item(i, Yours)->text().isEmpty()) {
				o.insert(m_table->item(i, English)->text(), m_table->item(i, Yours)->text());
			}
		}
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) < 0) {
			QMessageBox::warning(this, tr("Export"), f.errorString());
		}
	});
	connect(import, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Import Language Pack Changes"), QString(), tr("JSON (*.json)"));
		QFile f(path);
		if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
			return;
		}
		const QJsonObject o = QJsonDocument::fromJson(f.read(16 * 1024 * 1024)).object();
		int used = 0;
		for (int i = 0; i < m_table->rowCount(); ++i) {
			const QJsonValue v = o.value(m_table->item(i, English)->text());
			if (v.isString()) {
				m_table->item(i, Yours)->setText(v.toString());
				++used;
			}
		}
		QMessageBox::information(this, tr("Import"), tr("%n text(s) taken from the file. Save to keep them.", nullptr, used));
	});
}

void LanguagePackEditor::filter()
{
	const QString needle = m_search->text().trimmed();
	for (int i = 0; i < m_table->rowCount(); ++i) {
		const bool mine = !m_table->item(i, Yours)->text().isEmpty();
		const bool match = needle.isEmpty() || m_table->item(i, English)->text().contains(needle, Qt::CaseInsensitive)
			|| m_table->item(i, Ryte)->text().contains(needle, Qt::CaseInsensitive) || m_table->item(i, Yours)->text().contains(needle, Qt::CaseInsensitive);
		m_table->setRowHidden(i, !match || (m_onlyMine->isChecked() && !mine));
	}
}

bool LanguagePackEditor::save()
{
	QMap<QString, QString> mine;
	for (int i = 0; i < m_table->rowCount(); ++i) {
		const QString text = m_table->item(i, Yours)->text();
		if (!text.isEmpty()) {
			mine.insert(m_table->item(i, English)->text(), text);
		}
	}
	QString error;
	if (!LanguagePack::saveOverrides(m_language, mine, &error)) {
		QMessageBox::warning(this, tr("Language Pack"), tr("Could not save: %1").arg(error));
		return false;
	}
	if (auto *own = dynamic_cast<LanguagePack::OverrideTranslator *>(qApp->findChild<QTranslator *>(QStringLiteral("ryteLanguageOverrides")))) {
		own->reload();
	}
	QMessageBox::information(this, tr("Language Pack"), tr("Saved. Menus and windows opened from now on use your wording; restart RYTE to see it everywhere."));
	return true;
}
