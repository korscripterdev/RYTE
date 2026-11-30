// Studios, the workspace, the active editor and settings.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "ui/MainWindow.h"


#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "ui/MainWindowPanels.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

void CommandSystem::addWorkspaceBuiltins()
{
	m_builtins << Builtin { QStringLiteral("STUDIO.SWITCH"), QT_TR_NOOP("Switch to the CODE, DEV or DESIGNER studio"),
		{ { QStringLiteral("studio"), QStringLiteral("choice"), true, QString(), { QStringLiteral("CODE"), QStringLiteral("DEV"), QStringLiteral("DESIGNER") } } },
		{ QStringLiteral("COMMAND.STUDIO.SWITCH.DESIGNER") }, false, QString(), [this](const CommandLine::Call &c) {
			m_window->switchStudio(c.args.value(0).toLower());
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("WORKSPACE.OPEN"), QT_TR_NOOP("Open a folder as the workspace, or a file in an editor"), { { QStringLiteral("path"), QStringLiteral("path") } },
		{ QStringLiteral("COMMAND.WORKSPACE.OPEN \"~/My Project\"") }, false, QString(), [this](const CommandLine::Call &c) {
			QString path = c.args.join(QLatin1Char(' '));
			if (path.startsWith(QLatin1String("~/"))) {
				path = QDir::homePath() + path.mid(1);
			}
			const QFileInfo info(path);
			if (!info.exists()) {
				return Result { false, tr("%1 doesn't exist").arg(path) };
			}
			if (info.isDir()) {
				m_window->openFolder(info.absoluteFilePath());
			} else {
				m_window->openFile(info.absoluteFilePath());
			}
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("EDITOR.GOTO.LINE"), QT_TR_NOOP("Move the cursor of the active editor to a line (and column)"),
		{ { QStringLiteral("line"), QStringLiteral("number") }, { QStringLiteral("column"), QStringLiteral("number"), false, QStringLiteral("1") } }, { QStringLiteral("COMMAND.EDITOR.GOTO.LINE 100") },
		false, QString(), [this](const CommandLine::Call &c) {
			CodeEditorTab *tab = m_window->currentCodeTab();
			if (!tab) {
				return Result { false, tr("No code editor is open") };
			}
			const int line = qBound(1, c.args.value(0).toInt(), tab->editor()->blockCount());
			tab->editor()->goToLine(line - 1, qMax(0, c.args.value(1).toInt() - 1));
			return Result { true, tr("Line %1").arg(line) };
		} };
	m_builtins << Builtin { QStringLiteral("EDITOR.INFO"), QT_TR_NOOP("Print the active editor's file, cursor, selection and whether it has unsaved changes"), {},
		{ QStringLiteral("COMMAND.EDITOR.INFO") }, false, QString(), [this](const CommandLine::Call &) {
			CodeEditorTab *tab = m_window->currentCodeTab();
			if (!tab) {
				return Result { false, tr("No code editor is open") };
			}
			const QTextCursor cur = tab->editor()->textCursor();
			return Result { true, tr("%1 — line %2, column %3, %4 selected, %5").arg(tab->filePath().isEmpty() ? tr("untitled") : QDir::toNativeSeparators(tab->filePath()))
						 .arg(cur.blockNumber() + 1).arg(cur.positionInBlock() + 1).arg(cur.selectedText().size())
						 .arg(tab->isModified() ? tr("unsaved changes") : tr("saved")) };
		} };

}

void CommandSystem::addSettingBuiltins()
{
	// Settings.
	m_builtins << Builtin { QStringLiteral("SETTING.GET"), QT_TR_NOOP("Print a setting's value, default and allowed values"), { { QStringLiteral("key"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.SETTING.GET editor.fontSize") }, false, QString(), [](const CommandLine::Call &c) {
			const Settings::Definition *d = Settings::definition(c.args.value(0));
			if (!d) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			QStringList options;
			for (const Settings::Option &o : d->options) {
				options << o.value;
			}
			const QString value = d->secret ? QStringLiteral("•••") : valueText(d->key);
			return Result { true, tr("%1 = %2 (%3; default %4%5)\n%6").arg(d->key, value, d->type, d->secret ? QStringLiteral("•••") : d->defaultValue.toString(),
							     options.isEmpty() ? QString() : tr("; one of %1").arg(options.join(QStringLiteral(", "))), Settings::displayDescription(*d)) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.SET"), QT_TR_NOOP("Change a setting (checked against its type and allowed values)"),
		{ { QStringLiteral("key"), QStringLiteral("text") }, { QStringLiteral("value"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.SETTING.SET editor.fontSize 16"), QStringLiteral("COMMAND.SETTING.SET editor.wordWrap on") },
		true, QT_TR_NOOP("COMMAND.SETTING.RESET, or SET the old value shown"), [](const CommandLine::Call &c) {
			const Settings::Definition *d = Settings::definition(c.args.value(0));
			if (!d) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			const QString raw = c.args.mid(1).join(QLatin1Char(' '));
			QVariant value;
			if (d->type == QLatin1String("bool")) {
				value = truthy(raw);
			} else if (d->type == QLatin1String("int") || d->type == QLatin1String("double")) {
				bool okNumber = false;
				const double n = raw.toDouble(&okNumber);
				if (!okNumber || (d->maximum > d->minimum && (n < d->minimum || n > d->maximum))) {
					return Result { false, tr("%1 takes a number from %2 to %3").arg(d->key).arg(d->minimum).arg(d->maximum) };
				}
				value = d->type == QLatin1String("int") ? QVariant(int(n)) : QVariant(n);
			} else if (d->type == QLatin1String("enum")) {
				const auto it = std::find_if(d->options.cbegin(), d->options.cend(), [&raw](const Settings::Option &o) { return o.value.compare(raw, Qt::CaseInsensitive) == 0; });
				if (it == d->options.cend()) {
					QStringList options;
					for (const Settings::Option &o : d->options) {
						options << o.value;
					}
					return Result { false, tr("%1 is one of: %2").arg(d->key, options.join(QStringLiteral(", "))) };
				}
				value = it->value;
			} else if (d->type == QLatin1String("list") || d->type == QLatin1String("json")) {
				QJsonParseError error;
				const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8(), &error);
				if (error.error != QJsonParseError::NoError) {
					return Result { false, tr("%1 takes JSON, like [\"a\", \"b\"]").arg(d->key) };
				}
				value = doc.toVariant();
			} else {
				value = raw;
			}
			const QString old = d->secret ? QStringLiteral("•••") : valueText(d->key);
			Settings::setValue(d->key, value);
			return Result { true, tr("%1: %2 → %3").arg(d->key, old, d->secret ? QStringLiteral("•••") : value.toString()) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.RESET"), QT_TR_NOOP("Put a setting back to its default"), { { QStringLiteral("key"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.SETTING.RESET editor.fontSize") }, true, QT_TR_NOOP("SET the old value again"), [](const CommandLine::Call &c) {
			if (!Settings::definition(c.args.value(0))) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			Settings::reset(c.args.value(0));
			return Result { true, tr("%1 is back to its default").arg(c.args.value(0)) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.LIST"), QT_TR_NOOP("List settings whose key contains the text"), { { QStringLiteral("filter"), QStringLiteral("text"), false } },
		{ QStringLiteral("COMMAND.SETTING.LIST editor.font") }, false, QString(), [](const CommandLine::Call &c) {
			QStringList out;
			for (const Settings::Definition &d : Settings::definitions()) {
				if (d.key.contains(c.args.value(0), Qt::CaseInsensitive)) {
					out << QStringLiteral("%1 = %2").arg(d.key, d.secret ? QStringLiteral("•••") : valueText(d.key));
				}
			}
			return Result { true, out.join(QLatin1Char('\n')) };
		} };

}
