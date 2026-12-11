// The reversing workspace's emulator: runs code from the cursor in Emu::Machine without running the
// program, through the same panel and keys as the debugger (F7 step, F8 step over, Ctrl+F7 run to
// return, F9 run to a breakpoint, Ctrl+F2 stop). Registers can be edited to give the function its
// arguments; the log shows what each instruction changed.
#include "reverse/ReverseView.h"

#include "reverse/Emulator.h"
#include "theme/ThemeManager.h"

#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QTreeWidget>

namespace {

constexpr int kMaxRun = 500000; // F9 without a breakpoint: stop after this many and say so

QString hex16(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 16, 16, QLatin1Char('0'));
}

} // namespace

void ReverseView::emulateHere()
{
	if (m_dap) {
		m_status->setText(tr("Stop debugging first (Ctrl+F2)."));
		return;
	}
	if (!Emu::Machine::supports(m_arch)) {
		m_status->setText(tr("The emulator runs x86-64 and ARM64 code."));
		return;
	}
	const quint64 start = lineAddress();
	if (read(start, 1).isEmpty()) {
		m_status->setText(tr("Put the cursor on an instruction to start from."));
		return;
	}
	endEmulation();
	QList<QPair<quint64, quint64>> zeroed;
	QList<QPair<quint64, quint64>> stubs; // sections of jumps to imports
	QList<QPair<quint64, quint64>> slotRanges; // sections of pointers to imports
	for (const BinaryFile::Section &s : std::as_const(m_info.sections)) {
		if (s.flags.contains(QLatin1String("bss"))) {
			zeroed << qMakePair(s.address, s.size);
		}
		const QString name = s.name.toLower();
		if (name.contains(QLatin1String("stub")) || name.contains(QLatin1String("plt"))) {
			stubs << qMakePair(s.address, s.size);
		} else if (name.contains(QLatin1String("got")) || name.contains(QLatin1String("symbol_ptr"))) {
			slotRanges << qMakePair(s.address, s.size);
		}
	}
	QHash<quint64, QString> imports = m_dataNames;
	for (const BinaryFile::Symbol &i : std::as_const(m_info.imports)) {
		if (i.address) {
			imports.insert(i.address, i.name);
		}
	}
	m_emu = new Emu::Machine(m_arch, [this](quint64 address, int size) { return read(address, size); }, zeroed);
	const bool macho = m_info.format == QLatin1String("Mach-O");
	m_emu->importAt = [this, imports, stubs, slotRanges, macho](quint64 address) {
		if (const QString name = imports.value(address); !name.isEmpty()) {
			return name;
		}
		for (const auto &s : slotRanges) {
			if (address >= s.first && address - s.first < s.second) {
				// An unresolved slot: a chained-fixup bind (bit 63) on Mach-O, zero on ELF.
				// shortcut: Mach-O rebased pointers in the GOT are read raw, not decoded; decode chained fixups if local GOT data matters.
				const QByteArray raw = read(address, 8);
				const bool bound = raw.size() == 8 && (macho ? (quint8(raw.at(7)) & 0x80) : raw == QByteArray(8, '\0'));
				return bound ? tr("an import at 0x%1").arg(address, 0, 16) : QString();
			}
		}
		for (const auto &s : stubs) {
			if (address >= s.first && address - s.first < s.second) {
				const QString name = nameOf(address);
				return name.isEmpty() ? tr("an import at 0x%1").arg(address, 0, 16) : name;
			}
		}
		return QString();
	};
	m_emu->reset(start);
	m_slide = 0; // the emulator uses the file's own addresses
	m_slideKnown = true;
	if (m_debugPanel->isHidden()) {
		m_debugPanel->show();
		if (auto *split = qobject_cast<QSplitter *>(m_debugPanel->parentWidget())) {
			split->setSizes({ split->height() * 3 / 5, split->height() * 2 / 5 });
		}
	}
	m_debugOutput->clear();
	m_previousRegisters.clear();
	m_stack->setHeaderLabels({ tr("Stack"), tr("Value") });
	m_debugOutput->appendPlainText(tr("Emulating from 0x%1. Double-click a register to change it (arguments: %2), then F7 to step, F8 to step over, "
									  "F9 to run to a breakpoint or the return, Ctrl+F2 to stop. Calls to imports are skipped and return 0.")
									   .arg(start, 0, 16)
									   .arg(m_arch == Disasm::Arch::Arm64 ? QStringLiteral("x0, x1, x2…") : QStringLiteral("rdi, rsi, rdx, rcx, r8, r9")));
	m_emuEdits = connect(m_registers, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
		if (!m_emu || column != 1) {
			return;
		}
		bool ok = false;
		const QString text = item->text(1).trimmed();
		const quint64 value = text.startsWith(QLatin1Char('-')) ? quint64(text.toLongLong(&ok, 0)) : text.toULongLong(&ok, 0);
		if (!ok || !m_emu->setRegister(item->text(0), value)) {
			m_status->setText(tr("Not a number: %1 (use 0x… for hex)").arg(text));
		}
		showEmulator(QString());
	});
	showEmulator(tr("emulating"));
}

