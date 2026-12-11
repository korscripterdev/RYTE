// Operating-system work in RYTE: boot a kernel in QEMU with its serial port in a terminal, stop it at
// RYTE's breakpoints through QEMU's GDB stub, check Multiboot headers, read GDT and IDT entries, and
// start from a kernel that boots.
#include "ui/MainWindow.h"

#include "ai/AiCli.h"
#include "core/Env.h"
#include "debug/DebugManager.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "osdev/OsDev.h"
#include "remote/Remote.h"
#include "remote/RemotePanel.h"
#include "remote/RemoteSync.h"
#include "terminal/TerminalPanel.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

bool windows()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}

QString qemuInstallHint()
{
#ifdef Q_OS_MACOS
	return QStringLiteral("brew install qemu");
#elif defined(Q_OS_WIN)
	return QStringLiteral("winget install SoftwareFreedomConservancy.QEMU");
#else
	return QStringLiteral("apt install qemu-system-x86 (dnf install qemu-system-x86, pacman -S qemu-full)");
#endif
}

} // namespace

void MainWindow::setupOsDev(QMenu *menu)
{
	addCommand(menu, QT_TR_NOOP("OS Dev: Run in QEMU…"), QKeySequence(), [this] { runInQemu(false); }, QStringLiteral("play"));
	addCommand(menu, QT_TR_NOOP("OS Dev: Debug in QEMU…"), QKeySequence(), [this] { runInQemu(true); }, QStringLiteral("bug"));
	addCommand(menu, QT_TR_NOOP("OS Dev: Check Multiboot Header…"), QKeySequence(), [this] {
		QString path = currentTab() ? currentTab()->filePath() : QString();
		if (path.isEmpty() || QFileInfo(path).suffix() == QLatin1String("c") || QFileInfo(path).suffix() == QLatin1String("S")) {
			path = QFileDialog::getOpenFileName(this, tr("Check Multiboot Header"), m_root.isEmpty() ? QDir::homePath() : m_root,
				tr("Kernels (*.elf *.bin *.img *.kernel);;All files (*)"));
		}
		if (path.isEmpty()) {
			return;
		}
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			notify(tr("Could not read %1").arg(QFileInfo(path).fileName()), Toast::Error);
			return;
		}
		const OsDev::MultibootReport r = OsDev::checkMultiboot(f.read(32768));
		QString text;
		if (r.version) {
			text = tr("Multiboot %1 header at offset %2, checksum %3.").arg(r.version).arg(r.offset).arg(r.checksumOk ? tr("correct") : tr("wrong"));
		}
		if (!r.facts.isEmpty()) {
			text += QStringLiteral("\n\n• ") + r.facts.join(QStringLiteral("\n• "));
		}
		if (!r.problems.isEmpty()) {
			text += QStringLiteral("\n\n") + tr("Problems:") + QStringLiteral("\n• ") + r.problems.join(QStringLiteral("\n• "));
		}
		QMessageBox box(r.problems.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, tr("Multiboot Header"), text.trimmed(), QMessageBox::Ok, this);
		box.setInformativeText(QDir::toNativeSeparators(path));
		box.exec();
	}, QStringLiteral("cpu"));
	addCommand(menu, QT_TR_NOOP("OS Dev: Decode GDT or IDT Entry…"), QKeySequence(), [this] {
		QDialog dialog(this);
		dialog.setWindowTitle(tr("GDT and IDT Entries"));
		dialog.resize(620, 480);
		auto *layout = new QVBoxLayout(&dialog);
		auto *hint = new QLabel(tr("Paste entries as 64-bit values (dq 0x00cf9a000000ffff), as 16-bit words (dw 0xffff, 0x0000, 0x9a00, 0x00cf) or as bytes from a memory dump."), &dialog);
		hint->setWordWrap(true);
		layout->addWidget(hint);
		auto *input = new QPlainTextEdit(&dialog);
		input->setFont(QFont(QStringLiteral("Menlo")));
		input->setMaximumHeight(110);
		if (auto *code = currentCodeTab(); code && code->editor()->textCursor().hasSelection()) {
			input->setPlainText(code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
		} else {
			input->setPlainText(QStringLiteral("dq 0x0000000000000000\ndq 0x00cf9a000000ffff\ndq 0x00cf92000000ffff"));
		}
		layout->addWidget(input);
		auto *kinds = new QHBoxLayout;
		auto *gdt = new QRadioButton(tr("GDT / LDT descriptors"), &dialog);
		auto *idt32 = new QRadioButton(tr("IDT gates (32-bit, 8 bytes)"), &dialog);
		auto *idt64 = new QRadioButton(tr("IDT gates (64-bit, 16 bytes)"), &dialog);
		gdt->setChecked(true);
		kinds->addWidget(gdt);
		kinds->addWidget(idt32);
		kinds->addWidget(idt64);
		kinds->addStretch(1);
		layout->addLayout(kinds);
		auto *output = new QPlainTextEdit(&dialog);
		output->setReadOnly(true);
		layout->addWidget(output, 1);
		const auto update = [=] {
			const QList<quint64> values = OsDev::parseEntries(input->toPlainText());
			QStringList parts;
			if (idt64->isChecked()) {
				for (int i = 0; i + 1 < values.size(); i += 2) {
					parts << tr("Gate %1").arg(i / 2) + QLatin1Char('\n') + OsDev::describe(OsDev::decodeIdt(values.at(i), values.at(i + 1), true), true);
				}
			} else {
				for (int i = 0; i < values.size(); ++i) {
					const bool isGdt = gdt->isChecked();
					parts << (isGdt ? tr("Entry %1 (selector %2)").arg(i).arg(QStringLiteral("0x%1").arg(i * 8, 2, 16, QLatin1Char('0'))) : tr("Gate %1").arg(i))
							+ QLatin1Char('\n') + (isGdt ? OsDev::describe(OsDev::decodeGdt(values.at(i)), false) : OsDev::describe(OsDev::decodeIdt(values.at(i), 0, false), true));
				}
			}
			output->setPlainText(parts.isEmpty() ? tr("No entries found in the text.") : parts.join(QStringLiteral("\n\n")));
		};
		QObject::connect(input, &QPlainTextEdit::textChanged, &dialog, update);
		for (QRadioButton *r : { gdt, idt32, idt64 }) {
			QObject::connect(r, &QRadioButton::toggled, &dialog, update);
		}
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		layout->addWidget(buttons);
		update();
		dialog.exec();
	}, QStringLiteral("list-tree"));
	addCommand(menu, QT_TR_NOOP("OS Dev: New Kernel Project…"), QKeySequence(), [this] {
		const QString parent = QFileDialog::getExistingDirectory(this, tr("New Kernel Project: Choose Where"), m_root.isEmpty() ? QDir::homePath() : QFileInfo(m_root).absolutePath());
		if (parent.isEmpty()) {
			return;
		}
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("New Kernel Project"), tr("Name:"), QLineEdit::Normal, QStringLiteral("MyOS"), &ok).trimmed();
		if (!ok || name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
			return;
		}
		const QString folder = QDir(parent).filePath(name);
		if (QFileInfo::exists(folder) && !QDir(folder).isEmpty()) {
			QMessageBox::warning(this, tr("New Kernel Project"), tr("%1 exists and is not empty.").arg(QDir::toNativeSeparators(folder)));
			return;
		}
		QDir().mkpath(folder);
		for (const auto &[file, data] : OsDev::kernelTemplate(name)) {
			QSaveFile f(QDir(folder).filePath(file));
			if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
				QMessageBox::warning(this, tr("New Kernel Project"), tr("Could not write %1").arg(file));
				return;
			}
		}
		openFolder(folder);
		openFile(QDir(folder).filePath(QStringLiteral("kernel.c")));
		notify(tr("Kernel project created: make run boots it in QEMU"), Toast::Success);
	}, QStringLiteral("plus"));
}

