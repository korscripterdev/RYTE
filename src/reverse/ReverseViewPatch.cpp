// Patching in the reversing workspace: change instructions, keep the changes in the analysis
// database, and write a patched copy of the file.
#include "reverse/ReverseView.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTextBlock>

namespace {

QString hex(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

QString spaced(const QByteArray &bytes)
{
	return QString::fromLatin1(bytes.toHex(' '));
}

} // namespace

qint64 ReverseView::fileOffset(quint64 address, int size) const
{
	if (size <= 0 || read(address, size).size() != size) {
		return -1; // outside the image or across the end of a section
	}
	return m_info.format.isEmpty() ? qint64(address) : BinaryFile::offsetOf(m_info, address);
}

QString ReverseView::applyPatches()
{
	int skipped = 0;
	for (auto it = m_db.patches.cbegin(); it != m_db.patches.cend(); ++it) {
		const qint64 offset = fileOffset(it.key(), int(it->bytes.size()));
		const QByteArray there = offset < 0 ? QByteArray() : m_data.mid(offset, it->bytes.size());
		if (there == it->original) {
			m_data.replace(offset, it->bytes.size(), it->bytes);
		} else if (there != it->bytes) { // already in the file (a patched copy opened again) is fine
			++skipped;
		}
	}
	return skipped ? tr("%n patch(es) not applied: the file's bytes there aren't the ones that were patched", nullptr, skipped) : QString();
}

bool ReverseView::instructionHere(Disasm::Insn *insn)
{
	const QTextBlock block = m_listing->textCursor().block();
	if (m_pages->currentIndex() != Disassembly || !m_lineAddress.contains(block.blockNumber()) || !block.text().startsWith(QLatin1String("0x"))) {
		m_status->setText(tr("Put the cursor on an instruction in the disassembly first"));
		return false;
	}
	const quint64 address = m_lineAddress.value(block.blockNumber());
	const QList<Disasm::Insn> one = Disasm::disassemble(m_arch, read(address, 16), address, 1);
	if (one.isEmpty()) {
		return false;
	}
	*insn = one.first();
	return true;
}

bool ReverseView::writePatch(quint64 address, const QByteArray &bytes)
{
	const qint64 offset = fileOffset(address, int(bytes.size()));
	if (offset < 0) {
		m_status->setText(tr("Can't patch %1: %n byte(s) from there aren't all in one section of the file", nullptr, int(bytes.size())).arg(hex(address)));
		return false;
	}
	AnalysisDb::patch(m_db, address, m_data.mid(offset, bytes.size()), bytes);
	m_data.replace(offset, bytes.size(), bytes);
	// shortcut: the function list and references keep the scan from before the patch; reopening the file rescans.
	edited(true); // redraw from the new bytes, rewrite the decompiler's image, save
	return true;
}

void ReverseView::patchBytes()
{
	Disasm::Insn insn;
	if (!instructionHere(&insn)) {
		return;
	}
	bool ok = false;
	const QString text = QInputDialog::getText(this, tr("Patch Bytes"),
		tr("Bytes at %1 in hex (%2 %3).\nFewer than the instruction's %n byte(s): the rest become NOPs.", nullptr, insn.size).arg(hex(insn.address), insn.mnemonic, insn.operands),
		QLineEdit::Normal, spaced(read(insn.address, insn.size)), &ok);
	if (!ok) {
		return;
	}
	QString digits = text;
	digits.remove(QRegularExpression(QStringLiteral("\\s")));
	static const QRegularExpression hexOnly(QStringLiteral("^([0-9a-fA-F]{2})+$"));
	if (!hexOnly.match(digits).hasMatch() || digits.size() > 128) {
		m_status->setText(tr("Not hex bytes (up to 64): %1").arg(text));
		return;
	}
	QByteArray bytes = QByteArray::fromHex(digits.toLatin1());
	if (bytes.size() < insn.size) {
		bytes += Disasm::nop(m_arch, insn.size - int(bytes.size()), m_info.bigEndian);
	}
	writePatch(insn.address, bytes);
}

void ReverseView::nopHere()
{
	Disasm::Insn insn;
	if (!instructionHere(&insn)) {
		return;
	}
	const QByteArray nops = Disasm::nop(m_arch, insn.size, m_info.bigEndian);
	if (nops.isEmpty()) {
		m_status->setText(tr("No NOP fills %n byte(s) on %1", nullptr, insn.size).arg(Disasm::archName(m_arch)));
		return;
	}
	writePatch(insn.address, nops);
}

void ReverseView::invertCondition()
{
	Disasm::Insn insn;
	if (!instructionHere(&insn)) {
		return;
	}
	const QByteArray inverted = insn.isConditional ? Disasm::invertCondition(m_arch, read(insn.address, insn.size)) : QByteArray();
	if (inverted.isEmpty()) {
		m_status->setText(insn.isConditional ? tr("Can't invert %1 on %2; use Patch Bytes").arg(insn.mnemonic, Disasm::archName(m_arch))
											 : tr("%1 isn't a conditional branch").arg(insn.mnemonic));
		return;
	}
	writePatch(insn.address, inverted);
}

void ReverseView::revertPatch()
{
	Disasm::Insn insn;
	if (!instructionHere(&insn)) {
		return;
	}
	if (!AnalysisDb::isPatched(m_db, insn.address, insn.size)) {
		m_status->setText(tr("%1 isn't patched").arg(hex(insn.address)));
		return;
	}
	// The patch may have been longer or shorter than the instruction it now decodes as: revert the whole run.
	quint64 start = insn.address;
	quint64 end = insn.address + quint64(insn.size);
	for (auto it = m_db.patches.cbegin(); it != m_db.patches.cend(); ++it) {
		if (it.key() < end && it.key() + quint64(it->bytes.size()) > start) {
			start = qMin(start, it.key());
			end = qMax(end, it.key() + quint64(it->bytes.size()));
		}
	}
	const QByteArray now = read(start, int(end - start));
	writePatch(start, AnalysisDb::original(m_db, start, now));
}

void ReverseView::savePatched()
{
	if (m_db.patches.isEmpty()) {
		m_status->setText(tr("Nothing is patched yet (Patch Bytes, Fill with NOPs or Invert Condition on an instruction)"));
		return;
	}
	const QFileInfo source(m_path);
	const QString path = QFileDialog::getSaveFileName(this, tr("Save Patched File"), m_path + QStringLiteral(".patched"));
	if (path.isEmpty()) {
		return;
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(m_data) != m_data.size() || !f.commit()) {
		m_status->setText(tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return;
	}
	QFile::setPermissions(path, source.permissions()); // still executable
	QString note = tr("Saved with %n patch(es): %1", nullptr, int(m_db.patches.size())).arg(QDir::toNativeSeparators(path));
	if (m_info.format == QLatin1String("Mach-O")) {
		// macOS kills a signed program whose code changed; an ad-hoc signature lets it run on this Mac.
		const QString codesign = QStandardPaths::findExecutable(QStringLiteral("codesign"));
		QProcess sign;
		if (!codesign.isEmpty()) {
			sign.start(codesign, { QStringLiteral("--force"), QStringLiteral("--sign"), QStringLiteral("-"), path });
		}
		const bool signedOk = !codesign.isEmpty() && sign.waitForFinished(30000) && sign.exitStatus() == QProcess::NormalExit && sign.exitCode() == 0;
		note += signedOk ? tr(" · signed again (ad hoc) so macOS runs it")
						 : tr(" · not signed again; run: codesign --force --sign - \"%1\"").arg(QDir::toNativeSeparators(path));
	}
	m_status->setText(note);
}
