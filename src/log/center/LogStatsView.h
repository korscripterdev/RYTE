#pragma once

#include "log/LogReader.h"

#include <QWidget>

// Statistics of the events the Log Center shows: counts by level, events and errors per minute,
// the busiest categories and the modules with the most warnings. Drawn with the theme's colors.
class LogStatsView : public QWidget
{
	Q_OBJECT

public:
	explicit LogStatsView(QWidget *parent = nullptr);
	void setStatistics(const Log::Statistics &stats);
	void setBusy(bool busy);
	QSize sizeHint() const override { return QSize(600, 220); }
	static QString text(const Log::Statistics &stats); // the same as plain text (commands, copy)

signals:
	void levelClicked(Log::Level level);
	void categoryClicked(const QString &category);
	void minuteClicked(qint64 fromMs, qint64 toMs);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	struct Hit {
		QRect rect;
		int kind; // 0 level, 1 category, 2 minute
		QVariant value;
	};
	Log::Statistics m_stats;
	QList<Hit> m_hits;
	bool m_busy = false;
};