void MainWindow::runInQemu(bool debug)
{
	QDialog dialog(this);
	dialog.setWindowTitle(debug ? tr("Debug in QEMU") : tr("Run in QEMU"));
	auto *form = new QFormLayout(&dialog);
	auto *arch = new QComboBox(&dialog);
	for (const char *a : { "i386", "x86_64", "aarch64", "riscv64", "arm" }) {
		arch->addItem(QString::fromLatin1(a));
	}
	const auto fileRow = [&](const QString &initial, const QString &filter) {
		auto *row = new QWidget(&dialog);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 0, 0, 0);
		auto *edit = new QLineEdit(initial, row);
		auto *browse = new QPushButton(tr("Choose…"), row);
		h->addWidget(edit, 1);
		h->addWidget(browse);
		QObject::connect(browse, &QPushButton::clicked, &dialog, [this, edit, filter] {
			const QString f = QFileDialog::getOpenFileName(this, tr("Choose"), edit->text().isEmpty() ? m_root : QFileInfo(edit->text()).absolutePath(), filter);
			if (!f.isEmpty()) {
				edit->setText(f);
			}
		});
		return std::pair { row, edit };
	};
	// The open file when it looks like a kernel or an image, else the project's kernel.elf.
	const QString current = currentTab() ? currentTab()->filePath() : QString();
	const QString suffix = QFileInfo(current).suffix().toLower();
	QString kernelGuess = (suffix == QLatin1String("elf") || suffix == QLatin1String("bin") || suffix == QLatin1String("kernel")) ? current : QString();
	if (kernelGuess.isEmpty() && !m_root.isEmpty() && QFileInfo::exists(QDir(m_root).filePath(QStringLiteral("kernel.elf")))) {
		kernelGuess = QDir(m_root).filePath(QStringLiteral("kernel.elf"));
	}
	const auto [kernelRow, kernel] = fileRow(kernelGuess, tr("Kernels (*.elf *.bin *.kernel *Image);;All files (*)"));
	const auto [diskRow, disk] = fileRow(suffix == QLatin1String("img") || suffix == QLatin1String("qcow2") ? current : QString(), tr("Disk images (*.img *.qcow2 *.raw);;All files (*)"));
	const auto [isoRow, iso] = fileRow(suffix == QLatin1String("iso") ? current : QString(), tr("ISO images (*.iso);;All files (*)"));
	auto *memory = new QSpinBox(&dialog);
	memory->setRange(16, 65536);
	memory->setValue(128);
	memory->setSuffix(QStringLiteral(" MiB"));
	auto *append = new QLineEdit(&dialog);
	auto *serial = new QCheckBox(tr("Serial port in the terminal (-serial stdio)"), &dialog);
	serial->setChecked(true);
	auto *noWindow = new QCheckBox(tr("No window (-display none)"), &dialog);
	auto *noReboot = new QCheckBox(tr("Stop instead of rebooting on a triple fault (-no-reboot)"), &dialog);
	noReboot->setChecked(true);
	auto *logInt = new QCheckBox(tr("Log interrupts and resets (-d int,cpu_reset)"), &dialog);
	auto *extra = new QLineEdit(&dialog);
	extra->setPlaceholderText(QStringLiteral("-d guest_errors -device …"));
	form->addRow(tr("Machine:"), arch);
	form->addRow(tr("Kernel:"), kernelRow);
	form->addRow(tr("Disk image:"), diskRow);
	form->addRow(tr("CD-ROM (ISO):"), isoRow);
	form->addRow(tr("Memory:"), memory);
	form->addRow(tr("Kernel command line:"), append);
	form->addRow(serial);
	form->addRow(noWindow);
	form->addRow(noReboot);
	form->addRow(logInt);
	form->addRow(tr("More arguments:"), extra);
	QStringList breakpoints;
	if (debug) {
		for (const QString &file : DebugManager::instance().breakpointFiles()) {
			for (const Breakpoint &b : DebugManager::instance().breakpoints(file)) {
				if (b.enabled && !b.isLogpoint()) {
					breakpoints << QStringLiteral("%1:%2").arg(file).arg(b.line + 1);
				}
			}
		}
		auto *note = new QLabel(breakpoints.isEmpty() ? tr("QEMU waits on port 1234; the debugger attaches with the kernel's symbols. Set breakpoints in the editor (F9) first.")
													  : tr("QEMU waits on port 1234; the debugger attaches with the kernel's symbols and %n breakpoint(s) from the editor.", nullptr, int(breakpoints.size())),
			&dialog);
		note->setWordWrap(true);
		note->setObjectName(QStringLiteral("Muted"));
		form->addRow(note);
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(debug ? tr("Debug") : tr("Run"));
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const QString qemu = Env::findTool(OsDev::qemuBinary(arch->currentText()));
	if (qemu.isEmpty()) {
		QMessageBox::information(this, tr("QEMU"), tr("%1 was not found. Install QEMU: %2").arg(OsDev::qemuBinary(arch->currentText()), qemuInstallHint()));
		return;
	}
	if (kernel->text().isEmpty() && disk->text().isEmpty() && iso->text().isEmpty()) {
		notify(tr("Choose a kernel, a disk image or an ISO"), Toast::Warning);
		return;
	}
	OsDev::QemuOptions o;
	o.arch = arch->currentText();
	o.kernel = kernel->text().trimmed();
	o.disk = disk->text().trimmed();
	o.cdrom = iso->text().trimmed();
	o.memoryMb = memory->value();
	o.append = append->text().trimmed();
	o.serialToTerminal = serial->isChecked();
	o.noGraphics = noWindow->isChecked();
	o.noReboot = noReboot->isChecked();
	o.logInterrupts = logInt->isChecked();
	o.extra = extra->text();
	o.waitForDebugger = debug;
	const QString folder = !o.kernel.isEmpty() ? QFileInfo(o.kernel).absolutePath() : m_root;
	m_terminal->runInNewTerminal(AiCli::shellCommand(qemu, OsDev::qemuArgs(o), windows()), folder, tr("QEMU"));
	if (debug) {
		const QString debugger = Env::findFirstTool({ QStringLiteral("gdb"), QStringLiteral("gdb-multiarch"), QStringLiteral("lldb") });
		if (debugger.isEmpty()) {
			notify(tr("QEMU waits on port 1234, but no gdb or lldb was found to attach"), Toast::Warning);
		} else {
			const QStringList cmd = OsDev::debuggerCommand(debugger, o.kernel.endsWith(QLatin1String(".elf")) ? o.kernel : QString(), 1234, breakpoints);
			// A moment for QEMU to open its GDB stub before the debugger connects.
			const QString attach = (windows() ? QStringLiteral("timeout /t 1 >nul & ") : QStringLiteral("sleep 1; ")) + AiCli::shellCommand(cmd.first(), cmd.mid(1), windows());
			m_terminal->runInNewTerminal(attach, folder, QFileInfo(debugger).fileName());
		}
	}
	showBottomTab(TerminalTab);
}

