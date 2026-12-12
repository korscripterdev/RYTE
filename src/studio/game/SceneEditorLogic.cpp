#include "studio/game/SceneEditorParts.h"
#include "studio/game/LogicCanvas.h"
#include "studio/game/LogicGraph.h"
using namespace SceneParts;
void SceneEditor::buildLogicTab(QTabWidget *tabs)
{
	auto *page=new QWidget(tabs);auto *layout=new QVBoxLayout(page);auto *bar=new QHBoxLayout;
	m_logic=new LogicCanvas(page);
	for(const auto &type:QStringList{"event","condition","action"}) {
		auto *button=new QPushButton(type==QLatin1String("event")?tr("+ Event"):type==QLatin1String("condition")?tr("+ Condition"):tr("+ Action"),page);bar->addWidget(button);
		connect(button,&QPushButton::clicked,this,[this,type]{editLogicNode(QString(),type);});
	}
	auto *remove=new QPushButton(tr("Delete"),page);bar->addWidget(remove);
	connect(remove,&QPushButton::clicked,this,[this]{auto graph=entity(m_selected).value("components").toObject().value("logicGraph").toObject();auto nodes=graph.value("nodes").toArray();const auto id=m_logic->selectedId();if(id.isEmpty())return;for(int i=nodes.size()-1;i>=0;--i){auto n=nodes[i].toObject();if(n.value("id")==id){nodes.removeAt(i);continue;}for(const char *p:{"next","yes","no"})if(n.value(QLatin1String(p))==id)n.remove(QLatin1String(p));nodes[i]=n;}graph["nodes"]=nodes;setLogicGraph(graph);});
	layout->addLayout(bar);layout->addWidget(m_logic,1);
	auto *hint=new QLabel(tr("Drag an output port to another node. Conditions branch on true or false. Double-click to edit; drag into empty space to disconnect."),page);hint->setWordWrap(true);layout->addWidget(hint);
	m_logic->changed=[this](const QJsonObject &graph){setLogicGraph(graph);};
	m_logic->editNode=[this](const QString &id){editLogicNode(id,QString());};
	tabs->addTab(page,tr("Logic Graph"));
}
void SceneEditor::setLogicGraph(const QJsonObject &graph)
{
	if(m_selected.isEmpty())return;
	const auto error=GameLogic::validate(graph);
	if(!error.isEmpty()){m_status->setText(tr("Invalid logic graph: %1").arg(error));m_logic->setGraph(entity(m_selected).value("components").toObject().value("logicGraph").toObject());return;}
	const auto id=m_selected;
	edit(tr("Logic Graph"),[this,id,graph](QJsonObject &scene){auto e=entity(id);auto c=e.value("components").toObject();c["logicGraph"]=graph;e["components"]=c;setEntity(scene,e);});
	m_logic->setGraph(graph);
}
void SceneEditor::editLogicNode(const QString &id,const QString &newType)
{
	if(m_selected.isEmpty()){m_status->setText(tr("Select an object first"));return;}
	auto graph=entity(m_selected).value("components").toObject().value("logicGraph").toObject();auto nodes=graph.value("nodes").toArray();int index=-1;
	for(int i=0;i<nodes.size();++i)if(nodes[i].toObject().value("id")==id)index=i;
	QJsonObject node=index<0?QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"type",newType},{"x",30+(nodes.size()%3)*230},{"y",30+(nodes.size()/3)*125}}:nodes[index].toObject();
	const auto type=node.value("type").toString();bool ok=false;
	if(type==QLatin1String("event")) {
		QStringList labels=triggerLabels();const auto trigger=QInputDialog::getItem(this,tr("When"),tr("When"),labels,qMax(0,int(triggerIds.indexOf(node.value("when").toString().section(QLatin1Char(':'),0,0)))),false,&ok);if(!ok)return;const auto kind=triggerIds[labels.indexOf(trigger)];
		QString arg;if(kind!=QLatin1String("start")&&kind!=QLatin1String("update")&&kind!=QLatin1String("click")){arg=QInputDialog::getText(this,tr("Which"),tr("Which"),QLineEdit::Normal,node.value("when").toString().section(':',1),&ok);if(!ok)return;}
		node["when"]=kind+(arg.isEmpty()?QString():QStringLiteral(":")+arg);
	} else if(type==QLatin1String("condition")) {
		const auto expression=QInputDialog::getText(this,tr("Only if"),tr("Only if"),QLineEdit::Normal,node.value("if").toString(QStringLiteral("score >= 10")),&ok);if(!ok)return;node["if"]=expression;
	} else {
		auto kinds=actionKinds();QStringList labels;for(const auto &kind:kinds)labels<<kind.label;int choice=-1;if(index>=0){for(int i=0;i<kinds.size();++i)if(kinds[i].id==node.value("do").toObject().value("action"))choice=i;}else choice=EditorKit::askChoice(this,tr("Add Action"),tr("Do"),labels);if(choice<0)return;
		if(index>=0)for(auto &field:kinds[choice].fields){const auto value=getPath(node.value("do").toObject(),field.key);if(!value.isUndefined())field.def=value.toVariant();}
		auto action=askFields(this,kinds[choice].label,kinds[choice].fields,m_scene.value("assets").toObject().value("images").toObject().keys(),m_scene.value("assets").toObject().value("sounds").toObject().keys());if(action.contains("__cancel"))return;action["action"]=kinds[choice].id;node["do"]=action;
	}
	if(index<0)nodes.append(node);else nodes[index]=node;graph["nodes"]=nodes;setLogicGraph(graph);
}
