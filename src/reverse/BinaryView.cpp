#include "reverse/BinaryView.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int kOffsetRole = Qt::UserRole;
constexpr int kMaxStrings = 50000;

QString hex(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

} // namespace

BinaryView::BinaryView(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("hack")); // opens in Hackable Studio
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 12, 16, 8);
	m_summary = new QLabel(this);
	m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_summary->setWordWrap(true);
	auto *top = new QHBoxLayout;
	top->addWidget(m_summary, 1);
	auto *reverse = new QPushButton(tr("Open for Reversing…"), this);
	reverse->setToolTip(tr("Disassembly, control-flow graph and decompiled C"));
	connect(reverse, &QPushButton::clicked, this, [this] { emit reverseRequested(m_path); });
	top->addWidget(reverse, 0, Qt::AlignTop);
	layout->addLayout(top);
	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	layout->addWidget(m_tabs, 1);
	m_sections = addTable(tr("Sections"), { tr("Name"), tr("Address"), tr("Offset"), tr("Size"), tr("Flags"), tr("Entropy") });
	m_symbols = addTable(tr("Symbols"), { tr("Name"), tr("Address"), tr("Size"), tr("Kind") });
	m_imports = addTable(tr("Imports"), { tr("Name"), tr("Library"), tr("Address") });
	m_exports = addTable(tr("Exports"), { tr("Name"), tr("Address"), tr("Kind") });
	m_libraries = addTable(tr("Libraries"), { tr("Name") });
	m_strings = addTable(tr("Strings"), { tr("Offset"), tr("Type"), tr("Text") });
	fill();
}

QString BinaryView::title() const
{
	return QFileInfo(m_path).fileName();
}

void BinaryView::reload()
{
	fill();
}

QTreeWidget *BinaryView::addTable(const QString &title, const QStringList &columns)
{
	auto *page = new QWidget(m_tabs);
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(0, 6, 0, 0);
	auto *filter = new QLineEdit(page);
	filter->setPlaceholderText(tr("Filter"));
	filter->setClearButtonEnabled(true);
	auto *tree = new QTreeWidget(page);
	tree->setObjectName(QStringLiteral("Table"));
	tree->setHeaderLabels(columns);
	tree->setRootIsDecorated(false);
	tree->setUniformRowHeights(true);
	tree->setSortingEnabled(true);
	tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	tree->setContextMenuPolicy(Qt::CustomContextMenu);
	tree->header()->setStretchLastSection(true);
	v->addWidget(filter);
	v->addWidget(tree, 1);
	m_tabs->addTab(page, title);
	connect(filter, &QLineEdit::textChanged, tree, [tree](const QString &text) {
		for (int i = 0; i < tree->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = tree->topLevelItem(i);
			bool match = text.isEmpty();
			for (int c = 0; !match && c < tree->columnCount(); ++c) {
				match = item->text(c).contains(text, Qt::CaseInsensitive);
			}
			item->setHidden(!match);
		}
	});
	connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QVariant offset = item->data(0, kOffsetRole);
		if (offset.isValid() && offset.toLongLong() >= 0) {
			emit openHexRequested(m_path, offset.toLongLong());
		}
	});
	connect(tree, &QTreeWidget::customContextMenuRequested, this, [this, tree](const QPoint &pos) {
		QMenu menu(tree);
		menu.addAction(tr("Copy"), tree, [tree] {
			QStringList lines;
			for (QTreeWidgetItem *item : tree->selectedItems()) {
				QStringList cells;
				for (int c = 0; c < tree->columnCount(); ++c) {
					cells << item->text(c);
				}
				lines << cells.join(QLatin1Char('\t'));
			}
			QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
		});
		QTreeWidgetItem *item = tree->itemAt(pos);
		if (item && item->data(0, kOffsetRole).toLongLong() >= 0 && item->data(0, kOffsetRole).isValid()) {
			menu.addAction(tr("Show in Hex Editor"), this, [this, item] { emit openHexRequested(m_path, item->data(0, kOffsetRole).toLongLong()); });
		}
		menu.exec(tree->viewport()->mapToGlobal(pos));
	});
	return tree;
}

