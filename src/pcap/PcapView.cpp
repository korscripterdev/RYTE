#include "pcap/PcapView.h"

#include "theme/ThemeManager.h"

#include <QAbstractTableModel>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableView>
#include <QTextBlock>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int kOffsetRole = Qt::UserRole, kLengthRole = Qt::UserRole + 1;
constexpr qint64 kMaxFile = 1024LL * 1024 * 1024; // shortcut: the whole file is read into memory; stream it past ~1 GB

} // namespace

// The packets that pass the filter, as rows.
class PacketModel : public QAbstractTableModel
{
public:
	const Pcap::Capture *capture = nullptr;
	QList<int> rows; // indexes into capture->packets
	double start = 0;

	int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(rows.size()); }
	int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 7; }
	QVariant data(const QModelIndex &index, int role) const override
	{
		if (role != Qt::DisplayRole || !capture || index.row() >= rows.size()) {
			return {};
		}
		const Pcap::Packet &p = capture->packets.at(rows.at(index.row()));
		switch (index.column()) {
		case 0: return p.number;
		case 1: return QString::number(p.time - start, 'f', 6);
		case 2: return p.source;
		case 3: return p.destination;
		case 4: return p.protocol;
		case 5: return p.originalLength;
		default: return p.info;
		}
	}
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override
	{
		if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
			return {};
		}
		const char *const names[] = { QT_TRANSLATE_NOOP("PcapView", "No."), QT_TRANSLATE_NOOP("PcapView", "Time"), QT_TRANSLATE_NOOP("PcapView", "Source"),
			QT_TRANSLATE_NOOP("PcapView", "Destination"), QT_TRANSLATE_NOOP("PcapView", "Protocol"), QT_TRANSLATE_NOOP("PcapView", "Length"),
			QT_TRANSLATE_NOOP("PcapView", "Info") };
		return PcapView::tr(names[section]);
	}
	void reset(const QList<int> &newRows)
	{
		beginResetModel();
		rows = newRows;
		endResetModel();
	}
};

bool PcapView::handles(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("pcap") || suffix == QLatin1String("pcapng") || suffix == QLatin1String("cap");
}

PcapView::PcapView(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(0);
	auto *bar = new QHBoxLayout;
	bar->setContentsMargins(8, 6, 8, 6);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter: tcp, dns, ip.addr==10.0.0.1, tcp.port==443, !arp, or any text"));
	m_filter->setClearButtonEnabled(true);
	bar->addWidget(m_filter, 1);
	auto *follow = new QPushButton(tr("Follow TCP Stream"), this);
	follow->setToolTip(tr("The selected packet's TCP conversation as text"));
	bar->addWidget(follow);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	v->addLayout(bar);

	QFont mono = RYTE_THEME.editorFont();
	mono.setStyleHint(QFont::Monospace);
	auto *split = new QSplitter(Qt::Vertical, this);
	m_model = new PacketModel;
	m_model->setParent(this);
	m_model->capture = &m_capture;
	m_table = new QTableView(split);
	m_table->setObjectName(QStringLiteral("Table"));
	m_table->setModel(m_model);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::SingleSelection);
	m_table->verticalHeader()->hide();
	m_table->verticalHeader()->setDefaultSectionSize(QFontMetrics(mono).height() + 6);
	m_table->horizontalHeader()->setStretchLastSection(true);
	m_table->setFont(mono);
	m_table->setWordWrap(false);
	auto *lower = new QSplitter(Qt::Horizontal, split);
	m_tree = new QTreeWidget(lower);
	m_tree->setHeaderLabels({ tr("Field"), tr("Value") });
	m_tree->setUniformRowHeights(true);
	m_hex = new QPlainTextEdit(lower);
	m_hex->setReadOnly(true);
	m_hex->setFont(mono);
	m_hex->setLineWrapMode(QPlainTextEdit::NoWrap);
	lower->setSizes({ 500, 500 });
	split->setSizes({ 500, 300 });
	v->addWidget(split, 1);

	connect(m_filter, &QLineEdit::textChanged, this, &PcapView::applyFilter);
	connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex &index) { showPacket(index.row()); });
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) { highlight(item); });
	connect(follow, &QPushButton::clicked, this, &PcapView::followStream);
	reload();
}

QString PcapView::title() const
{
	return QFileInfo(m_path).fileName();
}

void PcapView::reload()
{
	QFile f(m_path);
	m_capture = {};
	if (f.size() > kMaxFile) {
		m_capture.error = tr("The capture is larger than 1 GB.");
	} else if (!f.open(QIODevice::ReadOnly)) {
		m_capture.error = f.errorString();
	} else {
		m_capture = Pcap::read(f.readAll());
	}
	m_model->start = m_capture.packets.isEmpty() ? 0 : m_capture.packets.first().time;
	applyFilter();
	m_table->resizeColumnsToContents();
	if (m_model->rowCount()) {
		m_table->selectRow(0);
	}
}

