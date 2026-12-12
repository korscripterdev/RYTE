#include "ui/MainWindow.h"
#include "core/Workspace.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>

void MainWindow::workspaceTerminals(bool stop)
{
	if (stop) {
		for (const auto &terminal : std::as_const(m_workspaceTerminals)) if (terminal) terminal->stop();
		m_workspaceTerminals.clear(); return;
	}
	const auto folders = Workspace::folders();
	if (folders.isEmpty()) { notify(tr("Open a folder first."), Toast::Warning); return; }
	for (const auto &terminal : std::as_const(m_workspaceTerminals)) {
		if (terminal && terminal->isBusy()) { notify(tr("Stop the workspace terminal group before starting another."), Toast::Warning); return; }
	}
	bool ok = false;
	const QString command = QInputDialog::getMultiLineText(this, tr("Workspace: Run Command in Every Folder…"), tr("Command"), QString(), &ok);
	if (!ok || command.trimmed().isEmpty()) return;
	m_workspaceTerminals.clear();
	showBottomTab(TerminalTab);
	for (const auto &folder : folders) m_workspaceTerminals << m_terminal->runInNewTerminal(command, folder.path, folder.name.isEmpty() ? QDir(folder.path).dirName() : folder.name);
}

void MainWindow::terminalFavourites()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Terminal: Command Favourites…")); dialog.resize(680, 500);
	auto *layout = new QFormLayout(&dialog);
	auto *list = new QListWidget(&dialog);
	QVariantList entries = QSettings().value(QStringLiteral("terminal/commandFavourites")).toList();
	for (const auto &entry : entries) list->addItem(entry.toMap().value(QStringLiteral("name")).toString());
	layout->addRow(list);
	auto *name = new QLineEdit(&dialog);
	auto *folder = new QLineEdit(m_root, &dialog);
	auto *commands = new QPlainTextEdit(&dialog);
	layout->addRow(tr("Name"), name); layout->addRow(tr("Folder"), folder);
	layout->addRow(tr("Commands run in order; a failed command stops the chain."), commands);
	connect(list, &QListWidget::currentRowChanged, &dialog, [=, &entries](int row) {
		if (row < 0 || row >= entries.size()) return;
		const auto entry = entries.at(row).toMap();
		name->setText(entry.value(QStringLiteral("name")).toString()); folder->setText(entry.value(QStringLiteral("folder")).toString()); commands->setPlainText(entry.value(QStringLiteral("command")).toString());
	});
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
	auto *save = buttons->addButton(tr("Save"), QDialogButtonBox::ActionRole);
	auto *remove = buttons->addButton(tr("Delete"), QDialogButtonBox::ActionRole);
	auto *run = buttons->addButton(tr("Run"), QDialogButtonBox::ActionRole);
	layout->addRow(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(save, &QPushButton::clicked, &dialog, [=, &entries] {
		if (name->text().trimmed().isEmpty() || commands->toPlainText().trimmed().isEmpty()) return;
		QVariantMap entry{{QStringLiteral("name"),name->text().trimmed()},{QStringLiteral("folder"),folder->text()},{QStringLiteral("command"),commands->toPlainText()}};
		int index = -1;
		for (int i=0;i<entries.size();++i) if (entries[i].toMap().value(QStringLiteral("name")) == entry.value(QStringLiteral("name"))) { index=i; break; }
		if (index < 0) { entries << entry; list->addItem(name->text().trimmed()); } else entries[index] = entry;
		QSettings().setValue(QStringLiteral("terminal/commandFavourites"), entries);
	});
	connect(remove, &QPushButton::clicked, &dialog, [=, &entries] {
		const int row = list->currentRow(); if (row<0) return;
		entries.removeAt(row); delete list->takeItem(row); QSettings().setValue(QStringLiteral("terminal/commandFavourites"), entries);
	});
	connect(run, &QPushButton::clicked, &dialog, [=, this, &dialog] {
		if (commands->toPlainText().trimmed().isEmpty() || !QDir(folder->text()).exists()) return;
		QStringList chain;
		for (const auto &line : commands->toPlainText().split(QLatin1Char('\n'))) if (!line.trimmed().isEmpty()) chain << QStringLiteral("(") + line + QStringLiteral(")");
		showBottomTab(TerminalTab); m_terminal->runInNewTerminal(chain.join(QStringLiteral(" && ")), folder->text(), name->text());
		dialog.accept();
	});
	dialog.exec();
}
