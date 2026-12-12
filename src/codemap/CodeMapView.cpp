#include "codemap/CodeMapView.h"

#include "codemap/CallGraph3D.h"

#include "theme/ThemeManager.h"

#include <QFutureWatcher>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <cmath>
#include <functional>
#include <numbers>

namespace {

constexpr int FileRole = Qt::UserRole;
constexpr int LineRole = Qt::UserRole + 1;
constexpr int IndexRole = Qt::UserRole + 2;

struct Node
{
	QString id, label, file;
	int line = 0;
	bool external = false; // not defined in the project
	bool focus = false;
};

// A graphics view that opens what is double-clicked and zooms with Ctrl + wheel.
class GraphView : public QGraphicsView
{
public:
	std::function<void(const QString &, int)> activated;
	using QGraphicsView::QGraphicsView;

protected:
	void mouseDoubleClickEvent(QMouseEvent *e) override
	{
		for (QGraphicsItem *item = itemAt(e->pos()); item; item = item->parentItem()) {
			if (!item->data(0).toString().isEmpty() && activated) {
				activated(item->data(0).toString(), item->data(1).toInt());
				return;
			}
		}
		QGraphicsView::mouseDoubleClickEvent(e);
	}
	void wheelEvent(QWheelEvent *e) override
	{
		if (e->modifiers() & Qt::ControlModifier) {
			const double f = std::pow(1.0015, e->angleDelta().y());
			scale(f, f);
			return;
		}
		QGraphicsView::wheelEvent(e);
	}
};

// Layers of boxes (top to bottom, or left to right) and arrows between them.
void draw(QGraphicsView *view, const QList<QList<Node>> &layers, const QList<QPair<QString, QString>> &edges, bool vertical, const QString &empty = QString())
{
	auto *scene = view->scene();
	scene->clear();
	const auto &t = RYTE_THEME.theme();
	const QColor text = t.color("text"), muted = t.color("textMuted"), border = t.color("border"), accent = t.color("accent"), back = t.color("editorBackground");
	if (layers.isEmpty() || std::all_of(layers.cbegin(), layers.cend(), [](const QList<Node> &l) { return l.isEmpty(); })) {
		auto *label = scene->addSimpleText(empty);
		label->setBrush(muted);
		scene->setSceneRect(scene->itemsBoundingRect().adjusted(-20, -20, 20, 20));
		return;
	}
	const QFontMetrics fm(view->font());
	const int h = fm.height() + 12, gapX = vertical ? 18 : 90, gapY = vertical ? 60 : 10;
	QHash<QString, QRectF> boxes;
	// Sizes first, so each layer can be centred on the widest.
	QList<double> extents;
	for (const QList<Node> &layer : layers) {
		double e = 0;
		for (const Node &n : layer) {
			e += vertical ? fm.horizontalAdvance(n.label) + 24 + gapX : h + gapY;
		}
		extents << e;
	}
	const double widest = *std::max_element(extents.cbegin(), extents.cend());
	double depth = 0;
	for (int li = 0; li < layers.size(); ++li) {
		double along = (widest - extents.at(li)) / 2;
		double layerThickness = h;
		for (const Node &n : layers.at(li)) {
			const double w = fm.horizontalAdvance(n.label) + 24;
			const QRectF r = vertical ? QRectF(along, depth, w, h) : QRectF(depth, along, w, h);
			along += vertical ? w + gapX : h + gapY;
			layerThickness = qMax(layerThickness, vertical ? double(h) : w);
			auto *box = scene->addRect(r, QPen(n.focus ? accent : border, n.focus ? 2 : 1), n.external ? Qt::NoBrush : QBrush(back));
			box->setData(0, n.file);
			box->setData(1, n.line);
			box->setToolTip(n.file.isEmpty() ? n.label : QStringLiteral("%1:%2").arg(n.file).arg(n.line));
			if (!n.file.isEmpty()) {
				box->setCursor(Qt::PointingHandCursor);
			}
			auto *label = new QGraphicsSimpleTextItem(n.label, box);
			label->setBrush(n.external ? muted : text);
			label->setPos(r.left() + 12, r.top() + 6);
			boxes.insert(n.id, r);
		}
		depth += layerThickness + (vertical ? gapY : gapX);
	}
	for (const auto &e : edges) {
		if (!boxes.contains(e.first) || !boxes.contains(e.second)) {
			continue;
		}
		const QRectF a = boxes.value(e.first), b = boxes.value(e.second);
		QPointF from, to;
		if (vertical) {
			const bool down = b.center().y() > a.center().y();
			from = QPointF(a.center().x(), down ? a.bottom() : a.top());
			to = QPointF(b.center().x(), down ? b.top() : b.bottom());
		} else {
			const bool right = b.center().x() > a.center().x();
			from = QPointF(right ? a.right() : a.left(), a.center().y());
			to = QPointF(right ? b.left() : b.right(), b.center().y());
		}
		auto *line = scene->addLine(QLineF(from, to), QPen(muted, 1));
		line->setZValue(-1);
		const QLineF dir(to, from);
		const double angle = std::atan2(-dir.dy(), dir.dx());
		const QPointF p1 = to + QPointF(std::sin(angle + std::numbers::pi / 3) * 8, std::cos(angle + std::numbers::pi / 3) * 8);
		const QPointF p2 = to + QPointF(std::sin(angle + std::numbers::pi - std::numbers::pi / 3) * 8, std::cos(angle + std::numbers::pi - std::numbers::pi / 3) * 8);
		scene->addPolygon(QPolygonF({ to, p1, p2 }), QPen(muted), QBrush(muted));
	}
	scene->setSceneRect(scene->itemsBoundingRect().adjusted(-30, -30, 30, 30));
}

GraphView *graphView(QWidget *parent, CodeMapView *owner)
{
	auto *view = new GraphView(new QGraphicsScene(parent), parent);
	view->setRenderHint(QPainter::Antialiasing);
	view->setDragMode(QGraphicsView::ScrollHandDrag);
	view->activated = [owner](const QString &file, int line) { emit owner->openLocation(file, line); };
	return view;
}

QTreeWidget *table(const QStringList &headers, QWidget *parent)
{
	auto *t = new QTreeWidget(parent);
	t->setHeaderLabels(headers);
	t->setRootIsDecorated(false);
	t->setUniformRowHeights(true);
	t->setSortingEnabled(true);
	t->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	return t;
}

// Numbers sort as numbers.
class NumberItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;
	bool operator<(const QTreeWidgetItem &other) const override
	{
		const int c = treeWidget() ? treeWidget()->sortColumn() : 0;
		bool a = false, b = false;
		const double x = text(c).toDouble(&a), y = other.text(c).toDouble(&b);
		return a && b ? x < y : QTreeWidgetItem::operator<(other);
	}
};

} // namespace