void BinaryView::fill()
{
	for (QTreeWidget *t : { m_sections, m_symbols, m_imports, m_exports, m_libraries, m_strings }) {
		t->setSortingEnabled(false);
		t->clear();
	}
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) {
		m_summary->setText(tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), f.errorString()));
		return;
	}
	// Mapped, not read: a 2 GB file costs no memory until the parts we touch.
	const qint64 size = f.size();
	uchar *mapped = size > 0 ? f.map(0, size) : nullptr;
	const QByteArray data = mapped ? QByteArray::fromRawData(reinterpret_cast<const char *>(mapped), size) : f.readAll();
	m_info = BinaryFile::parse(data);

	QStringList lines;
	lines << QStringLiteral("<b>%1</b> · %2 · %3-bit%4 · %5").arg(m_info.format.toHtmlEscaped(), m_info.arch.toHtmlEscaped()).arg(m_info.bits)
				 .arg(m_info.bigEndian ? QStringLiteral(" big-endian") : QString(), m_info.type.toHtmlEscaped());
	if (m_info.entry) {
		lines << tr("Entry point %1, image base %2").arg(hex(m_info.entry), hex(m_info.imageBase));
	}
	lines << tr("%1 · %2 sections, %3 symbols, %4 imports, %5 exports")
				 .arg(QLocale().formattedDataSize(size))
				 .arg(m_info.sections.size())
				 .arg(m_info.symbols.size())
				 .arg(m_info.imports.size())
				 .arg(m_info.exports.size());
	lines << QStringLiteral("SHA-256 %1").arg(QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
	for (const QString &note : std::as_const(m_info.notes)) {
		lines << note.toHtmlEscaped();
	}
	if (!m_info.error.isEmpty()) {
		lines << QStringLiteral("<span style='color:#e5534b'>%1</span>").arg(m_info.error.toHtmlEscaped());
	}
	m_summary->setText(lines.join(QStringLiteral("<br>")));

	const auto row = [](QTreeWidget *tree, const QStringList &cells, qint64 offset) {
		auto *item = new QTreeWidgetItem(tree, cells);
		item->setData(0, kOffsetRole, offset);
		return item;
	};
	for (const BinaryFile::Section &s : std::as_const(m_info.sections)) {
		QTreeWidgetItem *item = row(m_sections, { s.name, hex(s.address), hex(s.offset), QLocale().toString(qulonglong(s.size)), s.flags,
			s.size ? QString::number(s.entropy, 'f', 2) : QString() }, s.size ? qint64(s.offset) : -1);
		if (s.entropy > 7.2) {
			item->setToolTip(5, tr("Close to random: packed, compressed or encrypted data"));
			item->setForeground(5, QColor(0xe5, 0x53, 0x4b));
		}
	}
	for (const BinaryFile::Symbol &s : std::as_const(m_info.symbols)) {
		row(m_symbols, { s.name, hex(s.address), s.size ? QString::number(s.size) : QString(), s.kind }, BinaryFile::offsetOf(m_info, s.address));
	}
	for (const BinaryFile::Symbol &s : std::as_const(m_info.imports)) {
		row(m_imports, { s.name, s.library, s.address ? hex(s.address) : QString() }, -1);
	}
	for (const BinaryFile::Symbol &s : std::as_const(m_info.exports)) {
		row(m_exports, { s.name, hex(s.address), s.kind }, BinaryFile::offsetOf(m_info, s.address));
	}
	for (const QString &lib : std::as_const(m_info.libraries)) {
		row(m_libraries, { lib }, -1);
	}
	const QList<BinaryFile::StringHit> found = BinaryFile::strings(data, 5, kMaxStrings);
	for (const BinaryFile::StringHit &s : found) {
		row(m_strings, { hex(s.offset), s.wide ? QStringLiteral("UTF-16") : QStringLiteral("ASCII"), s.text }, qint64(s.offset));
	}
	if (found.size() >= kMaxStrings) {
		m_tabs->setTabToolTip(5, tr("Showing the first %1 strings").arg(kMaxStrings));
	}
	const QList<QPair<QTreeWidget *, qsizetype>> counts { { m_sections, m_info.sections.size() }, { m_symbols, m_info.symbols.size() },
		{ m_imports, m_info.imports.size() }, { m_exports, m_info.exports.size() }, { m_libraries, m_info.libraries.size() }, { m_strings, found.size() } };
	const QStringList names { tr("Sections"), tr("Symbols"), tr("Imports"), tr("Exports"), tr("Libraries"), tr("Strings") };
	for (int i = 0; i < counts.size(); ++i) {
		m_tabs->setTabText(i, QStringLiteral("%1 (%2)").arg(names.at(i)).arg(counts.at(i).second));
		counts.at(i).first->setSortingEnabled(true);
		counts.at(i).first->sortByColumn(-1, Qt::AscendingOrder); // keep file order until a header is clicked
		for (int c = 0; c < counts.at(i).first->columnCount() - 1; ++c) {
			counts.at(i).first->resizeColumnToContents(c);
		}
	}
	if (mapped) {
		f.unmap(mapped); // everything shown was copied out of it
	}
}
