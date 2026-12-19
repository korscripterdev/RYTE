#include "reverse/MemoryScanner.h"
#include "debug/DebugManager.h"
#include "reverse/PointerScan.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QPointer>
#include <limits>

using MemoryScan::Type;
using MemoryScan::Compare;


MemoryScanner::MemoryScanner(QWidget *parent) : EditorTab(parent)
{
	setProperty("ryteStudio",QStringLiteral("hack"));
	m_typeBox = new QComboBox;
	m_typeBox->addItems({ QStringLiteral("Int32"), QStringLiteral("Int64"), QStringLiteral("Float"), QStringLiteral("Double") });
	m_value = new QLineEdit;
	m_value->setPlaceholderText(tr("value"));
	m_addr = new QLineEdit;
	m_addr->setPlaceholderText(tr("start address (hex)"));
	m_sizeEdit = new QLineEdit(QStringLiteral("4096"));
	m_sizeEdit->setPlaceholderText(tr("bytes"));
	m_cmpBox = new QComboBox;
	m_cmpBox->addItems({ tr("equals"), tr("increased"), tr("decreased"), tr("changed"), tr("unchanged") });

	auto *first = new QPushButton(tr("First Scan"));
	auto *next = new QPushButton(tr("Next Scan"));
	auto *reset = new QPushButton(tr("Reset"));
	connect(first, &QPushButton::clicked, this, [this] { firstScan(); });
	connect(next, &QPushButton::clicked, this, [this] { nextScan(); });
	connect(reset, &QPushButton::clicked, this, &MemoryScanner::resetScan);
	connect(m_typeBox, &QComboBox::currentIndexChanged, this, &MemoryScanner::resetScan);

	m_table = new QTableWidget(0, 3);
	m_table->setHorizontalHeaderLabels({ tr("Address"), tr("Value"), tr("Freeze") });
	m_table->horizontalHeader()->setStretchLastSection(true);
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_table, &QTableWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTableWidgetItem *at = m_table->itemAt(pos);
		if (!at) return;
		QMenu menu(this);
		menu.addAction(tr("Find Pointers to This Address"), this, [this, row = at->row()] {
			pointerScan(m_cands.value(row).address);
		});
		menu.exec(m_table->viewport()->mapToGlobal(pos));
	});
	connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) { editRow(row); });
	connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *it) {
		if (m_updating || it->column() != 2) return;
		const quint64 addr = it->data(Qt::UserRole).toULongLong();
		if (it->checkState() == Qt::Checked) m_frozen.insert(addr, m_cands.value(it->row()).last);
		else m_frozen.remove(addr);
		if (m_frozen.isEmpty()) m_freezeTimer->stop(); else m_freezeTimer->start(250);
	});

	m_status = new QLabel(tr("Pause the program in the debugger, then scan."));

	m_freezeTimer = new QTimer(this);
	connect(m_freezeTimer, &QTimer::timeout, this, [this] { writeFrozen(); });
	connect(&DebugManager::instance(), &DebugManager::stateChanged, this, [this](DebugManager::State state) {
		++m_generation; m_busy = false; m_freezePending = 0;
		if (state == DebugManager::State::Idle || state == DebugManager::State::Preparing) resetScan();
		else if (state == DebugManager::State::Stopped && !m_frozen.isEmpty()) m_freezeTimer->start(250);
		else m_freezeTimer->stop();
	});

	auto *controls = new QHBoxLayout;
	for (QWidget *w : { (QWidget *)m_typeBox, (QWidget *)m_value, (QWidget *)m_addr, (QWidget *)m_sizeEdit }) controls->addWidget(w);
	controls->addWidget(first);
	auto *controls2 = new QHBoxLayout;
	controls2->addWidget(m_cmpBox);
	controls2->addWidget(next);
	controls2->addWidget(reset);
	controls2->addStretch();

	auto *lay = new QVBoxLayout(this);
	lay->addLayout(controls);
	lay->addLayout(controls2);
	lay->addWidget(m_table, 1);
	lay->addWidget(m_status);
}

MemoryScan::Type MemoryScanner::type() const
{
	switch (m_typeBox->currentIndex()) {
	case 1: return Type::I64;
	case 2: return Type::F32;
	case 3: return Type::F64;
	default: return Type::I32;
	}
}

