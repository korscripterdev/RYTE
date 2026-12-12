#pragma once
#include <QObject>
#include <QByteArray>
#include <QStringList>
class QFileSystemWatcher;class QProcess;class QTimer;
class HotReload : public QObject
{
	Q_OBJECT
public:
	HotReload(const QString &root,const QString &source,const QString &compiler,const QStringList &arguments,qint64 pid,const QString &symbol,QObject *parent=nullptr);
	~HotReload() override;
	void start();
	void stop();
	bool busy() const { return m_phase != 0; }
	void setDebugger(const QString &program) { if (m_phase == 0) m_debugger = program; }
signals:
	void output(const QString &text);
	void applied();
private:
	void run();
	void finished(int code);
	QString m_root,m_source,m_compiler,m_symbol,m_directory,m_debugger;
	QStringList m_arguments;
	qint64 m_pid;
	QByteArray m_hash,m_layoutHash,m_pendingLayout;
	QFileSystemWatcher *m_watch;
	QTimer *m_timer;
	QTimer *m_poll;
	QProcess *m_process;
	bool m_enabled=false,m_pending=false;
	int m_phase=0;
};
