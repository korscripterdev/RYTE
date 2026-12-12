#pragma once

#include "editor/EditorTab.h"
#include "plot/Expr.h"

#include <QElapsedTimer>
#include <QMap>
#include <QPointF>

class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QSlider;
class QTimer;
class QToolButton;

class PlotCanvas;

// A maths / physics sandbox: one formula of x per line, every other name becomes a slider, and
// t counts seconds while ▶ runs, so `y = A*sin(k*x - w*t)` is a moving wave.
class PlotView : public EditorTab
{
	Q_OBJECT

public:
	explicit PlotView(QWidget *parent = nullptr);
	QString title() const override { return tr("Plot Sandbox"); }
	QString iconName() const override { return QStringLiteral("grid"); }

	struct Curve
	{
		QString text;
		Expr expr;
		QList<Expr> coordinates;
	};
	QList<Curve> curves() const { return m_curves; }
	QHash<QString, double> values() const;
	void setFormulas(const QString &text); // tests

private:
	void parse();
	void rebuildSliders();

	QPlainTextEdit *m_edit;
	QLabel *m_error;
	QFormLayout *m_sliders;
	QWidget *m_sliderBox;
	PlotCanvas *m_canvas;
	QToolButton *m_play;
	QTimer *m_timer;
	QElapsedTimer m_clock;
	double m_t = 0;
	double m_offset = 0;
	QList<Curve> m_curves;
	QMap<QString, double> m_params; // kept across edits so a slider keeps its place
};
