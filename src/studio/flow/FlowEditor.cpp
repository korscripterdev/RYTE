#include "studio/flow/FlowEditor.h"

#include "office/common/EditorKit.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsObject>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QToolButton>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>
#include <QVBoxLayout>

namespace {

constexpr qreal kWidth = 210;
constexpr qreal kHeight = 58;

QString typeLabel(const QString &type)
{
	if (type == QLatin1String("start")) return QCoreApplication::translate("FlowEditor", "Start");
	if (type == QLatin1String("print")) return QCoreApplication::translate("FlowEditor", "Print");
	if (type == QLatin1String("set")) return QCoreApplication::translate("FlowEditor", "Set Variable");
	if (type == QLatin1String("if")) return QCoreApplication::translate("FlowEditor", "If");
	if (type == QLatin1String("while")) return QCoreApplication::translate("FlowEditor", "While");
	return QCoreApplication::translate("FlowEditor", "End");
}

QColor typeColor(const QString &type)
{
	if (type == QLatin1String("start") || type == QLatin1String("end")) return QColor(0x5b, 0x5f, 0x6b);
	if (type == QLatin1String("if") || type == QLatin1String("while")) return QColor(0xb5, 0x83, 0x2a);
	if (type == QLatin1String("set")) return QColor(0x3d, 0x6d, 0xf2);
	return QColor(0x2f, 0x9e, 0x6a);
}

QPointF portPos(const Flow::Node &n, int index, int count)
{
	return n.pos + QPointF(kWidth * (index + 1) / (count + 1), kHeight);
}

QString describe(const QString &port)
{
	if (port == QLatin1String("then")) return QCoreApplication::translate("FlowEditor", "then");
	if (port == QLatin1String("else")) return QCoreApplication::translate("FlowEditor", "else");
	if (port == QLatin1String("loop")) return QCoreApplication::translate("FlowEditor", "loop");
	if (port == QLatin1String("done")) return QCoreApplication::translate("FlowEditor", "done");
	return QString();
}

// One step on the canvas: drag it to move; drag from an output dot to another step to wire them.
class NodeItem : public QGraphicsObject
{
public:
	NodeItem(const Flow::Node &n, FlowEditor *owner)
		: m_node(n)
		, m_owner(owner)
	{
		setPos(n.pos);
		setFlags(ItemIsMovable | ItemIsSelectable);
		setData(0, n.id);
		setZValue(1);
	}
	QRectF boundingRect() const override { return QRectF(-4, -4, kWidth + 8, kHeight + 20); }
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
	{
		p->setRenderHint(QPainter::Antialiasing);
		const QRectF r(0, 0, kWidth, kHeight);
		const bool running = m_owner->runningNode() == m_node.id;
		const bool failed = m_owner->errorNode() == m_node.id;
		QColor border = isSelected() ? QColor(0x7a, 0xa2, 0xff) : QColor(255, 255, 255, 40);
		if (running) border = QColor(0x3f, 0xd0, 0x7a);
		if (failed) border = QColor(0xf1, 0x4c, 0x4c);
		p->setPen(QPen(border, running || failed || isSelected() ? 2.5 : 1));
		p->setBrush(QColor(0x23, 0x25, 0x2b));
		p->drawRoundedRect(r, 8, 8);
		p->setPen(Qt::NoPen);
		p->setBrush(typeColor(m_node.type));
		p->drawRoundedRect(QRectF(0, 0, 6, kHeight), 3, 3);
		QFont f = p->font();
		f.setPixelSize(11);
		f.setBold(true);
		p->setFont(f);
		p->setPen(typeColor(m_node.type).lighter(140));
		p->drawText(QRectF(14, 6, kWidth - 20, 16), Qt::AlignLeft | Qt::AlignVCenter, typeLabel(m_node.type));
		f.setBold(false);
		f.setPixelSize(12);
		f.setFamily(QStringLiteral("Menlo"));
		p->setFont(f);
		p->setPen(QColor(0xe6, 0xe6, 0xea));
		const QString text = m_node.type == QLatin1String("start") || m_node.type == QLatin1String("end") ? QString() : Flow::summary(m_node);
		p->drawText(QRectF(14, 24, kWidth - 20, 26), Qt::AlignLeft | Qt::AlignVCenter, p->fontMetrics().elidedText(text, Qt::ElideRight, int(kWidth - 22)));
		if (m_owner->isBreakpoint(m_node.id)) {
			p->setPen(Qt::NoPen);
			p->setBrush(QColor(0xf1, 0x4c, 0x4c));
			p->drawEllipse(QPointF(kWidth - 10, 10), 5, 5);
		}
		const QStringList ports = Flow::outputPorts(m_node.type);
		f.setFamily(QString());
		f.setPixelSize(10);
		p->setFont(f);
		for (int i = 0; i < ports.size(); ++i) {
			const QPointF c = portPos(m_node, i, int(ports.size())) - m_node.pos;
			p->setPen(QPen(QColor(0x0f, 0x10, 0x12), 1.5));
			p->setBrush(QColor(0xc8, 0xcc, 0xd6));
			p->drawEllipse(c, 5, 5);
			p->setPen(QColor(0x9a, 0x9e, 0xaa));
			p->drawText(QRectF(c.x() - 30, c.y() + 5, 60, 12), Qt::AlignCenter, describe(ports.at(i)));
		}
	}

protected:
	void mousePressEvent(QGraphicsSceneMouseEvent *e) override
	{
		const QStringList ports = Flow::outputPorts(m_node.type);
		for (int i = 0; i < ports.size(); ++i) {
			if (QLineF(e->pos(), portPos(m_node, i, int(ports.size())) - m_node.pos).length() <= 9) {
				m_dragPort = ports.at(i);
				m_line = scene()->addPath(QPainterPath(), QPen(QColor(0x7a, 0xa2, 0xff), 2, Qt::DashLine));
				m_line->setZValue(5);
				e->accept();
				return;
			}
		}
		m_owner->selectNode(m_node.id);
		QGraphicsObject::mousePressEvent(e);
	}
	void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override
	{
		if (m_line) {
			const QStringList ports = Flow::outputPorts(m_node.type);
			const QPointF from = mapToScene(portPos(m_node, int(ports.indexOf(m_dragPort)), int(ports.size())) - m_node.pos);
			QPainterPath path(from);
			path.cubicTo(from + QPointF(0, 60), e->scenePos() - QPointF(0, 60), e->scenePos());
			m_line->setPath(path);
			return;
		}
		QGraphicsObject::mouseMoveEvent(e);
	}
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override
	{
		if (m_line) {
			delete m_line;
			m_line = nullptr;
			const QString target = m_owner->nodeAt(e->scenePos());
			const QString port = m_dragPort;
			m_dragPort.clear();
			// Dropping on empty space unwires the port.
			QMetaObject::invokeMethod(m_owner, [owner = m_owner, from = m_node.id, port, target] { owner->connectPorts(from, port, target); }, Qt::QueuedConnection);
			return;
		}
		QGraphicsObject::mouseReleaseEvent(e);
		if (pos() != m_node.pos) {
			QMetaObject::invokeMethod(m_owner, [owner = m_owner, id = m_node.id, p = pos()] { owner->moveNode(id, p); }, Qt::QueuedConnection);
		}
	}

private:
	Flow::Node m_node;
	FlowEditor *m_owner;
	QString m_dragPort;
	QGraphicsPathItem *m_line = nullptr;
};

class FlowCommand : public QUndoCommand
{
public:
	FlowCommand(Flow::Graph *graph, const Flow::Graph &before, const Flow::Graph &after, std::function<void()> apply)
		: m_graph(graph)
		, m_before(before)
		, m_after(after)
		, m_apply(std::move(apply))
	{
	}
	void undo() override
	{
		*m_graph = m_before;
		m_apply();
	}
	void redo() override
	{
		*m_graph = m_after;
		m_apply();
	}

private:
	Flow::Graph *m_graph;
	Flow::Graph m_before;
	Flow::Graph m_after;
	std::function<void()> m_apply;
};

} // namespace

