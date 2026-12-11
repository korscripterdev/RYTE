#include "profiler/ProfileView.h"

#include "profiler/ProfileRunner.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QTabWidget>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

namespace {

enum Column { ColFunction, ColSelf, ColSelfPct, ColTotal, ColTotalPct, ColLocation };

class NumberItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;
	bool operator<(const QTreeWidgetItem &other) const override
	{
		const int c = treeWidget() ? treeWidget()->sortColumn() : 0;
		if (c == ColFunction || c == ColLocation) {
			return text(c).compare(other.text(c), Qt::CaseInsensitive) < 0;
		}
		return data(c, Qt::UserRole).toLongLong() < other.data(c, Qt::UserRole).toLongLong();
	}
};

QString percent(qint64 part, qint64 whole)
{
	return whole > 0 ? QStringLiteral("%1%").arg(100.0 * double(part) / double(whole), 0, 'f', 1) : QStringLiteral("–");
}

// Warm colors that stay the same for a function between runs.
QColor colorFor(const QString &name)
{
	const uint h = qHash(name);
	return QColor::fromHsv(int(h % 45), 140 + int((h >> 8) % 70), 225 + int((h >> 16) % 30));
}

} // namespace

FlameGraph::FlameGraph(QWidget *parent)
	: QWidget(parent)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

int FlameGraph::rowHeight() const
{
	return fontMetrics().height() + 6;
}

QSize FlameGraph::sizeHint() const
{
	return QSize(400, (m_depth + 1) * rowHeight());
}

void FlameGraph::setProfile(const Profile *profile)
{
	m_profile = profile;
	m_zoom = 0;
	layoutBoxes();
}

void FlameGraph::setHighlight(const QString &text)
{
	m_highlight = text;
	update();
}

void FlameGraph::zoomTo(int node)
{
	m_zoom = node;
	layoutBoxes();
	emit zoomChanged(node);
}

void FlameGraph::layoutBoxes()
{
	m_boxes.clear();
	m_depth = 0;
	if (!m_profile || m_profile->isEmpty()) {
		setFixedHeight(rowHeight());
		update();
		return;
	}
	const qreal width = qMax(1, this->width());
	const qreal row = rowHeight();
	// The zoomed node's callers keep the full width above it.
	QList<int> chain;
	for (int n = m_zoom; n >= 0; n = m_profile->node(n).parent) {
		chain.prepend(n);
	}
	for (int i = 0; i < chain.size() - 1; ++i) {
		m_boxes.append({ chain.at(i), QRectF(0, i * row, width, row - 1) });
	}
	const int base = int(chain.size()) - 1;
	std::function<void(int, qreal, qreal, int)> place = [&](int node, qreal x, qreal w, int depth) {
		if (w < 0.5) {
			return;
		}
		m_boxes.append({ node, QRectF(x, depth * row, w, row - 1) });
		m_depth = qMax(m_depth, depth);
		const ProfileNode &n = m_profile->node(node);
		qreal cx = x;
		for (int c : n.children) {
			const qreal cw = n.total > 0 ? w * double(m_profile->node(c).total) / double(n.total) : 0;
			place(c, cx, cw, depth + 1);
			cx += cw;
		}
	};
	place(m_zoom, 0, width, base);
	setFixedHeight((m_depth + 1) * rowHeight());
	update();
}

int FlameGraph::nodeAt(const QPointF &pos) const
{
	for (const Box &b : m_boxes) {
		if (b.rect.contains(pos)) {
			return b.node;
		}
	}
	return -1;
}

void FlameGraph::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const Theme &theme = RYTE_THEME.theme();
	p.fillRect(rect(), theme.color("editorBackground"));
	if (!m_profile) {
		return;
	}
	const QString needle = m_highlight.trimmed();
	for (const Box &b : std::as_const(m_boxes)) {
		const ProfileNode &n = m_profile->node(b.node);
		QColor fill = b.node == 0 ? theme.color("surfaceAlt") : colorFor(n.name);
		const bool match = !needle.isEmpty() && n.name.contains(needle, Qt::CaseInsensitive);
		if (match) {
			fill = theme.color("accent");
		} else if (!needle.isEmpty()) {
			fill = fill.darker(170);
		}
		if (b.node == m_hover) {
			fill = fill.lighter(115);
		}
		p.fillRect(b.rect, fill);
		if (b.rect.width() > 24) {
			p.setPen(b.node == 0 || match ? theme.color(b.node == 0 ? "text" : "accentText") : QColor(20, 20, 20));
			const QRectF textRect = b.rect.adjusted(4, 0, -3, 0);
			const QString label = b.node == 0 ? tr("all (%n sample(s))", nullptr, int(qMin<qint64>(n.total, INT_MAX))) : n.name;
			p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(label, Qt::ElideRight, int(textRect.width())));
		}
	}
}

