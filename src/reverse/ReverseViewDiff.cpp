// Comparing two builds of a program in the reversing workspace (the Compare page).
#include "reverse/ReverseView.h"

#include "reverse/Signatures.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

constexpr int kPairRole = Qt::UserRole;
constexpr int kSortRole = Qt::UserRole + 1;
enum Column { StatusColumn, SimilarityColumn, ThisColumn, ThisAddressColumn, OtherColumn, OtherAddressColumn, HowColumn };

class PairItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;
	bool operator<(const QTreeWidgetItem &other) const override
	{
		const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
		const QVariant a = data(column, kSortRole), b = other.data(column, kSortRole);
		return a.isValid() && b.isValid() ? a.toDouble() < b.toDouble() : text(column).compare(other.text(column), Qt::CaseInsensitive) < 0;
	}
};

QString address(quint64 v)
{
	return QStringLiteral("%1").arg(v, 8, 16, QLatin1Char('0'));
}

} // namespace

QWidget *ReverseView::buildComparePage()
{
	auto *page = new QWidget(m_pages);
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(8, 6, 8, 0);
	v->setSpacing(4);
	auto *row = new QHBoxLayout;
	m_compareSummary = new QLabel(tr("Compare this binary with another build of it: which functions are the same, which changed, which are new."), page);
	m_compareSummary->setWordWrap(true);
	m_compareFilter = new QComboBox(page);
	m_compareFilter->addItems({ tr("All functions"), tr("Changed"), tr("Only in this file"), tr("Only in the other file") });
	auto *pick = new QToolButton(page);
	pick->setText(tr("Compare with…"));
	pick->setAutoRaise(true);
	connect(pick, &QToolButton::clicked, this, [this] { compareWith(); });
	row->addWidget(m_compareSummary, 1);
	row->addWidget(m_compareFilter);
	row->addWidget(pick);
	v->addLayout(row);
	m_compareList = new QTreeWidget(page);
	m_compareList->setObjectName(QStringLiteral("Table"));
	m_compareList->setHeaderLabels({ tr("Status"), tr("Similarity"), tr("This file"), tr("Address"), tr("Other file"), tr("Address"), tr("Matched by") });
	m_compareList->setToolTip(tr("Double-click a changed function to see both versions side by side"));
	m_compareList->setRootIsDecorated(false);
	m_compareList->setUniformRowHeights(true);
	m_compareList->setAllColumnsShowFocus(true);
	m_compareList->setSortingEnabled(true);
	m_compareList->header()->setStretchLastSection(false);
	m_compareList->header()->setSectionResizeMode(ThisColumn, QHeaderView::Stretch);
	m_compareList->header()->setSectionResizeMode(OtherColumn, QHeaderView::Stretch);
	QFont mono = RYTE_THEME.editorFont();
	mono.setStyleHint(QFont::Monospace);
	m_compareList->setFont(mono);
	v->addWidget(m_compareList, 1);
	connect(m_compareFilter, &QComboBox::currentIndexChanged, this, [this] { fillCompare(); });
	connect(m_compareList, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { showPair(item->data(0, kPairRole).toInt()); });
	connect(&m_compare, &QFutureWatcher<Comparison>::finished, this, [this] {
		if (!m_compare.isCanceled()) {
			m_pairs = m_compare.result().pairs;
			m_otherFunctions = m_compare.result().other;
			fillCompare();
		}
	});
	return page;
}

