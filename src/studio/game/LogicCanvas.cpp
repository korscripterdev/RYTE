#include "studio/game/LogicCanvas.h"
#include "studio/game/SceneEditorParts.h"
#include "theme/ThemeManager.h"
#include <QGraphicsScene>
#include <QGraphicsRectItem>
#include <QJsonArray>
#include <QMouseEvent>
#include <QPainterPath>
namespace {
QGraphicsItem *root(QGraphicsItem *item) { while(item && item->data(0).toString().isEmpty()) item=item->parentItem(); return item; }
}
LogicCanvas::LogicCanvas(QWidget *parent) : QGraphicsView(new QGraphicsScene, parent)
{
	scene()->setParent(this); setRenderHint(QPainter::Antialiasing); setDragMode(QGraphicsView::ScrollHandDrag);
	setAccessibleName(QCoreApplication::translate("SceneEditor","Logic Graph"));
}
QString LogicCanvas::selectedId() const { const auto items=scene()->selectedItems(); return items.isEmpty()?QString():items.first()->data(0).toString(); }
void LogicCanvas::setGraph(const QJsonObject &graph)
{
	m_graph=graph; scene()->clear();
	QHash<QString,QPointF> positions;
	const auto nodes=graph.value("nodes").toArray();
	const auto &theme=RYTE_THEME.theme();
	for(int i=0;i<nodes.size();++i) {
		const auto n=nodes[i].toObject(); const QString id=n.value("id").toString(),type=n.value("type").toString();
		const QPointF pos(n.value("x").toDouble(30+(i%3)*230),n.value("y").toDouble(30+(i/3)*125)); positions[id]=pos;
		auto *box=scene()->addRect(QRectF(0,0,190,85),QPen(theme.color("border")),theme.color("inputBackground"));
		box->setPos(pos); box->setData(0,id); box->setFlag(QGraphicsItem::ItemIsSelectable); box->setFlag(QGraphicsItem::ItemIsMovable);
		QString label=type==QLatin1String("event")?n.value("when").toString():type==QLatin1String("condition")?n.value("if").toString():n.value("do").toObject().value("action").toString();
		if(type==QLatin1String("event"))label=SceneParts::triggerText(label);
		if(type==QLatin1String("action"))for(const auto &kind:SceneParts::actionKinds())if(kind.id==label){label=kind.label;break;}
		auto *text=new QGraphicsTextItem(label,box); text->setDefaultTextColor(theme.color("text"));text->setTextWidth(170);text->setPos(8,7);text->setAcceptedMouseButtons(Qt::NoButton);
		auto *in=new QGraphicsEllipseItem(-6,35,12,12,box); in->setBrush(theme.color("textMuted")); in->setData(0,id);in->setData(1,QStringLiteral("input"));
		QStringList ports=type==QLatin1String("condition")?QStringList{"yes","no"}:QStringList{"next"};
		for(int k=0;k<ports.size();++k) {
			auto *port=new QGraphicsEllipseItem(184,33+k*25,12,12,box);port->setBrush(theme.color("accent"));port->setData(0,id);port->setData(1,ports[k]);
			auto *ptext=new QGraphicsTextItem(ports[k]==QLatin1String("yes")?QStringLiteral("✓"):ports[k]==QLatin1String("no")?QStringLiteral("×"):QStringLiteral("→"),box);ptext->setDefaultTextColor(theme.color("text"));ptext->setPos(156,25+k*25);ptext->setAcceptedMouseButtons(Qt::NoButton);
		}
	}
	for(const auto &v:nodes) {const auto n=v.toObject();for(const char *port:{"next","yes","no"}) {
		const auto target=n.value(QLatin1String(port)).toString();if(!positions.contains(target))continue;
		const auto from=positions[n.value("id").toString()]+QPointF(190,QString::fromLatin1(port)==QLatin1String("no")?64:39),to=positions[target]+QPointF(0,41);
		QPainterPath path(from);path.cubicTo(from+QPointF(70,0),to-QPointF(70,0),to);scene()->addPath(path,QPen(theme.color("accent"),2))->setZValue(-1);
	}}
	scene()->setSceneRect(scene()->itemsBoundingRect().adjusted(-60,-60,100,100));
}
void LogicCanvas::mousePressEvent(QMouseEvent *event)
{
	if(auto *item=itemAt(event->pos()); item && item->data(1).isValid() && item->data(1)!=QLatin1String("input")) {m_source=item->data(0).toString();m_port=item->data(1).toString();event->accept();return;}
	QGraphicsView::mousePressEvent(event);
}
void LogicCanvas::mouseReleaseEvent(QMouseEvent *event)
{
	QJsonObject graph=m_graph;auto nodes=graph.value("nodes").toArray();
	if(!m_source.isEmpty()) {
		auto *target=root(itemAt(event->pos()));
		for(int i=0;i<nodes.size();++i){auto n=nodes[i].toObject();if(n.value("id")==m_source){n[m_port]=target?target->data(0).toString():QString();nodes[i]=n;}}
		m_source.clear();m_port.clear();
	} else {
		QGraphicsView::mouseReleaseEvent(event);
		for(auto *item:scene()->items())if(item->flags().testFlag(QGraphicsItem::ItemIsMovable))for(int i=0;i<nodes.size();++i){auto n=nodes[i].toObject();if(n.value("id")==item->data(0).toString()){n["x"]=item->pos().x();n["y"]=item->pos().y();nodes[i]=n;}}
	}
	graph["nodes"]=nodes;if(graph!=m_graph && changed)changed(graph);
}
void LogicCanvas::mouseDoubleClickEvent(QMouseEvent *event) {auto *item=root(itemAt(event->pos()));if(item&&editNode)editNode(item->data(0).toString());else QGraphicsView::mouseDoubleClickEvent(event);}