FlowEditor::FlowEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_graph(Flow::makeNew())
{
	setProperty("ryteStudio", QStringLiteral("dev"));
	m_undo = new QUndoStack(this);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	const auto button = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		bar->addWidget(b);
		return b;
	};
	for (const QString &type : Flow::nodeTypes()) {
		connect(button(QStringLiteral("+ ") + typeLabel(type), tr("Add a step; drag from a dot at its bottom to the step that follows")), &QToolButton::clicked, this,
			[this, type] { addNode(type); });
	}
	bar->addSpacing(8);
	QToolButton *remove = button(tr("Delete"), tr("Delete the selected step or arrow (Delete)"));
	QToolButton *undo = button(tr("Undo"), tr("Undo (Ctrl+Z)"));
	QToolButton *redo = button(tr("Redo"), tr("Redo (Ctrl+Shift+Z)"));
	bar->addSpacing(8);
	QToolButton *runButton = button(tr("Run"), tr("Run the program to the end or to a breakpoint (F5)"));
	EditorKit::setThemeIcon(runButton, QStringLiteral("play"), tr("Run"));
	QToolButton *stepButton = button(tr("Step"), tr("Run one step (F10)"));
	QToolButton *stopButton = button(tr("Stop"), tr("Stop and start over (Shift+F5)"));
	QToolButton *breakButton = button(tr("Breakpoint"), tr("Stop before the selected step (F9)"));
	bar->addSpacing(8);
	QToolButton *exportButton = button(tr("Export Python…"), tr("Save the program as a Python script"));
	bar->addStretch(1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_scene = new QGraphicsScene(this);
	m_view = new QGraphicsView(m_scene, split);
	m_view->setRenderHint(QPainter::Antialiasing);
	m_view->setBackgroundBrush(QColor(0x16, 0x17, 0x1a));
	m_view->setDragMode(QGraphicsView::ScrollHandDrag);
	m_side = new QTabWidget(split);
	m_properties = new QWidget(m_side);
	m_form = new QFormLayout(m_properties);
	m_side->addTab(m_properties, tr("Step"));
	m_blocks = new QTreeWidget(m_side);
	m_blocks->setHeaderHidden(true);
	m_side->addTab(m_blocks, tr("Blocks"));
	auto *runPage = new QSplitter(Qt::Vertical, m_side);
	m_variables = new QTreeWidget(runPage);
	m_variables->setHeaderLabels({ tr("Variable"), tr("Value") });
	m_variables->setRootIsDecorated(false);
	m_output = new QPlainTextEdit(runPage);
	m_output->setReadOnly(true);
	m_output->setPlaceholderText(tr("What the program prints appears here."));
	m_side->addTab(runPage, tr("Run"));
	split->setStretchFactor(0, 1);
	split->setSizes({ 800, 320 });
	layout->addWidget(split, 1);

	connect(remove, &QToolButton::clicked, this, &FlowEditor::deleteSelected);
	connect(undo, &QToolButton::clicked, m_undo, &QUndoStack::undo);
	connect(redo, &QToolButton::clicked, m_undo, &QUndoStack::redo);
	connect(runButton, &QToolButton::clicked, this, [this] { run(false); });
	connect(stepButton, &QToolButton::clicked, this, [this] { run(true); });
	connect(stopButton, &QToolButton::clicked, this, &FlowEditor::stop);
	connect(breakButton, &QToolButton::clicked, this, [this] {
		if (m_selected.isEmpty()) {
			return;
		}
		if (!m_breakpoints.remove(m_selected)) {
			m_breakpoints.insert(m_selected);
		}
		m_scene->update();
	});
	connect(exportButton, &QToolButton::clicked, this, &FlowEditor::exportPython);
	new QShortcut(QKeySequence::Undo, this, m_undo, &QUndoStack::undo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Redo, this, m_undo, &QUndoStack::redo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Delete, m_view, this, &FlowEditor::deleteSelected, Qt::WidgetShortcut);
	new QShortcut(QKeySequence(Qt::Key_Backspace), m_view, this, &FlowEditor::deleteSelected, Qt::WidgetShortcut);
	new QShortcut(QKeySequence(Qt::Key_F5), this, runButton, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::Key_F10), this, stepButton, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F5), this, stopButton, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence(Qt::Key_F9), this, breakButton, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	connect(m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) { emit modificationChanged(!clean); });
	connect(m_scene, &QGraphicsScene::selectionChanged, this, [this] {
		if (m_updating) {
			return;
		}
		m_selectedEdge = {};
		for (QGraphicsItem *item : m_scene->selectedItems()) {
			if (item->data(1).isValid()) {
				m_selectedEdge = { item->data(1).toString(), item->data(2).toString() };
			}
		}
	});
	connect(m_blocks, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		if (!m_updating && item && !item->data(0, Qt::UserRole).toString().isEmpty()) {
			selectNode(item->data(0, Qt::UserRole).toString());
		}
	});
	if (!m_path.isEmpty()) {
		reload();
	} else {
		rebuild();
	}
}

