// The reversing workspace's debugger: runs the binary under lldb-dap (or GDB's DAP mode) and
// follows it in the disassembly, with breakpoints on instructions, instruction steps, registers
// and the call stack. Keys as in IDA: F2 breakpoint, F9 run, F7 step into, F8 step over,
// Ctrl+F7 run to return, Ctrl+F2 stop.
#include "reverse/ReverseView.h"

#include "debug/DapClient.h"
#include "debug/DebugManager.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int kAddressRole = Qt::UserRole;

quint64 parseAddress(const QString &text, bool *ok)
{
	// "0x100000484", or a register value with a type ("0x0000000100000484 crackme`main")
	return text.trimmed().section(QLatin1Char(' '), 0, 0).section(QLatin1Char('-'), 0, 0).toULongLong(ok, 0);
}

} // namespace

QWidget *ReverseView::buildDebugPanel()
{
	auto *panel = new QWidget(this);
	auto *v = new QVBoxLayout(panel);
	v->setContentsMargins(8, 4, 8, 4);
	v->setSpacing(4);
	auto *row = new QHBoxLayout;
	row->setSpacing(2);
	const auto button = [&](const QString &text, const QString &tip, void (ReverseView::*fn)()) {
		auto *b = new QToolButton(panel);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, fn);
		row->addWidget(b);
		return b;
	};
	m_debugRun = button(tr("Run (F9)"), tr("Start, or continue to the next breakpoint"), &ReverseView::debugContinue);
	m_debugControls << button(tr("Step Into (F7)"), tr("One instruction, into calls"), &ReverseView::debugStepInto);
	m_debugControls << button(tr("Step Over (F8)"), tr("One instruction, over calls"), &ReverseView::debugStepOver);
	m_debugControls << button(tr("Run to Return (Ctrl+F7)"), tr("Until the current function returns"), &ReverseView::debugStepOut);
	m_debugControls << button(tr("Pause"), tr("Stop where the program is now"), &ReverseView::debugPause);
	m_debugControls << button(tr("Stop (Ctrl+F2)"), tr("End the program"), &ReverseView::debugStop);
	row->addSpacing(12);
	m_debugArgs = new QLineEdit(panel);
	m_debugArgs->setPlaceholderText(tr("Arguments for the program"));
	m_debugArgs->setClearButtonEnabled(true);
	row->addWidget(m_debugArgs, 1);
	m_debugState = new QLabel(panel);
	row->addWidget(m_debugState);
	v->addLayout(row);

	auto *split = new QSplitter(Qt::Horizontal, panel);
	QFont mono = RYTE_THEME.editorFont();
	mono.setStyleHint(QFont::Monospace);
	const auto table = [&](const QStringList &headers, const QString &tip) {
		auto *t = new QTreeWidget(split);
		t->setObjectName(QStringLiteral("Table"));
		t->setHeaderLabels(headers);
		t->setToolTip(tip);
		t->setRootIsDecorated(false);
		t->setUniformRowHeights(true);
		t->setAllColumnsShowFocus(true);
		t->setFont(mono);
		t->header()->setStretchLastSection(true);
		connect(t, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
			if (const QVariant a = item->data(0, kAddressRole); a.isValid()) {
				goToRuntime(a.toULongLong());
			}
		});
		return t;
	};
	m_registers = table({ tr("Register"), tr("Value") }, tr("Double-click a value that points into the file to go there; changed values are highlighted"));
	m_stack = table({ tr("Function"), tr("Address") }, tr("Double-click a frame to go there"));
	m_debugOutput = new QPlainTextEdit(split);
	m_debugOutput->setReadOnly(true);
	m_debugOutput->setFont(mono);
	m_debugOutput->setPlaceholderText(tr("The program's output"));
	split->setSizes({ 260, 260, 400 });
	v->addWidget(split, 1);
	panel->hide(); // shown when debugging starts
	setDebugState(DebugOff);
	return panel;
}