void ReverseView::compareWith()
{
	showPage(Compare);
	if (m_scan.isRunning() || m_scanned.isEmpty()) {
		m_status->setText(tr("Still analyzing this file; compare when the function list is ready"));
		return;
	}
	const QString other = QFileDialog::getOpenFileName(this, tr("Compare with Another Build"), QFileInfo(m_path).absolutePath());
	if (other.isEmpty()) {
		return;
	}
	QFile f(other);
	if (!f.open(QIODevice::ReadOnly)) {
		m_status->setText(tr("Could not read %1: %2").arg(QDir::toNativeSeparators(other), f.errorString()));
		return;
	}
	BinaryDiff::Side b;
	b.data = f.readAll();
	b.info = BinaryFile::parse(b.data);
	b.arch = m_arch; // shortcut: the other file is read as this file's CPU; comparing builds for two CPUs isn't meaningful anyway.
	if (b.info.format != m_info.format || (!b.info.arch.isEmpty() && b.info.arch != m_info.arch)) {
		m_status->setText(tr("%1 is %2 %3, this file is %4 %5: compare two builds for the same CPU")
							  .arg(QFileInfo(other).fileName(), b.info.format, b.info.arch, m_info.format, m_info.arch));
		return;
	}
	if (m_compareCancel) {
		*m_compareCancel = true;
	}
	m_compare.cancel();
	m_comparePath = other;
	m_otherSide = b;
	m_pairs.clear();
	m_compareList->clear();
	m_compareSummary->setText(tr("Comparing with %1…").arg(QFileInfo(other).fileName()));
	BinaryDiff::Side a { m_arch, m_info, m_data, m_scanned };
	auto cancel = std::make_shared<std::atomic_bool>(false);
	m_compareCancel = cancel;
	const QList<Signatures::Signature> signatures = Signatures::loadFor(m_arch);
	m_compare.setFuture(QtConcurrent::run([a, b, cancel, signatures]() mutable {
		FunctionScanner::Limits limits;
		const QHash<quint64, QString> seeds = FunctionScanner::seeds(b.info);
		b.functions = FunctionScanner::scan(b.arch, b.info, b.data, seeds.isEmpty() && b.info.format.isEmpty() ? QHash<quint64, QString> { { 0, QStringLiteral("start") } } : seeds,
			limits, cancel.get()).functions;
		const QHash<quint64, QString> library = Signatures::apply(signatures, b.info, b.data, b.functions);
		for (FunctionScanner::Function &f : b.functions) {
			if (library.contains(f.address)) {
				f.name = library.value(f.address);
			}
		}
		return Comparison { BinaryDiff::compare(a, b, cancel.get()), b.functions };
	}));
}

