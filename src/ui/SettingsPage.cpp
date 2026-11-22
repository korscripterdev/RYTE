#include "ui/SettingsPage.h"
#include "ui/FlowLayout.h"

#include "ai/AiClient.h"
#include "core/Hangul.h"
#include "ui/ImeText.h"

#include "core/I18n.h"
#include "core/Settings.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include "ui/ColorPicker.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

namespace {

constexpr int kControlWidth = 380;

// Up to kControlWidth, narrower in a narrow window (a fixed width pushed the page into a sideways scroll).
void fitWidth(QWidget *w)
{
	w->setMinimumWidth(160);
	w->setMaximumWidth(kControlWidth);
	w->setSizePolicy(QSizePolicy::Expanding, w->sizePolicy().verticalPolicy());
}

} // namespace

SettingsPage::SettingsPage(QWidget *parent)
	: EditorTab(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(24, 18, 24, 0);
	outer->setSpacing(10);

	// Header: search, scope and actions.
	auto *title = new QLabel(tr("Settings"), this);
	title->setObjectName(QStringLiteral("Heading"));
	auto *header = new QHBoxLayout;
	header->setSpacing(8);
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search settings (name, key or description; @modified for changed ones)"));
	m_search->setClearButtonEnabled(true);
	m_scope = new QComboBox(this);
	m_scope->addItem(tr("User"), QString());
	QStringList languageIds;
	for (const LanguageDef *lang : Languages::all()) {
		if (!lang->id.isEmpty() && !languageIds.contains(lang->id) && lang->id != QLatin1String("plaintext")) {
			languageIds << lang->id;
			m_scope->addItem(tr("Language: %1").arg(lang->name), lang->id);
		}
	}
	m_scope->setToolTip(tr("Settings can be overridden for a single language."));
	m_scope->setMaximumWidth(260);
	m_scope->setMaxVisibleItems(20);
	m_modifiedOnly = new QCheckBox(tr("Modified only"), this);
	auto *openJson = new QPushButton(tr("Open settings.json"), this);
	header->addWidget(title);
	header->addSpacing(12);
	header->addWidget(m_search, 1);
	header->addWidget(m_scope);
	header->addWidget(m_modifiedOnly);
	header->addWidget(openJson);
	outer->addLayout(header);

	// Display language (UI translations) sits above the schema settings.
	auto *languageRow = new QHBoxLayout;
	auto *languageLabel = new QLabel(tr("Display language"), this);
	auto *language = new QComboBox(this);
	language->addItem(tr("System default (%1)").arg(I18n::displayName(I18n::effectiveLanguage())), QString());
	for (const QString &code : I18n::availableLanguages()) {
		language->addItem(I18n::displayName(code), code);
	}
	language->setCurrentIndex(qMax(0, language->findData(I18n::configuredLanguage())));
	m_count = new QLabel(this);
	m_count->setObjectName(QStringLiteral("Muted"));
	languageRow->addWidget(languageLabel);
	languageRow->addWidget(language);
	languageRow->addStretch();
	languageRow->addWidget(m_count);
	outer->addLayout(languageRow);
	// The settings changed most recently, one click away.
	m_recentBar = new QWidget(this);
	outer->addWidget(m_recentBar);
	rebuildRecent();
	connect(language, &QComboBox::currentIndexChanged, this, [this, language] {
		I18n::setConfiguredLanguage(language->currentData().toString());
		if (QMessageBox::question(this, tr("Display language"), tr("Restart RYTE now to use the new language?")) == QMessageBox::Yes) {
			emit restartRequested();
		}
	});

	// Body: categories on the left, settings on the right.
	auto *split = new QSplitter(Qt::Horizontal, this);
	split->setChildrenCollapsible(false);
	m_categories = new QListWidget(split);
	m_categories->setObjectName(QStringLiteral("SettingsCategories"));
	m_categories->setFrameShape(QFrame::NoFrame);
	m_categories->setMinimumWidth(170);
	m_categories->setMaximumWidth(280);
	m_scroll = new QScrollArea(split);
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	rebuildRows();
	split->addWidget(m_categories);
	split->addWidget(m_scroll);
	split->setStretchFactor(1, 1);
	split->setSizes({ 210, 900 });
	outer->addWidget(split, 1);

	auto *filterTimer = new QTimer(this);
	filterTimer->setSingleShot(true);
	filterTimer->setInterval(120);
	connect(filterTimer, &QTimer::timeout, this, &SettingsPage::applyFilter);
	connect(m_search, &QLineEdit::textChanged, filterTimer, qOverload<>(&QTimer::start));
	connect(m_modifiedOnly, &QCheckBox::toggled, this, &SettingsPage::applyFilter);
	connect(m_scope, &QComboBox::currentIndexChanged, this, [this] {
		m_updating = true;
		for (Row &row : m_rows) {
			refreshRow(row);
		}
		m_updating = false;
		applyFilter();
	});
	connect(m_categories, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		if (QWidget *h = m_headers.value(item->data(Qt::UserRole).toString())) {
			m_scrollingFromList = true;
			m_scroll->verticalScrollBar()->setValue(h->y());
			m_scrollingFromList = false;
		}
	});
	// The category list follows the scroll position.
	connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, &SettingsPage::syncCategoryToScroll);
	connect(openJson, &QPushButton::clicked, this, [this] { emit openFileRequested(Settings::filePath()); });
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		QTimer::singleShot(0, this, &SettingsPage::rebuildRecent);
		if (m_updating) {
			return;
		}
		m_updating = true;
		for (Row &row : m_rows) {
			if (key.isEmpty() || row.key == key) {
				refreshRow(row);
			}
		}
		m_updating = false;
		if (m_modifiedOnly->isChecked()) {
			applyFilter();
		}
	});
	connect(Settings::notifier(), &Settings::Notifier::definitionsChanged, this, [this] {
		const int y = m_scroll->verticalScrollBar()->value();
		rebuildRows();
		applyFilter();
		m_scroll->verticalScrollBar()->setValue(y);
	});
	applyFilter();
}

