#pragma once

#include "editor/EditorTab.h"

class Docker;
class QLabel;
class QPushButton;
class QTimer;
class QTreeWidget;

// Docker's containers (grouped by Compose project) and images: start, stop, restart, remove,
// logs and a shell in the terminal, and Compose up / down for the workspace folder. The lists
// refresh every few seconds while the tab is visible.
class DockerView : public EditorTab
{
	Q_OBJECT

public:
	explicit DockerView(const QString &root, QWidget *parent = nullptr);
	QString title() const override { return tr("Docker"); }
	QString iconName() const override { return QStringLiteral("package"); }
	void reload() override { refresh(); }
	Docker *docker() const { return m_docker; }

signals:
	// Long-running or interactive commands (logs -f, exec -it, compose up) go to a terminal.
	void runInTerminal(const QString &program, const QStringList &args, const QString &cwd, const QString &title);

protected:
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	void refresh();
	void containerAction(const QString &action);
	void removeImage();
	void updateButtons();
	QStringList selectedContainers(bool *anyRunning = nullptr, bool *anyStopped = nullptr) const;
	void setStatus(const QString &text, bool error);

	Docker *m_docker;
	QString m_root;
	QTreeWidget *m_containers;
	QTreeWidget *m_images;
	QPushButton *m_start, *m_stop, *m_restart, *m_remove, *m_logs, *m_shell, *m_removeImage;
	QPushButton *m_composeUp, *m_composeDown;
	QLabel *m_status;
	QTimer *m_timer;
	bool m_busy = false;
};