void MemoryScanner::resetScan()
{
	++m_generation; m_busy = false; m_freezePending = 0; m_freezeOffset = 0;
	m_scanned = false; m_cands.clear(); m_frozen.clear(); m_freezeTimer->stop();
	refreshTable();
}

void MemoryScanner::firstScan()
{
	if (m_busy) return;
	if (!DebugManager::instance().isStopped()) { m_status->setText(tr("No paused debug session — run a program with the debugger and stop it first.")); return; }
	bool ok = false;
	auto address = m_addr->text().trimmed();
	if (address.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) address.remove(0, 2);
	const quint64 start = address.toULongLong(&ok, 16);
	if (!ok) { m_status->setText(tr("Enter a start address in hex, e.g. 0x7ffeefbff000.")); return; }
	const int count = m_sizeEdit->text().trimmed().toInt(&ok);
	if (!ok || count < 1 || count > 1048576 || quint64(count - 1) > std::numeric_limits<quint64>::max() - start) {
		m_status->setText(tr("Enter a byte count between 1 and 1048576.")); return;
	}
	const auto target = MemoryScan::parse(type(), m_value->text());
	if (target.isEmpty()) { m_status->setText(tr("Enter a valid value for the selected type.")); return; }
	resetScan();
	m_busy = true; m_status->setText(tr("Reading memory…"));
	const auto generation = m_generation; const auto t = type(); QPointer<MemoryScanner> self(this);
	DebugManager::instance().readMemory(start, count, [self, generation, start, t, target](const QByteArray &buf, bool good) {
		if (!self || self->m_generation != generation) return;
		self->m_busy = false;
		if (!good || buf.isEmpty()) { self->m_status->setText(tr("Could not read that memory.")); return; }
		self->m_start = start; self->m_size = buf.size(); self->m_cands.clear();
		for (quint64 address : MemoryScan::first(start, buf, t, target))
			self->m_cands.append({ address, buf.mid(qsizetype(address - start), MemoryScan::size(t)) });
		self->m_scanned = true; self->refreshTable();
	});
}

void MemoryScanner::nextScan()
{
	if (m_busy) return;
	if (!m_scanned) { firstScan(); return; }
	if (!DebugManager::instance().isStopped()) { m_status->setText(tr("No paused debug session.")); return; }
	const auto t = type(); const auto how = Compare(m_cmpBox->currentIndex());
	const auto target = MemoryScan::parse(t, m_value->text());
	if (how == Compare::Exact && target.isEmpty()) { m_status->setText(tr("Enter a valid value for the selected type.")); return; }
	const auto generation = m_generation; QPointer<MemoryScanner> self(this);
	m_busy = true; m_status->setText(tr("Reading memory…"));
	DebugManager::instance().readMemory(m_start, m_size, [self, generation, t, target, how](const QByteArray &buf, bool good) {
		if (!self || self->m_generation != generation) return;
		self->m_busy = false;
		if (!good) { self->m_status->setText(tr("Could not read that memory.")); return; }
		QList<Candidate> kept;
		for (auto candidate : self->m_cands) {
			const auto offset = qsizetype(candidate.address - self->m_start);
			if (offset > buf.size() - MemoryScan::size(t)) continue;
			const auto value = buf.mid(offset, MemoryScan::size(t));
			if (MemoryScan::keep(how, t, candidate.last, value, target)) { candidate.last = value; kept.append(candidate); }
		}
		self->m_cands = kept; self->refreshTable();
	});
}

void MemoryScanner::refreshTable()
{
	m_updating = true;
	const int shown = qMin(m_cands.size(), 2000);
	m_table->setRowCount(shown);
	for (int i = 0; i < shown; ++i) {
		const auto &candidate = m_cands[i];
		m_table->setItem(i, 0, new QTableWidgetItem(QStringLiteral("0x%1").arg(candidate.address, 0, 16)));
		m_table->setItem(i, 1, new QTableWidgetItem(MemoryScan::format(type(), candidate.last)));
		auto *freeze = new QTableWidgetItem;
		freeze->setData(Qt::UserRole, QVariant::fromValue(candidate.address));
		freeze->setCheckState(m_frozen.contains(candidate.address) ? Qt::Checked : Qt::Unchecked);
		m_table->setItem(i, 2, freeze);
	}
	m_status->setText(tr("%1 result(s)%2").arg(m_cands.size()).arg(m_cands.size() > shown ? tr(" (showing first %1)").arg(shown) : QString()));
	m_updating = false;
}

