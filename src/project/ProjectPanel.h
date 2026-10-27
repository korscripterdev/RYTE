#pragma once

#include "project/ProjectTools.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;

class ProjectPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ProjectPanel(QWidget *parent = nullptr);
	void setRoot(const QString &root);
	void runAction(ProjectTools::Action action);

	void refreshScripts();

signals:
	void runInTerminal(const QString &command, const QString &cwd);
	void runCurrentFile();
	void openFileRequested(const QString &path);

private:
	void refreshToolchains();
	void refreshServers();
	void loadGradleTasks();

	QString m_root;
	QLabel *m_systems;
	QTreeWidget *m_gradleTasks;
	QPushButton *m_loadTasks;
	QTreeWidget *m_tools;
	QTreeWidget *m_servers;
	QCheckBox *m_autoInstall;
	QTreeWidget *m_scripts;
	class QLineEdit *m_scriptFilter;
	class QFileSystemWatcher *m_scriptWatcher;
	class QTimer *m_scriptTimer;
};