QString FlowEditor::title() const
{
	return m_path.isEmpty() ? tr("Untitled Flow") : QFileInfo(m_path).fileName();
}

// The undo stack is deleted with the child widgets, after this; its clear() would report "clean"
// through modificationChanged to listeners that then reach into a half-destroyed tab.
FlowEditor::~FlowEditor()
{
	disconnect(m_undo, nullptr, this, nullptr);
	disconnect(m_scene, nullptr, this, nullptr); // deleting selected items reports selectionChanged
}

bool FlowEditor::isModified() const
{
	return !m_undo->isClean();
}

QString FlowEditor::runningNode() const
{
	return m_runner ? m_runner->current() : QString();
}

QString FlowEditor::errorNode() const
{
	return m_runner ? m_runner->errorNode() : QString();
}

void FlowEditor::change(const std::function<void(Flow::Graph &)> &edit)
{
	Flow::Graph after = m_graph;
	edit(after);
	m_undo->push(new FlowCommand(&m_graph, m_graph, after, [this] {
		m_runner.reset(); // the program changed: a run in progress no longer matches it
		rebuild();
	}));
}

QString FlowEditor::nodeAt(QPointF scenePos) const
{
	for (QGraphicsItem *item : m_scene->items(scenePos)) {
		if (item->data(0).isValid() && !item->data(1).isValid()) {
			return item->data(0).toString();
		}
	}
	return QString();
}