void ReverseView::setDebugState(DebugState state, const QString &note)
{
	m_debugStateValue = state;
	m_debugRun->setText(state == DebugOff ? tr("Run (F9)") : tr("Continue (F9)"));
	m_debugRun->setEnabled(state == DebugOff || state == DebugStopped);
	for (int i = 0; i < m_debugControls.size(); ++i) {
		const bool pause = i == 3, stop = i == 4;
		m_debugControls.at(i)->setEnabled(stop ? state != DebugOff : pause ? state == DebugRunning : state == DebugStopped);
	}
	m_debugArgs->setEnabled(state == DebugOff);
	const QStringList names { tr("Not running"), tr("Starting…"), tr("Running"), tr("Paused") };
	m_debugState->setText(note.isEmpty() ? names.at(state) : names.at(state) + QStringLiteral(" · ") + note);
	if (state != DebugStopped) {
		m_pcValid = false;
		markLines();
	}
}

void ReverseView::debugLog(const QString &text)
{
	m_debugOutput->moveCursor(QTextCursor::End);
	m_debugOutput->insertPlainText(text);
	m_debugOutput->verticalScrollBar()->setValue(m_debugOutput->verticalScrollBar()->maximum());
}

void ReverseView::toggleBreakpoint()
{
	const quint64 address = lineAddress();
	if (m_db.breakpoints.contains(address)) {
		m_db.breakpoints.removeAll(address);
	} else {
		m_db.breakpoints << address;
	}
	edited(false); // redraw the line's note, save
	sendBreakpoints();
}

void ReverseView::sendBreakpoints()
{
	if (!m_dap || !m_slideKnown) {
		return; // sent once the program is loaded and its slide known
	}
	QJsonArray list;
	QList<quint64> addresses = m_db.breakpoints;
	if (m_entryBreak) {
		addresses << m_entryBreak;
	}
	for (quint64 a : std::as_const(addresses)) {
		list << QJsonObject { { "instructionReference", QStringLiteral("0x%1").arg(a + m_slide, 0, 16) } };
	}
	m_dap->request(QStringLiteral("setInstructionBreakpoints"), QJsonObject { { "breakpoints", list } }, [this](bool ok, const QJsonObject &body, const QString &message) {
		if (!ok) {
			debugLog(tr("Breakpoints not set: %1\n").arg(message));
			return;
		}
		int unverified = 0;
		for (const QJsonValue &b : body.value("breakpoints").toArray()) {
			unverified += b.toObject().value("verified").toBool(true) ? 0 : 1;
		}
		if (unverified) {
			debugLog(tr("%n breakpoint(s) the debugger couldn't place\n", nullptr, unverified));
		}
	});
}