CodeMapView::CodeMapView(const QString &root, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *bar = new QHBoxLayout;
	m_analyze = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Analyze"), this);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter by name"));
	m_filter->setClearButtonEnabled(true);
	m_status = new QLabel(this);
	bar->addWidget(m_analyze);
	auto *compiler = new QPushButton(tr("Compiler AST"), this);
	bar->addWidget(compiler);
	connect(compiler, &QPushButton::clicked, this, [this] { if (!m_analyze->isEnabled()) return; m_compiler = true; analyze(); });
	bar->addWidget(m_filter, 1);
	bar->addWidget(m_status, 2);
	layout->addLayout(bar);

	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	m_classes = graphView(m_tabs, this);
	m_tabs->addTab(m_classes, tr("Classes"));

	auto *callsSplit = new QSplitter(m_tabs);
	m_functionList = new QListWidget(callsSplit);
	m_calls = graphView(callsSplit, this);
	callsSplit->setSizes({ 260, 700 });
	m_tabs->addTab(callsSplit, tr("Calls"));

	auto *filesSplit = new QSplitter(m_tabs);
	m_fileList = new QListWidget(filesSplit);
	m_files = graphView(filesSplit, this);
	filesSplit->setSizes({ 260, 700 });
	m_tabs->addTab(filesSplit, tr("File Dependencies"));

	m_calls3d = new CallGraph3D(m_tabs);
	m_calls3d->activated = [this](const QString &file, int line) { emit openLocation(file, line); };
	m_tabs->addTab(m_calls3d, tr("Calls in 3D"));

	m_complexity = table({ tr("Function"), tr("Complexity"), tr("Lines"), tr("File") }, m_tabs);
	m_tabs->addTab(m_complexity, tr("Complexity"));
	m_unused = table({ tr("Function"), tr("Lines"), tr("File") }, m_tabs);
	m_tabs->addTab(m_unused, tr("Possibly Unused"));
	layout->addWidget(m_tabs, 1);
	auto *hint = new QLabel(tr("Read from the source text, so it is an estimate: functions with the same name are merged and calls made through pointers or reflection are not seen."), this);
	hint->setWordWrap(true);
	hint->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("textMuted").name()));
	layout->addWidget(hint);

	connect(m_analyze, &QPushButton::clicked, this, &CodeMapView::analyze);
	connect(m_filter, &QLineEdit::textChanged, this, &CodeMapView::fill);
	connect(m_functionList, &QListWidget::currentRowChanged, this, &CodeMapView::drawCalls);
	connect(m_fileList, &QListWidget::currentRowChanged, this, &CodeMapView::drawFiles);
	for (QListWidget *list : { m_functionList, m_fileList }) {
		connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) { emit openLocation(item->data(FileRole).toString(), item->data(LineRole).toInt()); });
	}
	for (QTreeWidget *t : { m_complexity, m_unused }) {
		connect(t, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) { emit openLocation(item->data(0, FileRole).toString(), item->data(0, LineRole).toInt()); });
	}
	analyze();
}