void SettingsPage::rebuildRows()
{
	m_rows.clear();
	m_headers.clear();
	if (QWidget *old = m_scroll->takeWidget()) {
		old->deleteLater();
	}
	auto *content = new QWidget(m_scroll);
	auto *list = new QVBoxLayout(content);
	list->setContentsMargins(8, 0, 16, 24);
	list->setSpacing(2);
	buildRows(list);
	list->addStretch();
	m_scroll->setWidget(content);
	m_categories->clear();
	for (const QString &category : Settings::categories()) {
		auto *item = new QListWidgetItem(Settings::displayCategory(category), m_categories);
		item->setData(Qt::UserRole, category);
	}
}

QString SettingsPage::scope() const
{
	return m_scope->currentData().toString();
}

void SettingsPage::search(const QString &text)
{
	m_search->setText(text);
	applyFilter();
}

void SettingsPage::buildRows(QVBoxLayout *layout)
{
	const Theme &t = RYTE_THEME.theme();
	QString currentCategory;
	for (const Settings::Definition &def : Settings::definitions()) {
		if (def.category != currentCategory) {
			currentCategory = def.category;
			auto *heading = new QLabel(Settings::displayCategory(def.category));
			heading->setObjectName(QStringLiteral("Heading"));
			heading->setContentsMargins(0, 18, 0, 6);
			layout->addWidget(heading);
			m_headers.insert(def.category, heading);
		}
		Row row;
		row.key = def.key;
		row.category = def.category;
		row.perLanguage = def.perLanguage;
		const QString displayTitle = Settings::displayTitle(def);
		const QString displayDescription = Settings::displayDescription(def);
		row.haystack = (displayTitle + QLatin1Char(' ') + def.key + QLatin1Char(' ') + displayDescription + QLatin1Char(' ') + def.title
			+ QLatin1Char(' ') + def.description + QLatin1Char(' ') + Settings::displayCategory(def.category)).toLower();

		auto *w = new QFrame;
		w->setObjectName(QStringLiteral("SettingRow"));
		auto *v = new QVBoxLayout(w);
		v->setContentsMargins(12, 6, 12, 8);
		v->setSpacing(2);

		auto *top = new QHBoxLayout;
		top->setSpacing(6);
		auto *modified = new QLabel(QStringLiteral("●"), w);
		modified->setStyleSheet(QStringLiteral("color: %1;").arg(t.color("accent").name()));
		modified->setToolTip(tr("Modified"));
		auto *name = new QLabel(QStringLiteral("<b>%1</b>").arg(displayTitle.toHtmlEscaped()), w);
		auto *key = new QLabel(def.key, w);
		key->setObjectName(QStringLiteral("Muted"));
		key->setTextInteractionFlags(Qt::TextSelectableByMouse);
		// Name, key and badges wrap, so a long key never widens the page past the window.
		auto *label = new QWidget(w);
		auto *labelFlow = new FlowLayout(label, 6, 2);
		labelFlow->setContentsMargins(0, 0, 0, 0);
		labelFlow->addWidget(modified);
		labelFlow->addWidget(name);
		labelFlow->addWidget(key);
		if (def.perLanguage) {
			auto *badge = new QLabel(tr("per language"), w);
			badge->setObjectName(QStringLiteral("Muted"));
			badge->setToolTip(tr("Can be overridden for a single language with the scope selector."));
			labelFlow->addWidget(badge);
		}
		if (def.restart) {
			auto *badge = new QLabel(tr("requires restart"), w);
			badge->setStyleSheet(QStringLiteral("color: %1;").arg(t.color("warning").name()));
			labelFlow->addWidget(badge);
		}
		top->addWidget(label, 1);
		auto *where = new QToolButton(w);
		where->setIcon(RYTE_THEME.icon(QStringLiteral("eye")));
		where->setToolTip(tr("Where is this used? Shows the part of the window this setting changes."));
		where->setAutoRaise(true);
		where->setFixedSize(22, 22);
		top->addWidget(where);
		connect(where, &QToolButton::clicked, this, [this, k = def.key] { emit whereUsedRequested(k); });
		auto *reset = new QToolButton(w);
		reset->setIcon(RYTE_THEME.icon(QStringLiteral("undo")));
		reset->setToolTip(tr("Reset to default"));
		reset->setAutoRaise(true);
		reset->setFixedSize(22, 22);
		top->addWidget(reset);
		v->addLayout(top);

		if (!displayDescription.isEmpty()) {
			auto *desc = new QLabel(displayDescription, w);
			desc->setObjectName(QStringLiteral("Muted"));
			desc->setWordWrap(true);
			v->addWidget(desc);
		}

		row.widget = w;
		row.modified = modified;
		row.reset = reset;
		m_rows << row;
		Row &stored = m_rows.last();
		QWidget *control = createControl(stored);
		stored.control = control;
		auto *controlRow = new QHBoxLayout;
		controlRow->addWidget(control, 1);
		controlRow->addStretch();
		v->addLayout(controlRow);
		layout->addWidget(w);

		const QString k = def.key;
		connect(reset, &QToolButton::clicked, this, [this, k] { Settings::reset(k, scope()); });
		refreshRow(stored);
	}
}

