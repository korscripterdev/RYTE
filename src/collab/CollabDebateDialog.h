#pragma once
#include <QDialog>
#include <QPointer>

class CollabDebate;
class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QTextBrowser;
class QLabel;
class QPushButton;
class QCheckBox;
class QSpinBox;
class QCloseEvent;
class CollabCliAgent;

// One local participant and its locally authenticated official CLI.
class CollabDebateDialog : public QDialog
{
	Q_OBJECT
public:
	CollabDebateDialog(CollabDebate *debate, const QString &fileContext, QWidget *parent = nullptr, bool embedded = false);
	CollabDebate *controller() const { return m_debate; }

signals:
	void applyToChat(const QString &prompt); // send the debate's conclusion to the AI chat

protected:
	void closeEvent(QCloseEvent *event) override;
	void done(int result) override;

private:
	void refresh();
	bool chooseLocalAgent();
	void connectAccount();
	void approve();
	void stopDebate();
	QPointer<CollabDebate> m_debate;
	CollabCliAgent *m_agent;
	QString m_backend, m_model, m_program;
	QPointer<QDialog> m_login;
	QString m_fileContext, m_seenId, m_approvedId, m_token, m_answer;
	void exportTranscript();
	QComboBox *m_providers, *m_models;
	QLineEdit *m_topic, *m_stance;
	QPlainTextEdit *m_context;
	QTextBrowser *m_transcript;
	QLabel *m_roster, *m_status, *m_error;
	QPushButton *m_start, *m_join, *m_stop, *m_connect, *m_export, *m_apply;
	QCheckBox *m_include;
	QSpinBox *m_rounds;
};