void CodeMapView::analyze()
{
	if (m_root.isEmpty()) {
		m_status->setText(tr("Open a folder first."));
		return;
	}
	m_analyze->setEnabled(false);
	m_status->setText(tr("Reading the source files…"));
	auto *watcher = new QFutureWatcher<CodeMap::Map>(this);
	connect(watcher, &QFutureWatcher<CodeMap::Map>::finished, this, [this, watcher] {
		m_map = watcher->result();
		watcher->deleteLater();
		m_analyze->setEnabled(true);
		m_calls3d->setMap(m_map);
		m_status->setText(tr("%n file(s)", nullptr, m_map.files) + QStringLiteral(" · ") + tr("%n class(es)", nullptr, int(m_map.classes.size())) + QStringLiteral(" · ")
			+ tr("%n function(s)", nullptr, int(m_map.functions.size())) + (m_map.truncated ? QStringLiteral(" · ") + tr("stopped at the file limit") : QString()));
		if (!m_map.diagnostics.isEmpty()) m_status->setText(m_status->text()+QStringLiteral(" · ")+m_map.diagnostics.join(QLatin1Char('\n')));
		if (m_map.compilerBacked) m_status->setText(tr("Compiler AST")+QStringLiteral(" · ")+m_status->text());
		fill();
	});
	const QString root = m_root;
	const bool compiler=m_compiler; m_compiler=false;
	watcher->setFuture(QtConcurrent::run([root,compiler] { return compiler ? CodeMap::analyzeCompiler(root) : CodeMap::analyze(root); }));
}