QWidget *SettingsPage::createControl(Row &row)
{
	const Settings::Definition *def = Settings::definition(row.key);
	const QString key = row.key;
	auto commit = [this, key](const QVariant &value) {
		if (m_updating) {
			return;
		}
		m_updating = true;
		const bool wasSet = Settings::isModified(key, scope());
		const QVariant before = Settings::value(key, scope());
		Settings::setValue(key, value, scope());
		if (before != Settings::value(key, scope())) {
			emit settingCommitted(key, before, wasSet, scope());
		}
		m_updating = false;
		for (Row &r : m_rows) {
			if (r.key == key) {
				refreshRow(r);
			}
		}
		emit settingsChanged();
		if (const Settings::Definition *d = Settings::definition(key); d && d->restart
			&& QMessageBox::question(this, tr("Restart required"), tr("This setting takes effect after restarting RYTE. Restart now?")) == QMessageBox::Yes) {
			emit restartRequested();
		}
	};

	if (def->type == QLatin1String("bool")) {
		auto *box = new QCheckBox(tr("Enabled"));
		connect(box, &QCheckBox::toggled, this, [commit](bool on) { commit(on); });
		row.refresh = [this, box, key] { box->setChecked(Settings::value(key, scope()).toBool()); };
		return box;
	}
	if (def->type == QLatin1String("json")) {
		// Objects and arrays (extension settings): edited as JSON text.
		auto *edit = new QPlainTextEdit;
		fitWidth(edit);
		edit->setFixedHeight(qMax(72, edit->fontMetrics().lineSpacing() * 5 + 12));
		edit->setFont(RYTE_THEME.editorFont());
		auto *timer = new QTimer(edit);
		timer->setSingleShot(true);
		timer->setInterval(800);
		connect(edit, &QPlainTextEdit::textChanged, timer, [this, timer] {
			if (!m_updating) {
				timer->start();
			}
		});
		connect(timer, &QTimer::timeout, this, [commit, edit] {
			QJsonParseError error;
			const QJsonDocument doc = QJsonDocument::fromJson("[" + edit->toPlainText().toUtf8() + "]", &error);
			if (error.error == QJsonParseError::NoError && doc.array().size() == 1) {
				commit(doc.array().first().toVariant());
			}
		});
		row.refresh = [this, edit, key] {
			const QJsonValue v = QJsonValue::fromVariant(Settings::value(key, scope()));
			const QString text = v.isObject() ? QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Indented)).trimmed()
				: v.isArray() ? QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Indented)).trimmed()
							  : QString::fromUtf8(QJsonDocument(QJsonArray { v }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
			if (edit->toPlainText() != text) {
				edit->setPlainText(text);
			}
		};
		return edit;
	}
	if (def->type == QLatin1String("int")) {
		auto *spin = new QSpinBox;
		spin->setRange(int(def->minimum), def->maximum > def->minimum ? int(def->maximum) : 1000000);
		spin->setSingleStep(qMax(1, int(def->step)));
		spin->setFixedWidth(160);
		spin->setKeyboardTracking(false);
		connect(spin, &QSpinBox::valueChanged, this, [commit](int v) { commit(v); });
		row.refresh = [this, spin, key] { spin->setValue(Settings::value(key, scope()).toInt()); };
		return spin;
	}
	if (def->type == QLatin1String("double")) {
		auto *spin = new QDoubleSpinBox;
		spin->setRange(def->minimum, def->maximum > def->minimum ? def->maximum : 1000000.0);
		spin->setSingleStep(def->step > 0 ? def->step : 0.1);
		spin->setDecimals(def->step > 0 && def->step < 0.1 ? 2 : 1);
		spin->setFixedWidth(160);
		spin->setKeyboardTracking(false);
		connect(spin, &QDoubleSpinBox::valueChanged, this, [commit](double v) { commit(v); });
		row.refresh = [this, spin, key] { spin->setValue(Settings::value(key, scope()).toDouble()); };
		return spin;
	}
	if (def->type == QLatin1String("enum")) {
		auto *combo = new QComboBox;
		for (const Settings::Option &o : def->options) {
			combo->addItem(Settings::displayOption(o), o.value);
			const int i = combo->count() - 1;
			if (i < def->optionDescriptions.size() && !def->optionDescriptions.at(i).isEmpty()) {
				combo->setItemData(i, def->optionDescriptions.at(i), Qt::ToolTipRole);
			}
		}
		if (key == QLatin1String("ai.inlineSuggest.provider")) {
			// Providers added in AI Providers can be chosen too.
			for (const Ai::Provider &p : Ai::providers()) {
				if (combo->findData(p.id) < 0) {
					combo->addItem(p.name, p.id);
				}
			}
		}
		combo->setMinimumWidth(220);
		connect(combo, &QComboBox::currentIndexChanged, this, [commit, combo] { commit(combo->currentData()); });
		row.refresh = [this, combo, key] { combo->setCurrentIndex(qMax(0, combo->findData(Settings::value(key, scope()).toString()))); };
		return combo;
	}
	if (def->type == QLatin1String("font")) {
		auto *combo = new QComboBox;
		combo->setEditable(true);
		static const QStringList families = QFontDatabase::families();
		combo->addItem(QString());
		combo->addItems(families);
		fitWidth(combo);
		combo->lineEdit()->setPlaceholderText(tr("Default"));
		connect(combo->lineEdit(), &QLineEdit::editingFinished, this, [commit, combo] { commit(combo->currentText().trimmed()); });
		connect(combo, &QComboBox::activated, this, [commit, combo] { commit(combo->currentText().trimmed()); });
		row.refresh = [this, combo, key] { combo->setCurrentText(Settings::value(key, scope()).toString()); };
		return combo;
	}
	if (def->type == QLatin1String("color")) {
		auto *box = new QWidget;
		auto *h = new QHBoxLayout(box);
		h->setContentsMargins(0, 0, 0, 0);
		auto *swatch = new QToolButton(box);
		swatch->setFixedSize(28, 24);
		auto *edit = new QLineEdit(box);
		edit->setPlaceholderText(tr("Theme default"));
		edit->setFixedWidth(160);
		h->addWidget(swatch);
		h->addWidget(edit);
		const auto paint = [swatch, edit] {
			const QColor c = Theme::parseColor(edit->text().trimmed());
			swatch->setStyleSheet(c.isValid() ? QStringLiteral("QToolButton { background: %1; border-radius: 4px; }").arg(c.name(QColor::HexArgb))
											  : QStringLiteral("QToolButton { border: 1px dashed gray; border-radius: 4px; }"));
		};
		connect(edit, &QLineEdit::editingFinished, this, [commit, edit, paint] {
			paint();
			commit(edit->text().trimmed());
		});
		connect(swatch, &QToolButton::clicked, this, [this, commit, edit, paint] {
			const QColor start = Theme::parseColor(edit->text().trimmed());
			const QColor c = ColorPicker::getColor(start.isValid() ? start : QColor(Qt::white), this);
			if (c.isValid()) {
				edit->setText(c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb));
				paint();
				commit(edit->text());
			}
		});
		row.refresh = [this, edit, paint, key] {
			edit->setText(Settings::value(key, scope()).toString());
			paint();
		};
		return box;
	}
	if (def->type == QLatin1String("list")) {
		// One row per entry, edited in place, with a remove button, like VS Code's list settings.
		auto *box = new QFrame;
		box->setObjectName(QStringLiteral("ListEditor"));
		fitWidth(box);
		auto *v = new QVBoxLayout(box);
		v->setContentsMargins(4, 4, 4, 4);
		v->setSpacing(1);
		auto *rows = new QVBoxLayout;
		rows->setSpacing(1);
		v->addLayout(rows);
		auto *add = new QToolButton(box);
		add->setIcon(RYTE_THEME.icon(QStringLiteral("plus")));
		add->setText(tr("Add Item"));
		add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		v->addWidget(add, 0, Qt::AlignLeft);
		const auto items = [rows] {
			QStringList out;
			for (int i = 0; i < rows->count(); ++i) {
				if (auto *e = rows->itemAt(i)->widget()->findChild<QLineEdit *>(); e && !e->text().trimmed().isEmpty()) {
					out << e->text().trimmed();
				}
			}
			return out;
		};
		auto addRow = std::make_shared<std::function<QLineEdit *(const QString &)>>();
		*addRow = [box, rows, items, commit](const QString &text) {
			auto *row = new QWidget(box);
			auto *h = new QHBoxLayout(row);
			h->setContentsMargins(0, 0, 0, 0);
			h->setSpacing(2);
			auto *edit = new QLineEdit(text, row);
			edit->setPlaceholderText(tr("New entry"));
			auto *remove = new QToolButton(row);
			remove->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
			remove->setToolTip(tr("Remove"));
			h->addWidget(edit, 1);
			h->addWidget(remove);
			rows->addWidget(row);
			QObject::connect(edit, &QLineEdit::editingFinished, box, [items, commit] { commit(items()); });
			QObject::connect(remove, &QToolButton::clicked, box, [row, items, commit] {
				row->hide();
				row->deleteLater();
				row->setParent(nullptr);
				commit(items());
			});
			return edit;
		};
		connect(add, &QToolButton::clicked, box, [addRow] { (*addRow)(QString())->setFocus(); });
		row.refresh = [this, rows, items, addRow, key] {
			const QStringList value = Settings::value(key, scope()).toStringList();
			if (value == items()) {
				return; // the user's own edit coming back; keep their focus and empty rows
			}
			while (QLayoutItem *item = rows->takeAt(0)) {
				delete item->widget();
				delete item;
			}
			for (const QString &entry : value) {
				(*addRow)(entry);
			}
		};
		return box;
	}
	// string
	auto *edit = new QLineEdit;
	fitWidth(edit);
	if (def->secret) {
		edit->setEchoMode(QLineEdit::PasswordEchoOnEdit);
	}
	connect(edit, &QLineEdit::editingFinished, this, [commit, edit] { commit(edit->text()); });
	row.refresh = [this, edit, key] { edit->setText(Settings::value(key, scope()).toString()); };
	return edit;
}