void FlowEditor::selectNode(const QString &id)
{
	m_selected = id;
	m_updating = true;
	for (QGraphicsItem *item : m_scene->items()) {
		item->setSelected(item->data(0).toString() == id && !item->data(1).isValid());
	}
	m_updating = false;
	showProperties();
}

void FlowEditor::moveNode(const QString &id, QPointF pos)
{
	const int i = m_graph.indexOf(id);
	if (i >= 0 && m_graph.nodes.at(i).pos != pos) {
		change([&](Flow::Graph &g) { g.nodes[i].pos = pos; });
	}
}

void FlowEditor::connectPorts(const QString &from, const QString &port, const QString &to)
{
	if (to == from) {
		return; // a step can't follow itself directly
	}
	if (m_graph.next(from, port) == to) {
		return;
	}
	change([&](Flow::Graph &g) { Flow::connect(g, from, port, to); });
}

void FlowEditor::addNode(const QString &type)
{
	// Below the selected step, wired after it when its first output is free.
	const int at = m_graph.indexOf(m_selected);
	QPointF pos(40, 40 + 90 * m_graph.nodes.size());
	if (at >= 0) {
		pos = m_graph.nodes.at(at).pos + QPointF(0, 100);
	}
	QString id;
	change([&](Flow::Graph &g) {
		id = Flow::addNode(g, type, pos);
		if (at >= 0) {
			const QStringList ports = Flow::outputPorts(g.nodes.at(at).type);
			if (!ports.isEmpty() && g.next(g.nodes.at(at).id, ports.first()).isEmpty()) {
				Flow::connect(g, g.nodes.at(at).id, ports.first(), id);
			}
		}
	});
	selectNode(id);
}

void FlowEditor::deleteSelected()
{
	if (!m_selectedEdge.first.isEmpty()) {
		const auto edge = m_selectedEdge;
		change([&](Flow::Graph &g) { Flow::connect(g, edge.first, edge.second, QString()); });
		return;
	}
	if (m_selected.isEmpty() || m_selected == m_graph.startId()) {
		return;
	}
	const QString id = m_selected;
	change([&](Flow::Graph &g) { Flow::removeNode(g, id); });
	m_breakpoints.remove(id);
	selectNode(QString());
}