void CodeMapView::fill()
{
	const QString filter = m_filter->text().trimmed();
	auto matches = [&filter](const QString &s) { return filter.isEmpty() || s.contains(filter, Qt::CaseInsensitive); };

	m_functionList->clear();
	for (int i = 0; i < m_map.functions.size(); ++i) {
		const CodeMap::Function &f = m_map.functions.at(i);
		if (!matches(f.name) && !matches(f.displayName)) {
			continue;
		}
		auto *item = new QListWidgetItem(f.displayName.isEmpty()?f.name:f.displayName, m_functionList);
		item->setToolTip(QStringLiteral("%1:%2").arg(f.file).arg(f.line));
		item->setData(FileRole, f.file);
		item->setData(LineRole, f.line);
		item->setData(IndexRole, i);
	}
	m_fileList->clear();
	QSet<QString> files;
	for (auto it = m_map.imports.cbegin(); it != m_map.imports.cend(); ++it) {
		files.insert(it.key());
		for (const QString &d : it.value()) {
			files.insert(d);
		}
	}
	QStringList sorted(files.cbegin(), files.cend());
	sorted.sort();
	for (const QString &f : sorted) {
		if (matches(f)) {
			auto *item = new QListWidgetItem(f, m_fileList);
			item->setData(FileRole, f);
			item->setData(LineRole, 1);
		}
	}

	m_complexity->setSortingEnabled(false);
	m_complexity->clear();
	m_unused->setSortingEnabled(false);
	m_unused->clear();
	const QColor warn = RYTE_THEME.theme().color("warning"), error = RYTE_THEME.theme().color("error");
	for (const CodeMap::Function &f : std::as_const(m_map.functions)) {
		if (!matches(f.name) && !matches(f.displayName)) {
			continue;
		}
		const QString where = QStringLiteral("%1:%2").arg(f.file).arg(f.line);
		if (f.complexity >= 5) {
			auto *item = new NumberItem(m_complexity, { f.displayName.isEmpty()?f.name:f.displayName, QString::number(f.complexity), QString::number(f.lines), where });
			item->setData(0, FileRole, f.file);
			item->setData(0, LineRole, f.line);
			if (f.complexity > 10) {
				item->setForeground(1, f.complexity > 20 ? error : warn);
			}
		}
		if (CodeMap::possiblyUnused(f)) {
			auto *item = new NumberItem(m_unused, { f.displayName.isEmpty()?f.name:f.displayName, QString::number(f.lines), where });
			item->setData(0, FileRole, f.file);
			item->setData(0, LineRole, f.line);
		}
	}
	m_complexity->setSortingEnabled(true);
	m_complexity->sortByColumn(1, Qt::DescendingOrder);
	m_unused->setSortingEnabled(true);
	m_unused->sortByColumn(1, Qt::DescendingOrder);
	drawClasses();
	if (m_functionList->count()) {
		m_functionList->setCurrentRow(0);
	} else {
		drawCalls();
	}
	if (m_fileList->count()) {
		m_fileList->setCurrentRow(0);
	} else {
		drawFiles();
	}
}

void CodeMapView::drawClasses()
{
	const QString filter = m_filter->text().trimmed();
	QHash<QString, const CodeMap::ClassInfo *> byName;
	for (const CodeMap::ClassInfo &c : std::as_const(m_map.classes)) {
		byName.insert(c.name, &c);
	}
	// With a filter: the matching classes, their ancestors and their direct subclasses.
	QSet<QString> shown;
	std::function<void(const QString &, int)> up = [&](const QString &name, int guard) {
		if (guard > 20 || shown.contains(name)) {
			return;
		}
		shown.insert(name);
		if (const CodeMap::ClassInfo *c = byName.value(name)) {
			for (const QString &b : c->bases) {
				up(b, guard + 1);
			}
		}
	};
	for (const CodeMap::ClassInfo &c : std::as_const(m_map.classes)) {
		if (filter.isEmpty() || c.name.contains(filter, Qt::CaseInsensitive)) {
			up(c.name, 0);
		}
	}
	if (!filter.isEmpty()) {
		for (const CodeMap::ClassInfo &c : std::as_const(m_map.classes)) {
			for (const QString &b : c.bases) {
				if (b.contains(filter, Qt::CaseInsensitive)) {
					shown.insert(c.name);
				}
			}
		}
	}
	if (shown.size() > 400) {
		draw(m_classes, {}, {}, true, tr("%n classes: type part of a name in the filter to draw some of them.", nullptr, int(shown.size())));
		return;
	}
	QHash<QString, int> level;
	std::function<int(const QString &, int)> depthOf = [&](const QString &name, int guard) -> int {
		if (level.contains(name)) {
			return level.value(name);
		}
		int d = 0;
		if (const CodeMap::ClassInfo *c = byName.value(name); c && guard < 30) {
			level.insert(name, 0); // breaks cycles
			for (const QString &b : c->bases) {
				if (shown.contains(b)) {
					d = qMax(d, depthOf(b, guard + 1) + 1);
				}
			}
		}
		level.insert(name, d);
		return d;
	};
	QList<QList<Node>> layers;
	QList<QPair<QString, QString>> edges;
	QStringList names(shown.cbegin(), shown.cend());
	names.sort();
	for (const QString &name : names) {
		const int d = depthOf(name, 0);
		while (layers.size() <= d) {
			layers << QList<Node>();
		}
		const CodeMap::ClassInfo *c = byName.value(name);
		Node n;
		n.id = n.label = name;
		n.external = !c;
		if (c) {
			n.file = c->file;
			n.line = c->line;
			for (const QString &b : c->bases) {
				if (shown.contains(b)) {
					edges.append({ name, b });
				}
			}
		}
		n.focus = !filter.isEmpty() && name.contains(filter, Qt::CaseInsensitive);
		layers[d] << n;
	}
	draw(m_classes, layers, edges, true, tr("No classes found."));
}