void ReverseView::fillCompare()
{
	m_compareList->setSortingEnabled(false);
	m_compareList->clear();
	const QStringList statuses { tr("identical"), tr("changed"), tr("only here"), tr("only there") };
	const QStringList hows { QString(), tr("name"), tr("same code"), tr("calls") };
	const QColor changed = RYTE_THEME.theme().color(QStringLiteral("warning"));
	const QColor added = RYTE_THEME.theme().color(QStringLiteral("success"));
	const QColor removed = RYTE_THEME.theme().color(QStringLiteral("error"));
	int counts[4] = {};
	QList<QTreeWidgetItem *> items;
	for (int i = 0; i < m_pairs.size(); ++i) {
		const BinaryDiff::Pair &p = m_pairs.at(i);
		++counts[p.status];
		const int filter = m_compareFilter->currentIndex();
		if ((filter == 1 && p.status != BinaryDiff::Pair::Changed) || (filter == 2 && p.status != BinaryDiff::Pair::OnlyA)
			|| (filter == 3 && p.status != BinaryDiff::Pair::OnlyB)) {
			continue;
		}
		auto *item = new PairItem;
		const bool hasA = p.status != BinaryDiff::Pair::OnlyB, hasB = p.status != BinaryDiff::Pair::OnlyA;
		item->setText(StatusColumn, statuses.at(p.status));
		item->setText(SimilarityColumn, hasA && hasB ? QStringLiteral("%1%").arg(qRound(p.similarity * 100)) : QString());
		item->setText(ThisColumn, hasA ? nameAt(p.a) : QString());
		item->setText(ThisAddressColumn, hasA ? address(p.a) : QString());
		item->setText(OtherColumn, hasB ? p.nameB : QString());
		item->setText(OtherAddressColumn, hasB ? address(p.b) : QString());
		item->setText(HowColumn, hows.at(p.how));
		item->setData(0, kPairRole, i);
		item->setData(StatusColumn, kSortRole, int(p.status) == 0 ? 3 : int(p.status) - 1); // changed first, identical last
		item->setData(SimilarityColumn, kSortRole, hasA && hasB ? p.similarity : 2.0);
		item->setData(ThisAddressColumn, kSortRole, double(p.a));
		item->setData(OtherAddressColumn, kSortRole, double(p.b));
		if (p.status != BinaryDiff::Pair::Identical) {
			item->setForeground(StatusColumn, p.status == BinaryDiff::Pair::Changed ? changed : p.status == BinaryDiff::Pair::OnlyB ? added : removed);
		}
		items << item;
	}
	m_compareList->addTopLevelItems(items);
	m_compareList->setSortingEnabled(true);
	m_compareList->sortByColumn(StatusColumn, Qt::AscendingOrder);
	for (int c : { StatusColumn, SimilarityColumn, ThisAddressColumn, OtherAddressColumn, HowColumn }) {
		m_compareList->resizeColumnToContents(c);
	}
	if (!m_comparePath.isEmpty() && !m_compare.isRunning()) {
		m_compareSummary->setText(tr("%1 ↔ %2 · %3 changed · %4 identical · %5 only here · %6 only there")
									  .arg(QFileInfo(m_path).fileName(), QFileInfo(m_comparePath).fileName())
									  .arg(counts[BinaryDiff::Pair::Changed])
									  .arg(counts[BinaryDiff::Pair::Identical])
									  .arg(counts[BinaryDiff::Pair::OnlyA])
									  .arg(counts[BinaryDiff::Pair::OnlyB]));
	}
	m_pageButtons.at(Compare)->setText(counts[BinaryDiff::Pair::Changed] ? tr("Compare · %1").arg(counts[BinaryDiff::Pair::Changed]) : tr("Compare"));
}

void ReverseView::showPair(int index)
{
	if (index < 0 || index >= m_pairs.size()) {
		return;
	}
	const BinaryDiff::Pair &p = m_pairs.at(index);
	if (p.status == BinaryDiff::Pair::OnlyA || p.status == BinaryDiff::Pair::Identical) {
		showFunction(p.a, true);
		showPage(Disassembly);
		return;
	}
	// Targets on the other side carry this side's names where the functions were matched, so a call reads the same on both.
	QHash<quint64, QString> otherNames;
	for (const FunctionScanner::Function &f : std::as_const(m_otherFunctions)) {
		otherNames.insert(f.address, f.name);
	}
	for (const BinaryDiff::Pair &q : std::as_const(m_pairs)) {
		if (q.status == BinaryDiff::Pair::Identical || q.status == BinaryDiff::Pair::Changed) {
			otherNames.insert(q.b, nameAt(q.a));
		}
	}
	const QString otherName = p.status == BinaryDiff::Pair::OnlyB ? p.nameB : nameAt(p.a);
	const QStringList left = p.status == BinaryDiff::Pair::OnlyB ? QStringList()
																 : BinaryDiff::body(m_arch, m_info, m_data, p.a, [this](quint64 a) { return nameOf(a); });
	const QStringList right = BinaryDiff::body(m_otherSide.arch, m_otherSide.info, m_otherSide.data, p.b, [&](quint64 a) { return otherNames.value(a); });
	const QString leftLabel = QStringLiteral("%1 · %2 0x%3").arg(QFileInfo(m_path).fileName(), nameAt(p.a)).arg(p.a, 0, 16);
	const QString rightLabel = QStringLiteral("%1 · %2 0x%3").arg(QFileInfo(m_comparePath).fileName(), p.nameB).arg(p.b, 0, 16);
	emit diffRequested(otherName, leftLabel, left.join(QLatin1Char('\n')) + QLatin1Char('\n'), rightLabel, right.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}
