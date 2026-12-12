#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class QTreeWidget;

// Hackable Studio's side bar: the folder's programs to take apart, and the reversing and security tools.
class HackPanel : public QWidget
{
	Q_OBJECT

public:
	explicit HackPanel(QWidget *parent = nullptr);
	void setFolderSource(std::function<QString()> source) { m_folder = std::move(source); }
	void refresh();

signals:
	void openRequested(const QString &path); // reverse it
	void runCommand(const QString &commandId);
	void openFolderRequested();

protected:
	void showEvent(QShowEvent *event) override;

private:
	std::function<QString()> m_folder;
	QLabel *m_name;
	QLabel *m_path;
	QLabel *m_count;
	QTreeWidget *m_tree;
	QWidget *m_empty;
};