void ReverseView::debugContinue()
{
	if (m_emu) {
		emulate(EmuContinue);
		return;
	}
	if (m_debugStateValue == DebugStopped) {
		m_dap->request(QStringLiteral("continue"), QJsonObject { { "threadId", m_threadId } });
		setDebugState(DebugRunning);
		return;
	}
	if (m_debugStateValue != DebugOff) {
		return;
	}
	QString adapter;
	QStringList adapterArgs;
	const QString kind = DebugManager::findNativeAdapter(&adapter, &adapterArgs);
	if (m_debugPanel->isHidden()) {
		m_debugPanel->show();
		if (auto *split = qobject_cast<QSplitter *>(m_debugPanel->parentWidget())) {
			split->setSizes({ split->height() * 3 / 5, split->height() * 2 / 5 });
		}
	}
	if (kind.isEmpty()) {
		setDebugState(DebugOff, tr("no debugger: install LLVM (lldb-dap) or GDB 14 or newer"));
		return;
	}
	m_debugOutput->clear();
	m_registers->clear();
	m_stack->clear();
	m_previousRegisters.clear();
	m_slideKnown = false;
	m_slide = 0;
	m_threadId = 0;
	// No breakpoints: stop where the program's own code starts, so there is something to step through.
	m_entryBreak = m_db.breakpoints.isEmpty() ? m_info.entry : 0;
	auto *dap = new DapClient(this);
	m_dap = dap;
	connect(dap, &DapClient::log, this, [this](const QString &text) {
		if (!text.startsWith(QLatin1String("> "))) {
			debugLog(text + QLatin1Char('\n'));
		}
	});
	connect(dap, &DapClient::closed, this, [this, dap](const QString &reason) {
		if (m_dap == dap) {
			debugLog(reason + QLatin1Char('\n'));
			endDebug();
		}
	});
	connect(dap, &DapClient::reverseRequest, this, [dap](int seq, const QString &command, const QJsonObject &) { dap->respond(seq, command, false); });
	connect(dap, &DapClient::event, this, [this, dap](const QString &name, const QJsonObject &body) {
		if (m_dap != dap) {
			return;
		}
		if (name == QLatin1String("initialized")) {
			dap->request(QStringLiteral("configurationDone"));
		} else if (name == QLatin1String("stopped")) {
			onDebugStopped(body);
		} else if (name == QLatin1String("continued")) {
			setDebugState(DebugRunning);
		} else if (name == QLatin1String("output")) {
			if (body.value("category").toString() != QLatin1String("telemetry")) {
				debugLog(body.value("output").toString());
			}
		} else if (name == QLatin1String("exited")) {
			debugLog(tr("The program exited with code %1\n").arg(body.value("exitCode").toInt()));
		} else if (name == QLatin1String("terminated")) {
			endDebug();
		}
	});
	connect(dap, &DapClient::connected, this, [this, dap, kind] {
		const QFileInfo fi(m_path);
		dap->request(QStringLiteral("initialize"),
			QJsonObject { { "clientID", "ryte" }, { "clientName", "RYTE" }, { "adapterID", kind }, { "pathFormat", "path" }, { "linesStartAt1", true },
				{ "columnsStartAt1", true }, { "supportsRunInTerminalRequest", false } },
			[this, dap, fi](bool ok, const QJsonObject &, const QString &message) {
				if (m_dap != dap) {
					return;
				}
				if (!ok) {
					debugLog(tr("The debugger failed to start: %1\n").arg(message));
					endDebug();
					return;
				}
				dap->request(QStringLiteral("launch"),
					QJsonObject { { "program", fi.absoluteFilePath() }, { "cwd", fi.absolutePath() },
						{ "args", QJsonArray::fromStringList(QProcess::splitCommand(m_debugArgs->text())) }, { "stopOnEntry", true } },
					[this, dap](bool launched, const QJsonObject &, const QString &msg) {
						if (m_dap == dap && !launched) {
							debugLog(tr("Could not start the program: %1\n").arg(msg));
							endDebug();
						}
					});
			});
	});
	setDebugState(DebugStarting);
	debugLog(tr("Starting %1 under %2…\n").arg(QFileInfo(m_path).fileName(), QFileInfo(adapter).fileName()));
#ifdef Q_OS_MACOS
	debugLog(tr("macOS asks for an administrator's permission the first time a debugger runs (or run: sudo DevToolsSecurity -enable)\n"));
#endif
	dap->startProcess(adapter, adapterArgs, QFileInfo(m_path).absolutePath());
}