void CodeMapView::drawCalls()
{
	QListWidgetItem *item = m_functionList->currentItem();
	if (!item) {
		draw(m_calls, {}, {}, false, tr("No functions found."));
		return;
	}
	const CodeMap::Function &f = m_map.functions.at(item->data(IndexRole).toInt());
	auto node = [](const CodeMap::Function &g, const QString &id) {
		Node n;
		n.id = id;
		n.label = g.name;
		n.file = g.file;
		n.line = g.line;
		return n;
	};
	QList<Node> callers, callees;
	QList<QPair<QString, QString>> edges;
	Node self = node(f, QStringLiteral("self"));
	self.focus = true;
	for (int i = 0; i < m_map.functions.size() && callers.size() < 60; ++i) {
		const CodeMap::Function &g = m_map.functions.at(i);
		if (g.calls.contains(f.shortName()) && &g != &f) {
			callers << node(g, QStringLiteral("caller%1").arg(i));
			edges.append({ callers.last().id, self.id });
		}
	}
	for (int i = 0; i < m_map.functions.size() && callees.size() < 60; ++i) {
		const CodeMap::Function &g = m_map.functions.at(i);
		if (f.calls.contains(g.shortName()) && &g != &f) {
			callees << node(g, QStringLiteral("callee%1").arg(i));
			edges.append({ self.id, callees.last().id });
		}
	}
	draw(m_calls, { callers, { self }, callees }, edges, false);
}

void CodeMapView::drawFiles()
{
	QListWidgetItem *item = m_fileList->currentItem();
	if (!item) {
		draw(m_files, {}, {}, false, tr("No imports or includes between the project's files were found."));
		return;
	}
	const QString file = item->text();
	auto node = [](const QString &path, const QString &id) {
		Node n;
		n.id = id;
		n.label = path;
		n.file = path;
		n.line = 1;
		return n;
	};
	QList<Node> importers, imports;
	QList<QPair<QString, QString>> edges;
	Node self = node(file, QStringLiteral("self"));
	self.focus = true;
	for (auto it = m_map.imports.cbegin(); it != m_map.imports.cend() && importers.size() < 60; ++it) {
		if (it.value().contains(file)) {
			importers << node(it.key(), QStringLiteral("in:") + it.key());
			edges.append({ importers.last().id, self.id });
		}
	}
	for (const QString &d : m_map.imports.value(file)) {
		imports << node(d, QStringLiteral("out:") + d);
		edges.append({ self.id, imports.last().id });
	}
	draw(m_files, { importers, { self }, imports }, edges, false);
}