void FlameGraph::mousePressEvent(QMouseEvent *event)
{
	const int node = nodeAt(event->position());
	if (event->button() != Qt::LeftButton || node < 0) {
		return;
	}
	// A caller above the zoomed box zooms out to it; anything else zooms in.
	zoomTo(node == m_zoom ? qMax(0, m_profile->node(node).parent) : node);
}

void FlameGraph::mouseDoubleClickEvent(QMouseEvent *event)
{
	const int node = nodeAt(event->position());
	if (node > 0) {
		emit openRequested(node);
	}
}

void FlameGraph::mouseMoveEvent(QMouseEvent *event)
{
	const int node = nodeAt(event->position());
	if (node != m_hover) {
		m_hover = node;
		update();
	}
}

void FlameGraph::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Escape && m_zoom != 0) {
		zoomTo(0);
		return;
	}
	QWidget::keyPressEvent(event);
}

bool FlameGraph::event(QEvent *event)
{
	if (event->type() == QEvent::Resize) {
		layoutBoxes();
	} else if (event->type() == QEvent::ToolTip && m_profile) {
		auto *help = static_cast<QHelpEvent *>(event);
		const int node = nodeAt(help->pos());
		if (node < 0) {
			QToolTip::hideText();
			return true;
		}
		const ProfileNode &n = m_profile->node(node);
		const qint64 all = m_profile->totalSamples();
		QString tip = QStringLiteral("<b>%1</b>").arg(n.name.toHtmlEscaped());
		if (!n.module.isEmpty()) {
			tip += QStringLiteral("<br>") + tr("in %1").arg(n.module.toHtmlEscaped());
		}
		if (!n.file.isEmpty()) {
			tip += QStringLiteral("<br>") + (n.line > 0 ? QStringLiteral("%1:%2").arg(n.file.toHtmlEscaped()).arg(n.line) : n.file.toHtmlEscaped());
		}
		tip += QStringLiteral("<br>") + tr("Total: %1 samples (%2)").arg(n.total).arg(percent(n.total, all));
		tip += QStringLiteral("<br>") + tr("Self: %1 samples (%2)").arg(n.self).arg(percent(n.self, all));
		QToolTip::showText(help->globalPos(), tip, this);
		return true;
	}
	return QWidget::event(event);
}

ProfileView::ProfileView(const QString &title, QWidget *parent)
	: EditorTab(parent)
	, m_title(title)
	, m_runner(new ProfileRunner(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	auto *bar = new QHBoxLayout;
	bar->setContentsMargins(8, 4, 8, 4);
	m_stop = new QToolButton(this);
	m_stop->setIcon(RYTE_THEME.icon(QStringLiteral("stop")));
	m_stop->setText(tr("Stop"));
	m_stop->setToolTip(tr("End the program; what was sampled until now is shown"));
	m_stop->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_stop->setAutoRaise(true);
	m_reset = new QToolButton(this);
	m_reset->setIcon(RYTE_THEME.icon(QStringLiteral("zoom-out")));
	m_reset->setText(tr("Reset Zoom"));
	m_reset->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_reset->setAutoRaise(true);
	m_reset->setEnabled(false);
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Find a function"));
	m_search->setClearButtonEnabled(true);
	m_search->setMaximumWidth(260);
	m_status = new QLabel(tr("Running…"), this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_stop);
	bar->addWidget(m_reset);
	bar->addWidget(m_search);
	bar->addWidget(m_status, 1);
	layout->addLayout(bar);

	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	auto *scroll = new QScrollArea(m_tabs);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	auto *flameHost = new QWidget(scroll);
	auto *flameLayout = new QVBoxLayout(flameHost);
	flameLayout->setContentsMargins(0, 0, 0, 0);
	m_flame = new FlameGraph(flameHost);
	flameLayout->addWidget(m_flame);
	flameLayout->addStretch();
	scroll->setWidget(flameHost);
	m_table = new QTreeWidget(m_tabs);
	m_table->setRootIsDecorated(false);
	m_table->setUniformRowHeights(true);
	m_table->setSortingEnabled(true);
	m_table->setHeaderLabels({ tr("Function"), tr("Self"), tr("Self %"), tr("Total"), tr("Total %"), tr("Location") });
	m_table->header()->setSectionResizeMode(ColFunction, QHeaderView::Stretch);
	m_table->header()->setStretchLastSection(false);
	m_output = new QPlainTextEdit(m_tabs);
	m_output->setReadOnly(true);
	m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_output->setMaximumBlockCount(20000);
	m_tabs->addTab(scroll, tr("Flame Graph"));
	m_tabs->addTab(m_table, tr("Functions"));
	m_tabs->addTab(m_output, tr("Output"));
	m_tabs->setCurrentWidget(m_output); // the program's output while it runs
	layout->addWidget(m_tabs, 1);

	connect(m_stop, &QToolButton::clicked, m_runner, &ProfileRunner::stop);
	connect(m_reset, &QToolButton::clicked, this, [this] { m_flame->zoomTo(0); });
	connect(m_flame, &FlameGraph::openRequested, this, &ProfileView::openNode);
	connect(m_flame, &FlameGraph::zoomChanged, this, [this](int node) { m_reset->setEnabled(node != 0); });
	connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
		m_flame->setHighlight(text);
		for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_table->topLevelItem(i);
			item->setHidden(!text.isEmpty() && !item->text(ColFunction).contains(text, Qt::CaseInsensitive));
		}
	});
	connect(m_table, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString file = item->data(ColLocation, Qt::UserRole).toString();
		if (!file.isEmpty()) {
			emit openLocation(file, qMax(0, item->data(ColLocation, Qt::UserRole + 1).toInt() - 1), 0);
		}
	});
	connect(m_runner, &ProfileRunner::output, this, [this](const QString &text) {
		m_output->moveCursor(QTextCursor::End);
		m_output->insertPlainText(text);
	});
	connect(m_runner, &ProfileRunner::finished, this, &ProfileView::showProfile);
}