void FlowEditor::rebuild()
{
	m_updating = true;
	m_scene->clear();
	for (const Flow::Node &n : std::as_const(m_graph.nodes)) {
		auto *item = new NodeItem(n, this);
		m_scene->addItem(item);
		item->setSelected(n.id == m_selected);
	}
	// Arrows: from an output dot to the top of the next step.
	for (const Flow::Edge &e : std::as_const(m_graph.edges)) {
		const int from = m_graph.indexOf(e.from);
		const int to = m_graph.indexOf(e.to);
		if (from < 0 || to < 0) {
			continue;
		}
		const Flow::Node &a = m_graph.nodes.at(from);
		const QStringList ports = Flow::outputPorts(a.type);
		const QPointF start = portPos(a, int(ports.indexOf(e.port)), int(ports.size()));
		const QPointF end = m_graph.nodes.at(to).pos + QPointF(kWidth / 2, 0);
		QPainterPath path(start);
		const qreal bend = qMax<qreal>(50, qAbs(end.y() - start.y()) / 2);
		path.cubicTo(start + QPointF(0, bend), end - QPointF(0, bend), end);
		auto *edge = m_scene->addPath(path, QPen(QColor(0xa0, 0xa6, 0xb4), 1.8));
		edge->setFlag(QGraphicsItem::ItemIsSelectable);
		edge->setData(0, e.from);
		edge->setData(1, e.from);
		edge->setData(2, e.port);
		edge->setToolTip(tr("Select and press Delete to remove this arrow"));
		QPolygonF head;
		head << end << end + QPointF(-5, -9) << end + QPointF(5, -9);
		m_scene->addPolygon(head, Qt::NoPen, QColor(0xa0, 0xa6, 0xb4));
	}
	m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-200, -200, 400, 400));
	m_updating = false;
	showProperties();
	showBlocks();
	showRun();
}

void FlowEditor::showProperties()
{
	while (m_form->rowCount() > 0) {
		m_form->removeRow(0);
	}
	const int i = m_graph.indexOf(m_selected);
	if (i < 0) {
		m_form->addRow(new QLabel(tr("Select a step to edit it."), m_properties));
		return;
	}
	const Flow::Node &n = m_graph.nodes.at(i);
	m_form->addRow(tr("Step"), new QLabel(typeLabel(n.type), m_properties));
	const QStringList names = Flow::propNames(n.type);
	for (const QString &name : names) {
		auto *edit = new QLineEdit(n.props.value(name), m_properties);
		edit->setFont(QFont(QStringLiteral("Menlo")));
		edit->setPlaceholderText(name == QLatin1String("variable") ? tr("a name, like total") : tr("an expression, like x + 1 or 'Hello ' + name"));
		const QString id = n.id;
		connect(edit, &QLineEdit::editingFinished, this, [this, edit, id, name] {
			const int at = m_graph.indexOf(id);
			if (at >= 0 && m_graph.nodes.at(at).props.value(name) != edit->text()) {
				change([&](Flow::Graph &g) { g.nodes[at].props[name] = edit->text(); });
			}
		});
		const QString label = name == QLatin1String("text") ? tr("Print") : name == QLatin1String("variable") ? tr("Variable")
			: name == QLatin1String("value")																	? tr("Value")
																												: tr("Condition");
		m_form->addRow(label, edit);
	}
	if (names.isEmpty()) {
		m_form->addRow(new QLabel(n.type == QLatin1String("start") ? tr("The program starts here.") : tr("The program stops here."), m_properties));
	}
	auto *help = new QLabel(tr("Expressions are Python: numbers, 'text', True/False, variables, + - * / // %, == != < <= > >=, and/or/not, "
							   "len() str() int() float() round() abs() min() max()."),
		m_properties);
	help->setWordWrap(true);
	help->setObjectName(QStringLiteral("Muted"));
	m_form->addRow(help);
}

void FlowEditor::showBlocks()
{
	m_updating = true;
	m_blocks->clear();
	QList<Flow::Block> list;
	QString error;
	if (!Flow::blocks(m_graph, &list, &error)) {
		new QTreeWidgetItem(m_blocks, { tr("This flow has no block shape: %1").arg(error) });
		m_updating = false;
		return;
	}
	std::function<void(QTreeWidgetItem *, const QList<Flow::Block> &)> add = [&](QTreeWidgetItem *parent, const QList<Flow::Block> &blocks) {
		for (const Flow::Block &b : blocks) {
			const QString label = b.nodeId.isEmpty() ? (b.label == QLatin1String("then") ? tr("then") : tr("else")) : b.label;
			auto *item = parent ? new QTreeWidgetItem(parent, { label }) : new QTreeWidgetItem(m_blocks, { label });
			item->setData(0, Qt::UserRole, b.nodeId);
			if (!b.nodeId.isEmpty()) {
				item->setForeground(0, typeColor(m_graph.nodes.at(m_graph.indexOf(b.nodeId)).type).lighter(150));
			}
			add(item, b.children);
		}
	};
	add(nullptr, list);
	if (list.isEmpty()) {
		new QTreeWidgetItem(m_blocks, { tr("Add steps after Start to build the program.") });
	}
	m_blocks->expandAll();
	m_updating = false;
}