void ReverseView::emulate(EmuAction action)
{
	if (!m_emu) {
		return;
	}
	QString what;
	int count = 1;
	Emu::Stop stop = Emu::Stop::Stepped;
	QSet<quint64> breakpoints(m_db.breakpoints.cbegin(), m_db.breakpoints.cend());
	Disasm::Insn insn;
	const bool overCall = action == EmuStepOver && [&] {
		const QList<Disasm::Insn> one = Disasm::disassemble(m_arch, read(m_emu->pc(), 16), m_emu->pc(), 1);
		insn = one.value(0);
		return !one.isEmpty() && one.first().isCall;
	}();
	switch (action) {
	case EmuStep:
	case EmuStepOver:
		stop = overCall ? m_emu->run(kMaxRun, breakpoints, insn.address + quint64(insn.size), false, &what, &count) : m_emu->step(&what);
		break;
	case EmuRunToReturn: stop = m_emu->run(kMaxRun, breakpoints, 0, true, &what, &count); break;
	case EmuContinue: stop = m_emu->run(kMaxRun, breakpoints, 0, false, &what, &count); break;
	}
	if (count > 1) {
		m_debugOutput->appendPlainText(tr("… %n instruction(s)", nullptr, count - 1));
	}
	m_debugOutput->appendPlainText(what);
	m_debugOutput->verticalScrollBar()->setValue(m_debugOutput->verticalScrollBar()->maximum());
	QString note;
	switch (stop) {
	case Emu::Stop::Stepped:
	case Emu::Stop::Reached: break;
	case Emu::Stop::Returned: note = tr("returned"); break;
	case Emu::Stop::Breakpoint: note = tr("breakpoint"); break;
	case Emu::Stop::Limit: note = tr("stopped after %n instruction(s); F9 runs on", nullptr, count); break;
	case Emu::Stop::Unsupported: note = tr("can't emulate this instruction"); break;
	case Emu::Stop::Fault: note = tr("fault"); break;
	}
	showEmulator(note);
}

void ReverseView::showEmulator(const QString &note)
{
	if (!m_emu) {
		return;
	}
	{
		const QSignalBlocker block(m_registers); // filling isn't the user editing
		m_registers->clear();
		QHash<QString, QString> now;
		const QColor changed = RYTE_THEME.theme().color(QStringLiteral("warning"));
		for (const Emu::Register &r : m_emu->registers()) {
			auto *item = new QTreeWidgetItem(m_registers, { r.name, hex16(r.value) });
			item->setFlags(item->flags() | Qt::ItemIsEditable);
			if (const QString name = nameOf(r.value); !name.isEmpty()) {
				item->setToolTip(1, name);
			}
			if (m_previousRegisters.contains(r.name) && m_previousRegisters.value(r.name) != item->text(1)) {
				item->setForeground(1, changed);
			}
			now.insert(r.name, item->text(1));
		}
		m_previousRegisters = now;
	}
	m_stack->clear();
	const quint64 sp = m_emu->sp();
	for (int i = 0; i < 24; ++i) {
		const quint64 at = sp + quint64(i) * 8;
		const QByteArray bytes = m_emu->read(at, 8);
		if (bytes.size() < 8) {
			break;
		}
		quint64 value = 0;
		for (int b = 7; b >= 0; --b) {
			value = (value << 8) | quint8(bytes.at(b));
		}
		auto *item = new QTreeWidgetItem(m_stack, { i ? QStringLiteral("sp+0x%1").arg(i * 8, 0, 16) : QStringLiteral("sp"), hex16(value) });
		item->setToolTip(0, hex16(at));
		if (value == Emu::Machine::kReturn) {
			item->setText(1, tr("(return from the emulation)"));
		} else if (!read(value, 1).isEmpty()) {
			item->setData(0, Qt::UserRole, value); // double-click goes there
			item->setToolTip(1, nameAt(value));
		}
	}
	setDebugState(DebugStopped, note.isEmpty() ? tr("emulating") : tr("emulating · %1").arg(note));
	const quint64 pc = m_emu->pc();
	m_pcValid = !read(pc, 1).isEmpty(); // after the return it's nowhere in the file
	if (m_pcValid) {
		goToRuntime(pc);
		m_pc = pc;
	}
	markLines();
}

void ReverseView::endEmulation()
{
	if (!m_emu) {
		return;
	}
	disconnect(m_emuEdits);
	delete m_emu;
	m_emu = nullptr;
	m_registers->clear();
	m_stack->clear();
	m_stack->setHeaderLabels({ tr("Function"), tr("Address") });
	m_previousRegisters.clear();
	m_slideKnown = false;
	setDebugState(DebugOff);
}
