#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class QTreeWidget;

// Dev Studio's side bar: the project folder's screens, flows, scenes and assets, with Run and New buttons.
class DevProjectPanel : public QWidget
{
	Q_OBJECT

public:
	enum NewKind { Screen, Flow, Scene };
	explicit DevProjectPanel(QWidget *parent = nullptr);
	// Where the project lives (the open folder); asked on every refresh.
	void setFolderSource(std::function<QString()> source) { m_folder = std::move(source); }
	void refresh();

signals:
	void openRequested(const QString &path);
	void newRequested(NewKind kind);
	void runRequested();
	void openFolderRequested();

protected:
	void showEvent(QShowEvent *event) override;

private:
	std::function<QString()> m_folder;
	QLabel *m_name;
	QLabel *m_path;
	QTreeWidget *m_tree;
	QWidget *m_empty;
};
