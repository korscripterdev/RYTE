#pragma once
#include <QDialog>
#include <QPointer>
class UnityCollab;
class QLineEdit;
class QLabel;
class QTreeWidget;
class QPushButton;
class UnityCollabDialog : public QDialog
{
	Q_OBJECT
  public:
	UnityCollabDialog(UnityCollab *sync, const QString &suggested, QWidget *parent = nullptr,
					  bool embedded = false);
	UnityCollab *controller() const { return m_sync; }

  private:
	void refresh();
	QString selected() const;
	QPointer<UnityCollab> m_sync;
	QLineEdit *m_folder;
	QLabel *m_status;
	QTreeWidget *m_files;
	QPushButton *m_connect, *m_syncNow, *m_publish, *m_remote, *m_local, *m_lock, *m_unlock;
};