void ReverseView::onDebugStopped(const QJsonObject &body)
{
	m_threadId = body.value("threadId").toInt(m_threadId);
	if (!m_slideKnown) {
		// The first stop is the launch's: learn where the file was loaded, place the breakpoints, go on.
		m_dap->request(QStringLiteral("modules"), QJsonObject(), [this](bool ok, const QJsonObject &b, const QString &) {
			const QString mine = QFileInfo(m_path).canonicalFilePath();
			for (const QJsonValue &v : b.value("modules").toArray()) {
				const QJsonObject m = v.toObject();
				bool parsed = false;
				const quint64 loaded = parseAddress(m.value("addressRange").toString(), &parsed);
				if (ok && parsed && QFileInfo(m.value("path").toString()).canonicalFilePath() == mine) {
					m_slide = loaded - BinaryFile::loadBase(m_info);
					break;
				}
			}
			m_slideKnown = true; // a module list without this file: assume it loaded where it asks to
			if (m_slide) {
				debugLog(tr("Loaded at an offset of 0x%1 from the file's addresses\n").arg(m_slide, 0, 16));
			}
			sendBreakpoints();
			m_dap->request(QStringLiteral("continue"), QJsonObject { { "threadId", m_threadId } });
			setDebugState(DebugRunning);
		});
		return;
	}
	const QString reason = body.value("reason").toString();
	m_dap->request(QStringLiteral("stackTrace"), QJsonObject { { "threadId", m_threadId }, { "startFrame", 0 }, { "levels", 64 } },
		[this, reason](bool ok, const QJsonObject &b, const QString &) {
			m_stack->clear();
			const QJsonArray frames = b.value("stackFrames").toArray();
			for (const QJsonValue &v : frames) {
				const QJsonObject f = v.toObject();
				bool parsed = false;
				const quint64 ip = parseAddress(f.value("instructionPointerReference").toString(), &parsed);
				auto *item = new QTreeWidgetItem(m_stack);
				const quint64 here = ip - m_slide;
				const bool mine = parsed && !read(here, 1).isEmpty();
				item->setText(0, mine && !nameOf(here).isEmpty() ? nameOf(here) : f.value("name").toString());
				item->setText(1, parsed ? QStringLiteral("0x%1").arg(ip, 0, 16) : QString());
				if (parsed) {
					item->setData(0, kAddressRole, ip);
				}
			}
			bool parsed = false;
			const quint64 pc = ok && !frames.isEmpty() ? parseAddress(frames.first().toObject().value("instructionPointerReference").toString(), &parsed) : 0;
			if (m_entryBreak && parsed && pc - m_slide == m_entryBreak) {
				m_entryBreak = 0; // reached; it was only for getting here
				sendBreakpoints();
			}
			setDebugState(DebugStopped, reason);
			if (parsed) {
				goToRuntime(pc);
				m_pc = pc - m_slide;
				m_pcValid = true;
				markLines();
			}
			if (!frames.isEmpty()) {
				loadRegisters(frames.first().toObject().value("id").toInt());
			}
		});
}

void ReverseView::loadRegisters(int frameId)
{
	m_dap->request(QStringLiteral("scopes"), QJsonObject { { "frameId", frameId } }, [this](bool ok, const QJsonObject &b, const QString &) {
		int reference = 0;
		for (const QJsonValue &v : b.value("scopes").toArray()) {
			if (v.toObject().value("name").toString().contains(QLatin1String("egister"))) {
				reference = v.toObject().value("variablesReference").toInt();
			}
		}
		if (!ok || !reference) {
			return;
		}
		const auto show = [this](const QJsonArray &variables) {
			m_registers->clear();
			QHash<QString, QString> now;
			const QColor changed = RYTE_THEME.theme().color(QStringLiteral("warning"));
			for (const QJsonValue &v : variables) {
				const QString name = v.toObject().value("name").toString();
				const QString value = v.toObject().value("value").toString();
				auto *item = new QTreeWidgetItem(m_registers, { name, value });
				bool parsed = false;
				const quint64 a = parseAddress(value, &parsed);
				if (parsed && !read(a - m_slide, 1).isEmpty()) {
					item->setData(0, kAddressRole, a); // points into the file
				}
				if (m_previousRegisters.contains(name) && m_previousRegisters.value(name) != value) {
					item->setForeground(1, changed);
				}
				now.insert(name, value);
			}
			m_previousRegisters = now;
		};
		m_dap->request(QStringLiteral("variables"), QJsonObject { { "variablesReference", reference } }, [this, show](bool okVars, const QJsonObject &vb, const QString &) {
			const QJsonArray variables = vb.value("variables").toArray();
			if (!okVars || variables.isEmpty()) {
				return;
			}
			// lldb groups them ("General Purpose Registers", …): the first group is the one to show.
			const int group = variables.first().toObject().value("variablesReference").toInt();
			if (!group) {
				show(variables);
				return;
			}
			m_dap->request(QStringLiteral("variables"), QJsonObject { { "variablesReference", group } }, [show](bool okGroup, const QJsonObject &gb, const QString &) {
				if (okGroup) {
					show(gb.value("variables").toArray());
				}
			});
		});
	});
}