void SettingsPage::refreshRow(Row &row)
{
	const bool wasUpdating = m_updating;
	m_updating = true;
	if (row.control) {
		row.control->setEnabled(scope().isEmpty() || row.perLanguage);
	}
	if (row.refresh) {
		row.refresh();
	}
	const bool modified = Settings::isModified(row.key, scope());
	row.modified->setVisible(modified);
	row.reset->setVisible(modified);
	m_updating = wasUpdating;
}

void SettingsPage::applyFilter()
{
	QString query = ImeText::liveText(m_search).trimmed().toLower();
	bool modifiedOnly = m_modifiedOnly->isChecked();
	if (query.contains(QLatin1String("@modified"))) {
		modifiedOnly = true;
		query.remove(QLatin1String("@modified"));
		query = query.trimmed();
	}
	const QStringList words = query.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	// Other words people use for the same thing ("글씨 크기" finds 글꼴 크기, "autosave" finds Auto Save),
	// and the query without spaces ("자동저장" finds 자동 저장).
	static const QHash<QString, QStringList> synonyms = {
		{ QStringLiteral("글씨"), { QStringLiteral("글꼴"), QStringLiteral("font") } },
		{ QStringLiteral("폰트"), { QStringLiteral("글꼴"), QStringLiteral("font") } },
		{ QStringLiteral("글자"), { QStringLiteral("글꼴"), QStringLiteral("문자"), QStringLiteral("font"), QStringLiteral("character") } },
		{ QStringLiteral("서체"), { QStringLiteral("글꼴"), QStringLiteral("font") } },
		{ QStringLiteral("자동완성"), { QStringLiteral("제안"), QStringLiteral("suggest"), QStringLiteral("intellisense"), QStringLiteral("completion") } },
		{ QStringLiteral("자동 완성"), { QStringLiteral("제안"), QStringLiteral("suggest") } },
		{ QStringLiteral("단축키"), { QStringLiteral("키"), QStringLiteral("key"), QStringLiteral("shortcut") } },
		{ QStringLiteral("다크"), { QStringLiteral("어두운"), QStringLiteral("dark"), QStringLiteral("테마"), QStringLiteral("theme") } },
		{ QStringLiteral("테마"), { QStringLiteral("theme"), QStringLiteral("색") } },
		{ QStringLiteral("색깔"), { QStringLiteral("색"), QStringLiteral("color") } },
		{ QStringLiteral("줄바꿈"), { QStringLiteral("줄 바꿈"), QStringLiteral("wrap") } },
		{ QStringLiteral("투명"), { QStringLiteral("불투명"), QStringLiteral("opacity") } },
		{ QStringLiteral("소리"), { QStringLiteral("bell"), QStringLiteral("sound"), QStringLiteral("벨") } },
		{ QStringLiteral("깃"), { QStringLiteral("git") } },
		{ QStringLiteral("깃허브"), { QStringLiteral("git") } },
		{ QStringLiteral("파이썬"), { QStringLiteral("python") } },
		{ QStringLiteral("터미널"), { QStringLiteral("terminal") } },
		{ QStringLiteral("콘솔"), { QStringLiteral("terminal"), QStringLiteral("터미널") } },
		{ QStringLiteral("알림"), { QStringLiteral("notification"), QStringLiteral("toast") } },
		{ QStringLiteral("팝업"), { QStringLiteral("notification"), QStringLiteral("알림"), QStringLiteral("popup") } },
		{ QStringLiteral("미니맵"), { QStringLiteral("minimap") } },
		{ QStringLiteral("탭"), { QStringLiteral("tab") } },
		{ QStringLiteral("글꼴"), { QStringLiteral("font") } },
		{ QStringLiteral("font"), { QStringLiteral("글꼴"), QStringLiteral("typeface") } },
		{ QStringLiteral("autosave"), { QStringLiteral("auto save"), QStringLiteral("autosave") } },
		{ QStringLiteral("colour"), { QStringLiteral("color") } },
		{ QStringLiteral("colours"), { QStringLiteral("colors") } },
		{ QStringLiteral("dark"), { QStringLiteral("theme") } },
		{ QStringLiteral("shortcut"), { QStringLiteral("key") } },
		{ QStringLiteral("shortcuts"), { QStringLiteral("key") } },
		{ QStringLiteral("autocomplete"), { QStringLiteral("suggest"), QStringLiteral("completion") } },
		{ QStringLiteral("intellisense"), { QStringLiteral("suggest") } },
		{ QStringLiteral("console"), { QStringLiteral("terminal") } },
		{ QStringLiteral("wordwrap"), { QStringLiteral("word wrap") } },
		{ QStringLiteral("linenumbers"), { QStringLiteral("line numbers") } },
		{ QStringLiteral("fontsize"), { QStringLiteral("font size") } },
		{ QStringLiteral("tabsize"), { QStringLiteral("tab size") } },
		{ QStringLiteral("popup"), { QStringLiteral("notification") } },
	};
	const auto matches = [](const Row &row, const QString &w) {
		if (Hangul::contains(row.haystack, w)) {
			return true;
		}
		const QString compact = QString(w).remove(QLatin1Char(' '));
		if (compact.size() >= 2 && QString(row.haystack).remove(QLatin1Char(' ')).contains(compact)) {
			return true;
		}
		for (const QString &other : synonyms.value(w)) {
			if (row.haystack.contains(other)) {
				return true;
			}
		}
		return false;
	};
	const bool languageScope = !scope().isEmpty();
	QHash<QString, int> perCategory;
	int shown = 0;
	for (Row &row : m_rows) {
		bool visible = true;
		for (const QString &w : words) {
			if (!matches(row, w)) {
				visible = false;
				break;
			}
		}
		if (visible && languageScope && !row.perLanguage) {
			visible = false;
		}
		if (visible && modifiedOnly && !Settings::isModified(row.key, scope())) {
			visible = false;
		}
		row.widget->setVisible(visible);
		if (visible) {
			++perCategory[row.category];
			++shown;
		}
	}
	for (auto it = m_headers.constBegin(); it != m_headers.constEnd(); ++it) {
		it.value()->setVisible(perCategory.value(it.key()) > 0);
	}
	for (int i = 0; i < m_categories->count(); ++i) {
		QListWidgetItem *item = m_categories->item(i);
		const int n = perCategory.value(item->data(Qt::UserRole).toString());
		item->setHidden(n == 0);
		item->setText(QStringLiteral("%1  (%2)").arg(Settings::displayCategory(item->data(Qt::UserRole).toString())).arg(n));
	}
	m_count->setText(tr("%n setting(s)", nullptr, shown));
}

