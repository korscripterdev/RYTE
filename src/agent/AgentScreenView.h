#pragma once

#include "agent/AgentScreen.h"
#include "editor/EditorTab.h"

#include <QDateTime>
#include <QImage>
#include <QTimer>

class QLabel;
class QListWidget;
class QPushButton;

// The AI Screen tab: what the AI's own RYTE (AgentScreen) shows right now, where it last clicked,
// and every action so far. It reads AgentScreen::folder(), so it follows RYTE's chat and ryte-mcp alike.
class AgentScreenView : public EditorTab
{
	Q_OBJECT

public:
	explicit AgentScreenView(QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("eye"); }

private:
	void poll();
	void stopSession();

	class FrameView *m_frame;
	QLabel *m_status;
	QPushButton *m_stop;
	QListWidget *m_log;
	QPushButton *m_show;
	QTimer m_timer;
	QDateTime m_frameTime;
	qint64 m_logSize = -1;
};