void FlowEditor::showRun()
{
	m_variables->clear();
	if (!m_runner) {
		m_status->setText(QString());
		return;
	}
	for (auto it = m_runner->variables().cbegin(); it != m_runner->variables().cend(); ++it) {
		const QString value = it.value().typeId() == QMetaType::QString ? QStringLiteral("'%1'").arg(it.value().toString()) : Flow::display(it.value());
		new QTreeWidgetItem(m_variables, { it.key(), value });
	}
	QString text = m_runner->output().join(QLatin1Char('\n'));
	if (!m_runner->error().isEmpty()) {
		text += (text.isEmpty() ? QString() : QStringLiteral("\n")) + tr("Error: %1").arg(m_runner->error());
	}
	m_output->setPlainText(text);
	m_status->setText(!m_runner->error().isEmpty() ? tr("Stopped by an error after %n step(s)", nullptr, m_runner->steps())
			: m_runner->finished()				   ? tr("Finished in %n step(s)", nullptr, m_runner->steps())
												   : tr("Paused before the highlighted step (%n step(s) so far)", nullptr, m_runner->steps()));
	m_scene->update();
}

void FlowEditor::run(bool stepOnly)
{
	if (!m_runner || m_runner->finished()) {
		m_runner = std::make_unique<Flow::Runner>(m_graph);
		if (stepOnly) {
			m_side->setCurrentIndex(2);
			showRun();
			return; // first press: ready at Start
		}
	}
	if (stepOnly) {
		m_runner->step();
	} else {
		m_runner->run(m_breakpoints);
	}
	m_side->setCurrentIndex(2);
	showRun();
	if (!m_runner->errorNode().isEmpty()) {
		selectNode(m_runner->errorNode());
	} else if (!m_runner->current().isEmpty()) {
		const int i = m_graph.indexOf(m_runner->current());
		if (i >= 0) {
			m_view->centerOn(m_graph.nodes.at(i).pos);
		}
	}
}

void FlowEditor::stop()
{
	m_runner.reset();
	m_output->clear();
	showRun();
	m_scene->update();
}

void FlowEditor::reload()
{
	QFile f(m_path);
	QString error;
	Flow::Graph g;
	if (!f.open(QIODevice::ReadOnly) || !Flow::fromJson(f.read(16 * 1024 * 1024 + 1), &g, &error)) {
		QMessageBox::warning(this, tr("Flow"), tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error.isEmpty() ? f.errorString() : error));
		return;
	}
	m_graph = g;
	m_runner.reset();
	m_undo->clear();
	rebuild();
	// The whole program in view once the tab has its size (zoomed out at most to half).
	QTimer::singleShot(0, this, [this] {
		const QRectF bounds = m_scene->itemsBoundingRect().adjusted(-20, -20, 20, 20);
		const QSizeF room = m_view->viewport()->size();
		const qreal scale = qBound(0.5, qMin(room.width() / bounds.width(), room.height() / bounds.height()), 1.0);
		m_view->setTransform(QTransform::fromScale(scale, scale));
		m_view->centerOn(bounds.center());
	});
}

bool FlowEditor::save()
{
	if (m_path.isEmpty()) {
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
		QString path = QFileDialog::getSaveFileName(this, tr("Save Flow"), QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(QStringLiteral("program.ryflow")),
			tr("RYTE Flow (*.ryflow)"));
		if (path.isEmpty()) {
			return false;
		}
		if (QFileInfo(path).suffix().isEmpty()) {
			path += QStringLiteral(".ryflow");
		}
		return saveAs(path);
	}
	return saveAs(m_path);
}

bool FlowEditor::saveAs(const QString &path)
{
	QSaveFile f(path);
	const QByteArray data = Flow::toJson(m_graph);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Flow"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	m_path = path;
	m_undo->setClean();
	emit titleChanged();
	return true;
}

bool FlowEditor::exportPython()
{
	QString code;
	QString error;
	if (!Flow::toPython(m_graph, &code, &error)) {
		QMessageBox::information(this, tr("Export Python"), tr("This flow can't be written as Python: %1").arg(error));
		return false;
	}
	const QString base = m_path.isEmpty() ? QDir::homePath() + QStringLiteral("/program") : QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Python"), base + QStringLiteral(".py"), tr("Python script (*.py)"));
	if (path.isEmpty()) {
		return false;
	}
	QSaveFile f(path);
	const QByteArray data = code.toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export Python"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	return true;
}