void ReverseView::goToRuntime(quint64 address)
{
	const quint64 here = address - m_slide;
	if (read(here, 1).isEmpty()) {
		m_status->setText(tr("0x%1 is outside this file (a library or the stack)").arg(address, 0, 16));
		return;
	}
	// The function that holds it, so the listing starts at the function and not mid-way.
	quint64 function = here;
	for (const FunctionScanner::Function &f : std::as_const(m_scanned)) {
		if (f.address <= here && here < f.address + qMax<quint64>(f.size, 1)) {
			function = f.address;
		}
	}
	goToIn(function, here);
}

void ReverseView::step(const QString &command)
{
	if (m_debugStateValue != DebugStopped) {
		return;
	}
	m_dap->request(command, QJsonObject { { "threadId", m_threadId }, { "granularity", "instruction" } });
	setDebugState(DebugRunning);
}

void ReverseView::debugStepInto()
{
	if (m_emu) {
		emulate(EmuStep);
		return;
	}
	step(QStringLiteral("stepIn"));
}

void ReverseView::debugStepOver()
{
	if (m_emu) {
		emulate(EmuStepOver);
		return;
	}
	step(QStringLiteral("next"));
}

void ReverseView::debugStepOut()
{
	if (m_emu) {
		emulate(EmuRunToReturn);
		return;
	}
	step(QStringLiteral("stepOut"));
}

void ReverseView::debugPause()
{
	if (m_debugStateValue == DebugRunning) {
		m_dap->request(QStringLiteral("pause"), QJsonObject { { "threadId", m_threadId } });
	}
}

void ReverseView::debugStop()
{
	if (m_emu) {
		endEmulation();
		return;
	}
	if (!m_dap) {
		return;
	}
	DapClient *dap = m_dap;
	dap->request(QStringLiteral("disconnect"), QJsonObject { { "terminateDebuggee", true } }, [this, dap](bool, const QJsonObject &, const QString &) {
		if (m_dap == dap) {
			endDebug();
		}
	});
	QTimer::singleShot(3000, dap, [this, dap] { // an adapter that doesn't answer is stopped anyway
		if (m_dap == dap) {
			endDebug();
		}
	});
}

void ReverseView::endDebug()
{
	if (m_dap) {
		DapClient *dap = m_dap;
		m_dap = nullptr;
		dap->stop();
		dap->deleteLater();
	}
	m_entryBreak = 0;
	setDebugState(DebugOff);
}

void ReverseView::markLines()
{
	const Theme &theme = RYTE_THEME.theme();
	QColor breakColor = theme.color(QStringLiteral("error"));
	breakColor.setAlpha(60);
	QColor pcColor = theme.color(QStringLiteral("accent"));
	pcColor.setAlpha(90);
	QList<QTextEdit::ExtraSelection> marks;
	for (auto it = m_lineAddress.cbegin(); it != m_lineAddress.cend(); ++it) {
		const QTextBlock line = m_listing->document()->findBlockByNumber(it.key());
		const bool pc = m_pcValid && it.value() == m_pc;
		if (!line.text().startsWith(QLatin1String("0x")) || (!pc && !m_db.breakpoints.contains(it.value()))) {
			continue;
		}
		QTextEdit::ExtraSelection mark;
		mark.cursor = QTextCursor(line);
		mark.format.setBackground(pc ? pcColor : breakColor);
		mark.format.setProperty(QTextFormat::FullWidthSelection, true);
		marks << mark;
	}
	m_listing->setExtraSelections(marks);
}