void SettingsPage::syncCategoryToScroll()
{
	if (m_scrollingFromList) {
		return;
	}
	const int top = m_scroll->verticalScrollBar()->value() + 30;
	int best = -1;
	int bestY = -1;
	for (int i = 0; i < m_categories->count(); ++i) {
		QListWidgetItem *item = m_categories->item(i);
		QWidget *header = m_headers.value(item->data(Qt::UserRole).toString());
		if (!header || item->isHidden() || !header->isVisible()) {
			continue;
		}
		if (header->y() <= top && header->y() > bestY) {
			best = i;
			bestY = header->y();
		}
	}
	if (best < 0) {
		for (int i = 0; i < m_categories->count(); ++i) {
			if (!m_categories->item(i)->isHidden()) {
				best = i;
				break;
			}
		}
	}
	if (best >= 0 && best != m_categories->currentRow()) {
		const QSignalBlocker blocker(m_categories);
		m_categories->setCurrentRow(best);
		m_categories->scrollToItem(m_categories->item(best));
	}
}

// Chips for the settings changed last (QSettings "settings/recent", kept by MainWindow).
void SettingsPage::rebuildRecent()
{
	if (QLayout *old = m_recentBar->layout()) {
		QLayoutItem *item;
		while ((item = old->takeAt(0))) {
			delete item->widget();
			delete item;
		}
		delete old;
	}
	auto *layout = new QHBoxLayout(m_recentBar);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);
	const QStringList recent = QSettings().value(QStringLiteral("settings/recent")).toStringList();
	int shown = 0;
	for (const QString &key : recent) {
		const Settings::Definition *def = Settings::definition(key);
		if (!def || shown >= 5) {
			continue;
		}
		if (shown == 0) {
			auto *label = new QLabel(tr("Recently changed:"), m_recentBar);
			label->setObjectName(QStringLiteral("Muted"));
			layout->addWidget(label);
		}
		auto *chip = new QToolButton(m_recentBar);
		chip->setText(Settings::displayTitle(*def));
		chip->setToolTip(key);
		chip->setCursor(Qt::PointingHandCursor);
		layout->addWidget(chip);
		connect(chip, &QToolButton::clicked, this, [this, key] { search(key); });
		++shown;
	}
	layout->addStretch();
	m_recentBar->setVisible(shown > 0);
}
