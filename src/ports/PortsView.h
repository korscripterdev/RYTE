#pragma once

#include "editor/EditorTab.h"
#include "ports/Ports.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QTreeWidget;

// Ports and processes: the TCP ports programs on this computer listen on (3000, 8080 …) with
// their process, to find what holds a port and stop it.
class PortsView : public EditorTab
{
	Q_OBJECT

public:
	explicit PortsView(QWidget *parent = nullptr);
	QString title() const override { return tr("Ports"); }
	QString iconName() const override { return QStringLiteral("globe"); }
	void reload() override { refresh(); }

signals:
	void changePort(int port);

protected:
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	void refresh();
	void fill();
	void stopSelected(bool force);

	QLineEdit *m_filter;
	QTreeWidget *m_list;
	QPushButton *m_stop;
	QPushButton *m_kill;
	QLabel *m_status;
	QTimer *m_timer;
	QList<Ports::Listener> m_listeners;
	bool m_busy = false;
};
