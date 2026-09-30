#include "ui/SettingsPage.h"

#include "core/I18n.h"
#include "lsp/LanguageServers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QFrame *card(QVBoxLayout *parent, const QString &title, QFormLayout **form)
{
	auto *c = new QFrame;
	c->setObjectName(QStringLiteral("Card"));
	auto *layout = new QVBoxLayout(c);
	layout->setContentsMargins(18, 14, 18, 16);
	auto *heading = new QLabel(title, c);
	QFont f = heading->font();
	f.setBold(true);
	heading->setFont(f);
	layout->addWidget(heading);
	*form = new QFormLayout;
	(*form)->setHorizontalSpacing(24);
	(*form)->setVerticalSpacing(10);
	layout->addLayout(*form);
	parent->addWidget(c);
	return c;
}

} // namespace

SettingsPage::SettingsPage(QWidget *parent)
	: EditorTab(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	outer->addWidget(scroll);
	auto *content = new QWidget(scroll);
	scroll->setWidget(content);
	auto *root = new QVBoxLayout(content);
	root->setContentsMargins(32, 24, 32, 32);
	root->setSpacing(14);

	auto *title = new QLabel(tr("Settings"), content);
	title->setObjectName(QStringLiteral("Heading"));
	root->addWidget(title);
	auto *hint = new QLabel(tr("Visual settings (colors, fonts, corners, transparency, animation) live in the Theme Studio."), content);
	hint->setObjectName(QStringLiteral("Muted"));
	root->addWidget(hint);

	QSettings s;
	auto bindCheck = [this, &s](QFormLayout *form, const QString &key, const QString &label, bool def) {
		auto *box = new QCheckBox(label);
		box->setChecked(s.value(key, def).toBool());
		form->addRow(QString(), box);
		connect(box, &QCheckBox::toggled, this, [this, key](bool v) {
			QSettings().setValue(key, v);
			emit settingsChanged();
		});
	};

	QFormLayout *form = nullptr;
	card(root, tr("Language"), &form);
	auto *language = new QComboBox;
	language->addItem(tr("System default (%1)").arg(I18n::displayName(I18n::effectiveLanguage())), QString());
	for (const QString &code : I18n::availableLanguages()) {
		language->addItem(I18n::displayName(code), code);
	}
	language->setCurrentIndex(qMax(0, language->findData(I18n::configuredLanguage())));
	form->addRow(tr("Display language"), language);
	connect(language, &QComboBox::currentIndexChanged, this, [this, language] {
		I18n::setConfiguredLanguage(language->currentData().toString());
		if (QMessageBox::question(this, tr("Display language"), tr("Restart RYTE now to use the new language?")) == QMessageBox::Yes) {
			emit restartRequested();
		}
	});

	card(root, tr("Editor"), &form);
	auto *tabSize = new QSpinBox;
	tabSize->setRange(1, 16);
	tabSize->setValue(s.value(QStringLiteral("editor/tabSize"), 4).toInt());
	form->addRow(tr("Tab size"), tabSize);
	connect(tabSize, &QSpinBox::valueChanged, this, [this](int v) {
		QSettings().setValue(QStringLiteral("editor/tabSize"), v);
		emit settingsChanged();
	});
	bindCheck(form, QStringLiteral("editor/insertSpaces"), tr("Insert spaces when pressing Tab"), true);
	bindCheck(form, QStringLiteral("editor/wordWrap"), tr("Word wrap"), false);
	bindCheck(form, QStringLiteral("editor/autoClose"), tr("Auto-close brackets and quotes"), true);
	bindCheck(form, QStringLiteral("editor/indentGuides"), tr("Show indent guides"), true);
	bindCheck(form, QStringLiteral("editor/minimap"), tr("Show minimap"), true);
	bindCheck(form, QStringLiteral("editor/wordHighlight"), tr("Highlight occurrences of the word under the cursor"), true);
	bindCheck(form, QStringLiteral("editor/trimTrailingWhitespace"), tr("Trim trailing whitespace on save"), true);
	auto *autoSave = new QComboBox;
	autoSave->addItem(tr("Off"), QStringLiteral("off"));
	autoSave->addItem(tr("After a delay"), QStringLiteral("afterDelay"));
	autoSave->addItem(tr("When focus changes"), QStringLiteral("onFocusChange"));
	autoSave->setCurrentIndex(qMax(0, autoSave->findData(s.value(QStringLiteral("editor/autoSave"), QStringLiteral("off")).toString())));
	form->addRow(tr("Auto save"), autoSave);
	connect(autoSave, &QComboBox::currentIndexChanged, this, [this, autoSave] {
		QSettings().setValue(QStringLiteral("editor/autoSave"), autoSave->currentData());
		emit settingsChanged();
	});

	card(root, tr("Terminal"), &form);
	auto *shell = new QComboBox;
	shell->setEditable(true);
#ifdef Q_OS_WIN
	shell->addItems({ QString(), QStringLiteral("powershell.exe"), QStringLiteral("pwsh.exe") });
#else
	shell->addItems({ QString(), QStringLiteral("/bin/zsh"), QStringLiteral("/bin/bash") });
#endif
	shell->setCurrentText(s.value(QStringLiteral("terminal/shell")).toString());
	form->addRow(tr("Shell (empty = default)"), shell);
	connect(shell, &QComboBox::currentTextChanged, this, [](const QString &v) { QSettings().setValue(QStringLiteral("terminal/shell"), v); });

	card(root, tr("Language servers"), &form);
	bindCheck(form, QStringLiteral("lsp/autoInstall"), tr("Download language servers automatically on first use"), true);
	for (const ServerSpec &spec : LanguageServers::specs()) {
		auto *row = new QWidget;
		auto *rowLayout = new QHBoxLayout(row);
		rowLayout->setContentsMargins(0, 0, 0, 0);
		auto *path = new QLineEdit(s.value(QStringLiteral("lsp/%1/path").arg(spec.id)).toString(), row);
		path->setPlaceholderText(tr("Automatic"));
		auto *browse = new QPushButton(tr("Browse…"), row);
		rowLayout->addWidget(path, 1);
		rowLayout->addWidget(browse);
		form->addRow(spec.name, row);
		const QString key = QStringLiteral("lsp/%1/path").arg(spec.id);
		connect(path, &QLineEdit::editingFinished, this, [path, key] { QSettings().setValue(key, path->text().trimmed()); });
		connect(browse, &QPushButton::clicked, this, [this, path, key] {
			const QString file = QFileDialog::getOpenFileName(this, tr("Language server executable"));
			if (!file.isEmpty()) {
				path->setText(file);
				QSettings().setValue(key, file);
			}
		});
	}

	root->addStretch();
}
