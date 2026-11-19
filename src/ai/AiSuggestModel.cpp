#include "ai/AiSuggestModel.h"

#include "ai/AiClient.h"
#include "core/Settings.h"
#include "editor/InlineCompletion.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// The provider a choice in the list stands for ("chat" is the chat's provider).
Ai::Provider resolved(const QString &choice)
{
	const QString id = choice == QLatin1String("chat") ? Settings::stringValue("ai.chat.provider") : choice;
	Ai::Provider p = Ai::provider(id);
	return p.id == id ? p : Ai::Provider();
}

} // namespace

void AiSuggestModel::choose(QWidget *parent)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(tr("AI Inline Suggestion Model"));
	dialog.setMinimumWidth(480);
	auto *layout = new QVBoxLayout(&dialog);

	auto *autocomplete = new QCheckBox(tr("Autocomplete (suggestion list, ghost text and Tab completion)"), &dialog);
	autocomplete->setChecked(Settings::boolValue("editor.autocomplete.enabled"));
	auto *ghost = new QCheckBox(tr("Inline suggestions (ghost text)"), &dialog);
	ghost->setChecked(Settings::boolValue("editor.inlineSuggest.enabled"));
	layout->addWidget(autocomplete);
	layout->addWidget(ghost);

	auto *form = new QFormLayout;
	auto *provider = new QComboBox(&dialog);
	provider->addItem(tr("Off"), QStringLiteral("off"));
	const Ai::Provider chat = Ai::provider(Settings::stringValue("ai.chat.provider"));
	provider->addItem(tr("Same provider as the AI chat (%1)").arg(chat.name), QStringLiteral("chat"));
	for (const Ai::Provider &p : Ai::providers()) {
		provider->addItem(p.name, p.id);
	}
	provider->setCurrentIndex(qMax(0, provider->findData(Settings::stringValue("ai.inlineSuggest.provider"))));

	auto *modelRow = new QHBoxLayout;
	auto *model = new QComboBox(&dialog);
	model->setEditable(true);
	model->setInsertPolicy(QComboBox::NoInsert);
	model->lineEdit()->setPlaceholderText(tr("The chat's model for this provider"));
	model->setEditText(Settings::stringValue("ai.inlineSuggest.model"));
	auto *list = new QToolButton(&dialog);
	list->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	list->setToolTip(tr("List the provider's models"));
	modelRow->addWidget(model, 1);
	modelRow->addWidget(list);
	form->addRow(tr("Provider"), provider);
	form->addRow(tr("Model"), modelRow);
	layout->addLayout(form);

	auto *status = new QLabel(&dialog);
	status->setObjectName(QStringLiteral("Muted"));
	status->setWordWrap(true);
	layout->addWidget(status);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	layout->addWidget(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

	Ai::Client client;
	const auto describe = [&] {
		const QString choice = provider->currentData().toString();
		const bool on = choice != QLatin1String("off");
		model->setEnabled(on);
		list->setEnabled(on);
		if (!on) {
			status->setText(tr("AI inline suggestions are off. The offline engine, the language server and local suggestions still work."));
			return;
		}
		const Ai::Provider p = resolved(choice);
		if (p.id.isEmpty()) {
			status->setText(tr("This provider is not in Settings › AI › AI Providers."));
			return;
		}
		QStringList notes;
		Ai::Provider withModel = p;
		const QString typed = model->currentText().trimmed();
		withModel.model = typed.isEmpty() ? InlineCompletion::AiProvider::modelFor(p) : typed;
		notes << (withModel.model.isEmpty() ? tr("Type a model id or press the list button.") : tr("Suggestions will use %1 from %2.").arg(withModel.model, p.name));
		if (p.needsKey && Ai::apiKey(p).isEmpty()) {
			notes << tr("No API key for %1 yet: use AI: Set API Key… (or set %2).").arg(p.name, p.keyEnv);
		}
		if (p.id != QLatin1String("ollama")) {
			notes << tr("The code around the caret is sent to %1 while you type.").arg(p.name);
		}
		status->setText(notes.join(QLatin1Char('\n')));
	};
	QObject::connect(provider, &QComboBox::currentIndexChanged, &dialog, [&] {
		model->clear();
		model->setEditText(QString());
		describe();
	});
	QObject::connect(model, &QComboBox::editTextChanged, &dialog, [&] { describe(); });
	QObject::connect(list, &QToolButton::clicked, &dialog, [&] {
		const Ai::Provider p = resolved(provider->currentData().toString());
		if (p.id.isEmpty()) {
			return;
		}
		status->setText(tr("Asking %1 for its models…").arg(p.name));
		QPointer<QDialog> guard(&dialog);
		const QString choice = provider->currentData().toString();
		client.listModels(p, [&, guard, choice](const QStringList &models, const QString &error) {
			if (!guard || provider->currentData().toString() != choice) {
				return;
			}
			if (!error.isEmpty()) {
				status->setText(tr("Could not list models: %1").arg(error.left(160)));
				return;
			}
			const QString typed = model->currentText();
			model->clear();
			model->addItems(models);
			model->setEditText(typed);
			status->setText(tr("%1 models. Pick one, or type its id.").arg(models.size()));
			model->showPopup();
		});
	});
	describe();

	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	Settings::setValue(QStringLiteral("editor.autocomplete.enabled"), autocomplete->isChecked());
	Settings::setValue(QStringLiteral("editor.inlineSuggest.enabled"), ghost->isChecked());
	Settings::setValue(QStringLiteral("ai.inlineSuggest.provider"), provider->currentData().toString());
	Settings::setValue(QStringLiteral("ai.inlineSuggest.model"), model->currentText().trimmed());
}
