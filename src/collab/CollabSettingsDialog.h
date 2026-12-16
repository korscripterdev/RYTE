#pragma once
#include <QDialog>
#include <QPointer>
class QComboBox;
class QLineEdit;
class QSpinBox;
class QLabel;
class QPushButton;
class QTabWidget;
class CollabSession;

class CollabSettingsDialog : public QDialog
{
	Q_OBJECT
  public:
	struct Options {
		int engine = 0; // General, Unity, Unreal, Godot
		bool hosting = true, rtc = false;
		QString name, folder, address, code;
		quint16 port = 47711;
	};
	explicit CollabSettingsDialog(const Options &options, QWidget *parent);
	Options options() const;
	void setSession(CollabSession *session);
	void setPanel(int tab, QWidget *panel);
	void setConnectionPage(QWidget *page);
	void selectTab(int index);
	void showError(const QString &message);
	void setPending(bool pending);
  signals:
	void startRequested();
	void leaveRequested();
	void closing();

  protected:
	void done(int result) override;

  private:
	void refresh();
	QPointer<CollabSession> m_session;
	QPointer<QWidget> m_rtcPage;
	QTabWidget *m_tabs;
	QWidget *m_form, *m_connection;
	QComboBox *m_engine, *m_role, *m_transport;
	QLineEdit *m_name, *m_folder, *m_address, *m_code;
	QSpinBox *m_port;
	QLabel *m_status;
	QPushButton *m_start, *m_leave, *m_copy;
	bool m_pending = false;
};