ProfileView::~ProfileView() = default;

void ProfileView::showProfile(const Profile &profile, const QString &error)
{
	m_profile = profile;
	m_stop->setEnabled(false);
	if (!error.isEmpty()) {
		m_status->setText(error);
		m_status->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
	} else {
		m_status->setText(tr("%n sample(s). Click a box to zoom in, double-click to open the source.", nullptr,
			int(qMin<qint64>(profile.totalSamples(), INT_MAX))));
	}
	m_flame->setProfile(&m_profile);
	fillTable();
	if (!profile.isEmpty()) {
		m_tabs->setCurrentIndex(0);
	}
}

void ProfileView::fillTable()
{
	m_table->setSortingEnabled(false);
	m_table->clear();
	const qint64 all = m_profile.totalSamples();
	QList<QTreeWidgetItem *> items;
	for (const ProfileFunction &f : m_profile.functions()) {
		auto *item = new NumberItem;
		item->setText(ColFunction, f.name);
		item->setToolTip(ColFunction, f.name);
		item->setText(ColSelf, QString::number(f.self));
		item->setData(ColSelf, Qt::UserRole, f.self);
		item->setText(ColSelfPct, percent(f.self, all));
		item->setData(ColSelfPct, Qt::UserRole, f.self);
		item->setText(ColTotal, QString::number(f.total));
		item->setData(ColTotal, Qt::UserRole, f.total);
		item->setText(ColTotalPct, percent(f.total, all));
		item->setData(ColTotalPct, Qt::UserRole, f.total);
		QString where = f.file.isEmpty() ? f.module : (f.line > 0 ? QStringLiteral("%1:%2").arg(QFileInfo(f.file).fileName()).arg(f.line) : QFileInfo(f.file).fileName());
		item->setText(ColLocation, where);
		item->setToolTip(ColLocation, f.file.isEmpty() ? f.module : f.file);
		item->setData(ColLocation, Qt::UserRole, location(f.file));
		item->setData(ColLocation, Qt::UserRole + 1, f.line);
		for (int c : { ColSelf, ColSelfPct, ColTotal, ColTotalPct }) {
			item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
		}
		items.append(item);
	}
	m_table->addTopLevelItems(items);
	m_table->setSortingEnabled(true);
	m_table->sortByColumn(ColSelf, Qt::DescendingOrder);
	for (int c = ColSelf; c <= ColTotalPct; ++c) {
		m_table->resizeColumnToContents(c);
	}
}

void ProfileView::setSourceRoot(const QString &dir)
{
	m_sourceRoot = dir;
}

QString ProfileView::location(const QString &name) const
{
	if (name.isEmpty() || name.startsWith(QLatin1Char('<'))) {
		return {}; // "<frozen …>", "<string>": no file to open
	}
	const QFileInfo fi(name);
	if (fi.isAbsolute()) {
		return fi.exists() ? fi.absoluteFilePath() : QString();
	}
	// macOS sample gives only the file name: look for it under the program's folder.
	if (m_sourceRoot.isEmpty()) {
		return {};
	}
	auto cached = m_found.constFind(name);
	if (cached != m_found.constEnd()) {
		return cached.value();
	}
	QString found = QDir(m_sourceRoot).filePath(name);
	if (!QFileInfo::exists(found)) {
		QDirIterator it(m_sourceRoot, { fi.fileName() }, QDir::Files, QDirIterator::Subdirectories);
		found = it.hasNext() ? it.next() : QString(); // shortcut: the first file with that name wins when a project has two
	}
	m_found.insert(name, found);
	return found;
}

void ProfileView::openNode(int node)
{
	const ProfileNode &n = m_profile.node(node);
	const QString file = location(n.file);
	if (!file.isEmpty()) {
		emit openLocation(file, qMax(0, n.line - 1), 0);
	}
}
