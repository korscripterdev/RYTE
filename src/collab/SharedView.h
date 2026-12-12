#pragma once
#include "editor/EditorTab.h"
#include <QJsonObject>
class QLabel; class QGraphicsView; class QGraphicsScene;
class SharedView : public EditorTab
{
	Q_OBJECT
public:
	explicit SharedView(QWidget *parent=nullptr);
	QString title() const override{return tr("Shared View");}
	QString iconName() const override{return QStringLiteral("live");}
	void receive(const QJsonObject &frame,bool control);
signals:
	void control(const QJsonObject &action);
private:
	QGraphicsView *m_view;
	QLabel *m_status;
};
