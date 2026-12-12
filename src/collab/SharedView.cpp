#include "collab/SharedView.h"
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QImageReader>
#include <QBuffer>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <functional>
namespace {
class Canvas : public QGraphicsView {
public:
	using QGraphicsView::QGraphicsView;
	bool allowed=false;
	std::function<void(QJsonObject)> send;
	void pointer(const QString &action,QMouseEvent *event){if(!allowed||!send||scene()->sceneRect().isEmpty())return;const auto point=mapToScene(event->pos());const auto rect=scene()->sceneRect();if(!rect.contains(point))return;send({{"action",action},{"x",point.x()/rect.width()},{"y",point.y()/rect.height()},{"button",int(event->button())},{"buttons",int(event->buttons())}});}
	void mousePressEvent(QMouseEvent *e) override{pointer(QStringLiteral("press"),e);}
	void mouseMoveEvent(QMouseEvent *e) override{if(e->buttons())pointer(QStringLiteral("move"),e);}
	void mouseReleaseEvent(QMouseEvent *e) override{pointer(QStringLiteral("release"),e);}
	void wheelEvent(QWheelEvent *e) override{if(allowed&&send){const auto p=mapToScene(e->position().toPoint());const auto r=scene()->sceneRect();if(!r.isEmpty())send({{"action","wheel"},{"x",p.x()/r.width()},{"y",p.y()/r.height()},{"delta",qBound(-360,e->angleDelta().y(),360)}});}}
	void resizeEvent(QResizeEvent *e) override{QGraphicsView::resizeEvent(e);fitInView(scene()->sceneRect(),Qt::KeepAspectRatio);}
};
}
SharedView::SharedView(QWidget *parent):EditorTab(parent)
{
	auto *layout=new QVBoxLayout(this);auto *bar=new QHBoxLayout;
	auto *request=new QPushButton(tr("Request View Control"),this);bar->addWidget(request);
	connect(request,&QPushButton::clicked,this,[this]{emit control({{"action","request"}});});
	for(const auto &action:QStringList{"stepOver","stepInto","continue"}){auto *button=new QPushButton(action==QLatin1String("stepOver")?tr("Step Over"):action==QLatin1String("stepInto")?tr("Step Into"):tr("Continue"),this);bar->addWidget(button);connect(button,&QPushButton::clicked,this,[this,action]{emit control({{"action",action}});});}
	layout->addLayout(bar);auto *canvas=new Canvas(this);canvas->setScene(new QGraphicsScene(canvas));canvas->setMouseTracking(true);canvas->send=[this](const QJsonObject &action){emit control(action);};m_view=canvas;layout->addWidget(canvas,1);m_status=new QLabel(tr("Waiting for the host to share a view."),this);layout->addWidget(m_status);
}
void SharedView::receive(const QJsonObject &frame,bool control)
{
	if(frame.value("stopped").toBool()){static_cast<Canvas*>(m_view)->allowed=false;m_status->setText(tr("Stopped."));return;}
	const auto encoded=frame.value("image").toString().toLatin1();if(encoded.size()>1024*1024)return;
	const auto bytes=QByteArray::fromBase64(encoded);QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer,"JPEG");const auto size=reader.size();if(size.width()<=0||size.height()<=0||size.width()>1280||size.height()>960)return;
	const auto image=reader.read();if(image.isNull())return;
	m_view->scene()->clear();m_view->scene()->addPixmap(QPixmap::fromImage(image));m_view->scene()->setSceneRect(image.rect());m_view->fitInView(image.rect(),Qt::KeepAspectRatio);static_cast<Canvas*>(m_view)->allowed=control;
	m_status->setText(frame.value("title").toString()+QStringLiteral(" · ")+(control?tr("Control granted"):tr("Read-only")));
}