void PcapView::applyFilter()
{
	QList<int> rows;
	QString error;
	const QString filter = m_filter->text().trimmed();
	QMap<QString, int> counts;
	for (int i = 0; i < m_capture.packets.size(); ++i) {
		const Pcap::Packet &p = m_capture.packets.at(i);
		++counts[p.protocol];
		if (Pcap::matches(p, filter, &error)) {
			rows << i;
		}
	}
	m_model->reset(rows);
	// "1,234 packets · 1,200 shown · TCP 900, DNS 200, …" plus what went wrong
	QList<QPair<int, QString>> top;
	for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
		top.append({ -it.value(), it.key() });
	}
	std::sort(top.begin(), top.end());
	QStringList parts;
	for (int i = 0; i < top.size() && i < 5; ++i) {
		parts << QStringLiteral("%1 %2").arg(top.at(i).second).arg(-top.at(i).first);
	}
	QString text = tr("%n packet(s)", nullptr, int(m_capture.packets.size()));
	if (!filter.isEmpty()) {
		text += QStringLiteral(" · ") + tr("%n shown", nullptr, int(rows.size()));
	}
	if (!parts.isEmpty()) {
		text += QStringLiteral(" · ") + parts.join(QStringLiteral(", "));
	}
	if (!error.isEmpty()) {
		text += QStringLiteral(" · ") + tr("not understood: %1").arg(error);
	}
	if (!m_capture.error.isEmpty()) {
		text += QStringLiteral(" · ") + m_capture.error;
	}
	m_status->setText(text);
	m_status->setToolTip(m_capture.format);
}

void PcapView::showPacket(int row)
{
	m_tree->clear();
	m_hex->clear();
	m_packet = row >= 0 && row < m_model->rows.size() ? m_model->rows.at(row) : -1;
	if (m_packet < 0) {
		return;
	}
	Pcap::Packet p = m_capture.packets.at(m_packet);
	QList<Pcap::Field> tree;
	Pcap::decode(p, &tree);
	const std::function<void(QTreeWidgetItem *, const QList<Pcap::Field> &)> add = [&](QTreeWidgetItem *parent, const QList<Pcap::Field> &fields) {
		for (const Pcap::Field &f : fields) {
			auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
			item->setText(0, f.name);
			item->setText(1, f.value);
			item->setToolTip(1, f.value);
			item->setData(0, kOffsetRole, f.offset);
			item->setData(0, kLengthRole, f.length);
			add(item, f.children);
		}
	};
	add(nullptr, tree);
	m_tree->expandToDepth(0);
	if (QTreeWidgetItem *frame = m_tree->topLevelItem(0)) {
		frame->setExpanded(false); // the layers matter more than the frame
	}
	m_tree->resizeColumnToContents(0);
	// 16 bytes a line: offset, hex, text
	QString hex;
	for (int at = 0; at < p.data.size(); at += 16) {
		const QByteArray line = p.data.mid(at, 16);
		QString text;
		for (const char ch : line) {
			text += uchar(ch) >= 32 && uchar(ch) < 127 ? QChar(ch) : QChar('.');
		}
		hex += QStringLiteral("%1  %2  %3\n").arg(at, 4, 16, QLatin1Char('0')).arg(QString::fromLatin1(line.toHex(' ')), -47).arg(text);
	}
	m_hex->setPlainText(hex);
}

void PcapView::highlight(QTreeWidgetItem *item)
{
	QList<QTextEdit::ExtraSelection> marks;
	const int offset = item ? item->data(0, kOffsetRole).toInt() : -1, length = item ? item->data(0, kLengthRole).toInt() : 0;
	QColor color = RYTE_THEME.theme().color(QStringLiteral("accent"));
	color.setAlpha(90);
	for (int i = qMax(offset, 0); offset >= 0 && i < offset + length; ++i) {
		const QTextBlock line = m_hex->document()->findBlockByNumber(i / 16);
		if (!line.isValid()) {
			break;
		}
		QTextEdit::ExtraSelection mark;
		mark.cursor = QTextCursor(line);
		mark.cursor.setPosition(line.position() + 6 + (i % 16) * 3);
		mark.cursor.setPosition(mark.cursor.position() + 2, QTextCursor::KeepAnchor);
		mark.format.setBackground(color);
		marks << mark;
	}
	m_hex->setExtraSelections(marks);
}

void PcapView::followStream()
{
	if (m_packet < 0 || m_capture.packets.at(m_packet).stream.isEmpty()) {
		m_status->setText(tr("Select a TCP packet to follow its stream."));
		return;
	}
	const QString stream = m_capture.packets.at(m_packet).stream;
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(stream);
	dialog->resize(820, 560);
	auto *v = new QVBoxLayout(dialog);
	auto *text = new QPlainTextEdit(dialog);
	text->setReadOnly(true);
	QFont mono = RYTE_THEME.editorFont();
	mono.setStyleHint(QFont::Monospace);
	text->setFont(mono);
	const QString body = Pcap::followStream(m_capture, stream);
	text->setPlainText(body.isEmpty() ? tr("The stream carries no data.") : body);
	v->addWidget(text, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	QPushButton *only = buttons->addButton(tr("Show Only This Stream"), QDialogButtonBox::ActionRole);
	const Pcap::Packet &p = m_capture.packets.at(m_packet);
	connect(only, &QPushButton::clicked, dialog, [this, dialog, p] {
		m_filter->setText(QStringLiteral("ip.addr==%1 ip.addr==%2 tcp.port==%3 tcp.port==%4").arg(p.source, p.destination).arg(p.ports[0]).arg(p.ports[1]));
		dialog->close();
	});
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
	v->addWidget(buttons);
	dialog->show();
}
