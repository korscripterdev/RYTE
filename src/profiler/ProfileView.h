#pragma once

#include "editor/EditorTab.h"
#include "profiler/Profile.h"

#include <QHash>
#include <QWidget>

class ProfileRunner;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTabWidget;
class QToolButton;
class QTreeWidget;

// Icicle-style flame graph: the root on top, callees below, each box as wide as its share of
// the samples. Click a box to zoom into it (its callers stay full width above), click the top
// row or press Escape to zoom out; double-click opens the source when it is known.
class FlameGraph : public QWidget
{
	Q_OBJECT

public:
	explicit FlameGraph(QWidget *parent = nullptr);
	void setProfile(const Profile *profile);
	void setHighlight(const QString &text);
	void zoomTo(int node);
	int zoomNode() const { return m_zoom; }
	QSize sizeHint() const override;

signals:
	void openRequested(int node);
	void zoomChanged(int node);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	bool event(QEvent *event) override;

private:
	struct Box {
		int node;
		QRectF rect;
	};
	void layoutBoxes();
	int nodeAt(const QPointF &pos) const;
	int rowHeight() const;

	const Profile *m_profile = nullptr;
	QList<Box> m_boxes;
	QString m_highlight;
	int m_zoom = 0;
	int m_hover = -1;
	int m_depth = 0;
};

// The result of a profiling run in a tab: flame graph, the functions by time spent in them,
// and the program's output. Opened by Run > Profile Current Python File / Profile Program….
class ProfileView : public EditorTab
{
	Q_OBJECT

public:
	explicit ProfileView(const QString &title, QWidget *parent = nullptr);
	~ProfileView() override;

	QString title() const override { return m_title; }
	QString iconName() const override { return QStringLiteral("zap"); }
	ProfileRunner *runner() const { return m_runner; }
	const Profile &profile() const { return m_profile; }
	// Where to look for source files the sampler names without a folder (macOS sample).
	void setSourceRoot(const QString &dir);

signals:
	void openLocation(const QString &path, int line, int column); // 0-based line, like MainWindow::openFile

private:
	void showProfile(const Profile &profile, const QString &error);
	void fillTable();
	void openNode(int node);
	QString location(const QString &file) const;

	QString m_title;
	QString m_sourceRoot;
	mutable QHash<QString, QString> m_found; // file name -> path under the source root
	Profile m_profile;
	ProfileRunner *m_runner;
	QLabel *m_status;
	QToolButton *m_stop;
	QToolButton *m_reset;
	QLineEdit *m_search;
	QTabWidget *m_tabs;
	FlameGraph *m_flame;
	QTreeWidget *m_table;
	QPlainTextEdit *m_output;
};