void MemoryScanner::editRow(int row)
{
	if (m_busy || row < 0 || row >= m_cands.size()) return;
	if (!DebugManager::instance().isStopped()) { m_status->setText(tr("No paused debug session.")); return; }
	const auto generation = m_generation; const auto t = type(); const auto address = m_cands[row].address;
	bool ok = false;
	const auto text = QInputDialog::getText(this, tr("Set value"), QStringLiteral("0x%1").arg(address,0,16), QLineEdit::Normal, MemoryScan::format(t,m_cands[row].last), &ok);
	if (!ok || generation != m_generation) return;
	const auto value = MemoryScan::parse(t, text);
	if (value.isEmpty()) { m_status->setText(tr("Enter a valid value for the selected type.")); return; }
	QPointer<MemoryScanner> self(this); m_busy = true;
	DebugManager::instance().writeMemory(address, value, [self,generation,value,address](bool good) {
		if (!self || self->m_generation != generation) return;
		self->m_busy = false;
		if (!good) { self->m_status->setText(tr("Write failed.")); return; }
		for (auto &candidate : self->m_cands) if (candidate.address == address) candidate.last = value;
		if (self->m_frozen.contains(address)) self->m_frozen[address] = value;
		self->refreshTable();
	});
}

void MemoryScanner::writeFrozen()
{
	if (!DebugManager::instance().isStopped() || m_freezePending || m_busy || m_frozen.isEmpty()) return;
	const auto keys = m_frozen.keys(); const auto generation = m_generation;
	QPointer<MemoryScanner> self(this);
	// At most 64 outstanding writes. Large selections rotate through batches rather than
	// enqueueing thousands of requests every tick when an adapter is slow.
	const int count = qMin<qsizetype>(64, keys.size()); m_freezePending = count;
	for (int i = 0; i < count; ++i) {
		const auto address = keys[(m_freezeOffset + i) % keys.size()];
		DebugManager::instance().writeMemory(address, m_frozen.value(address), [self,generation,address](bool good) {
			if (!self || self->m_generation != generation) return;
			--self->m_freezePending;
			if (!good) { self->m_frozen.remove(address); self->refreshTable(); self->m_status->setText(tr("Write failed.")); }
			if (self->m_frozen.isEmpty()) self->m_freezeTimer->stop();
		});
	}
	m_freezeOffset = (m_freezeOffset + count) % keys.size();
}

void MemoryScanner::pointerScan(quint64 target)
{
	if (!DebugManager::instance().isStopped()) { m_status->setText(tr("No paused debug session.")); return; }
	if (m_size <= 0) { m_status->setText(tr("Scan a region first, then search it for pointers.")); return; }
	// shortcut: 64-bit pointers, depth 1, searches only the scanned region; add a width toggle and
	// multi-level chains if this is too shallow in practice.
	QPointer<MemoryScanner> self(this);
	const quint64 start = m_start; const int size = m_size;
	DebugManager::instance().readMemory(start, size, [self, start, target](const QByteArray &buf, bool good) {
		if (!self) return;
		if (!good) { self->m_status->setText(tr("Couldn't read the region.")); return; }
		const auto hits = PointerScan::pointersInto(start, buf, target, 0x800, 8);
		QString list;
		for (int i = 0; i < hits.size() && i < 100; ++i)
			list += QStringLiteral("0x%1  +0x%2\n").arg(hits[i].address, 0, 16).arg(hits[i].offset, 0, 16);
		self->m_status->setText(tr("Found %1 pointer(s) into %2 in the scanned region.").arg(hits.size()).arg(QStringLiteral("0x%1").arg(target, 0, 16)));
		if (!hits.isEmpty())
			QMessageBox::information(self, tr("Pointers to %1").arg(QStringLiteral("0x%1").arg(target, 0, 16)), list);
	});
}