void MainWindow::setupRemote(QMenu *menu)
{
	addCommand(menu, QT_TR_NOOP("Remote: SSH, SFTP and FTP Hosts…"), QKeySequence(), [this] {
		for (EditorTab *tab : allTabs()) {
			if (qobject_cast<RemotePanel *>(tab)) {
				if (QTabWidget *g = groupOf(tab)) {
					setActiveGroup(g);
					g->setCurrentWidget(tab);
				}
				return;
			}
		}
		auto *panel = new RemotePanel(m_activeGroup);
		connect(panel, &RemotePanel::terminalRequested, this, [this](const QString &command, const QString &cwd, const QString &title) {
			m_terminal->runInNewTerminal(command, cwd, title);
			showBottomTab(TerminalTab);
		});
		connect(panel, &RemotePanel::openFileRequested, this, [this](const QString &path) { openFile(path); });
		addTab(panel);
	}, QStringLiteral("globe"));
	addCommand(menu, QT_TR_NOOP("Remote: Open Remote Folder over SSH…"), QKeySequence(), [this] { openRemoteFolder(); }, QStringLiteral("folder-open"));
	addCommand(menu, QT_TR_NOOP("Remote: Sync Remote Folder Now"), QKeySequence(), [this] { syncRemoteNow(true); }, QStringLiteral("refresh"));
	addCommand(menu, QT_TR_NOOP("Remote: Open Terminal in Remote Folder"), QKeySequence(), [this] {
		if (!m_remoteSync) {
			syncRemoteNow(true); // explains how to open one
			return;
		}
		m_terminal->runInNewTerminal(AiCli::shellCommand(QStringLiteral("ssh"), m_remoteSync->terminalArgs(), windows()), m_root, m_remoteSync->label());
		showBottomTab(TerminalTab);
	}, QStringLiteral("terminal"));
	addCommand(menu, QT_TR_NOOP("Remote: Generate SSH Key…"), QKeySequence(), [this] {
		const QString keygen = Env::findTool(QStringLiteral("ssh-keygen"));
		if (keygen.isEmpty()) {
			notify(tr("ssh-keygen was not found: install OpenSSH."), Toast::Warning);
			return;
		}
		QString file = QDir::home().filePath(QStringLiteral(".ssh/id_ed25519"));
		if (QFileInfo::exists(file)) {
			bool ok = false;
			file = QInputDialog::getText(this, tr("Generate SSH Key"), tr("%1 exists already. Save the new key as:").arg(QDir::toNativeSeparators(file)), QLineEdit::Normal,
				QDir::home().filePath(QStringLiteral(".ssh/id_ed25519_ryte")), &ok);
			if (!ok || file.isEmpty() || QFileInfo::exists(file)) {
				return;
			}
		}
		QDir().mkpath(QFileInfo(file).absolutePath());
		// Interactive in a terminal: the passphrase is typed there, never seen by RYTE.
		m_terminal->runInNewTerminal(AiCli::shellCommand(keygen, { QStringLiteral("-t"), QStringLiteral("ed25519"), QStringLiteral("-f"), file }, windows()), QDir::homePath(),
			tr("SSH key"));
		showBottomTab(TerminalTab);
	}, QStringLiteral("shield"));
	addCommand(menu, QT_TR_NOOP("Remote: Copy SSH Key to Host…"), QKeySequence(), [this] {
		QList<Remote::Host> hosts;
		QStringList names;
		for (const Remote::Host &h : Remote::loadHosts()) {
			if (h.isSsh()) {
				hosts << h;
				names << QStringLiteral("%1 (%2)").arg(h.name, Remote::target(h));
			}
		}
		if (hosts.isEmpty()) {
			notify(tr("Add an SSH host first (Remote: SSH, SFTP and FTP Hosts…)"), Toast::Warning);
			return;
		}
		bool ok = false;
		const QString chosen = QInputDialog::getItem(this, tr("Copy SSH Key"), tr("Host:"), names, 0, false, &ok);
		if (!ok) {
			return;
		}
		const Remote::Host h = hosts.at(int(names.indexOf(chosen)));
		const QString key = QFileDialog::getOpenFileName(this, tr("Public Key"), QDir::home().filePath(QStringLiteral(".ssh")), tr("Public keys (*.pub)"));
		if (key.isEmpty()) {
			return;
		}
		QStringList args { QStringLiteral("-i"), key };
		if (h.port != 22) {
			args << QStringLiteral("-p") << QString::number(h.port);
		}
		args << Remote::target(h);
		const QString copyId = Env::findTool(QStringLiteral("ssh-copy-id"));
		if (copyId.isEmpty()) {
			notify(tr("ssh-copy-id was not found: add the key to ~/.ssh/authorized_keys on the server by hand."), Toast::Warning);
			return;
		}
		m_terminal->runInNewTerminal(AiCli::shellCommand(copyId, args, windows()), QDir::homePath(), tr("Copy key to %1").arg(h.name));
		showBottomTab(TerminalTab);
	}, QStringLiteral("upload"));
}
