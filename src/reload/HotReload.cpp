#include "reload/HotReload.h"
#include "core/Env.h"
#include "ai/AiCli.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <QUuid>
HotReload::HotReload(const QString &root,const QString &source,const QString &compiler,const QStringList &arguments,qint64 pid,const QString &symbol,QObject *parent)
:QObject(parent),m_root(root),m_source(source),m_compiler(compiler),m_symbol(symbol),m_arguments(arguments),m_pid(pid),m_watch(new QFileSystemWatcher(this)),m_timer(new QTimer(this)),m_poll(new QTimer(this)),m_process(new QProcess(this))
{
	m_poll->setInterval(1000);connect(m_poll,&QTimer::timeout,this,&HotReload::run);
	m_debugger=Env::findTool(QStringLiteral("lldb"));m_timer->setSingleShot(true);m_timer->setInterval(350);m_process->setProcessChannelMode(QProcess::MergedChannels);m_process->setProcessEnvironment(Env::environment());
	auto change=[this]{if(m_enabled)m_timer->start();};connect(m_watch,&QFileSystemWatcher::fileChanged,this,change);connect(m_watch,&QFileSystemWatcher::directoryChanged,this,change);connect(m_timer,&QTimer::timeout,this,&HotReload::run);
	connect(m_process,&QProcess::readyReadStandardOutput,this,[this]{emit output(QString::fromUtf8(m_process->readAllStandardOutput()));});connect(m_process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int code,QProcess::ExitStatus status){finished(status==QProcess::NormalExit?code:-1);});
	connect(m_process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){if(error==QProcess::FailedToStart){m_phase=0;emit output(m_process->errorString());}});
}
HotReload::~HotReload(){stop();if(m_process->state()!=QProcess::NotRunning&&m_phase==2)m_process->waitForFinished(15000);}
void HotReload::start(){m_enabled=true;m_poll->start();m_watch->addPath(QFileInfo(m_source).absolutePath());m_watch->addPath(m_source);run();}
void HotReload::stop(){m_enabled=false;m_poll->stop();m_timer->stop();if(!m_watch->files().isEmpty())m_watch->removePaths(m_watch->files());if(!m_watch->directories().isEmpty())m_watch->removePaths(m_watch->directories());if(m_phase==1)m_process->kill();}
void HotReload::run()
{
	if(!m_enabled)return;if(m_phase){m_pending=true;return;}
	QFile source(m_source);if(!source.open(QIODevice::ReadOnly)||source.size()>8*1024*1024)return;const auto hash=QCryptographicHash::hash(source.readAll(),QCryptographicHash::Sha256);if(hash==m_hash)return;m_hash=hash;if(!m_watch->files().contains(m_source))m_watch->addPath(m_source);
	m_directory=QDir(m_root).filePath(QStringLiteral(".ryte/hot-reload/")+QUuid::createUuid().toString(QUuid::WithoutBraces));if(!QDir().mkpath(m_directory)){emit output(tr("Could not create a hot reload directory."));return;}
	const auto library=QDir(m_directory).filePath(Env::isMac()?QStringLiteral("replacement.dylib"):Env::isWindows()?QStringLiteral("replacement.dll"):QStringLiteral("replacement.so"));
	QJsonObject config{{"pid",double(m_pid)},{"symbol",m_symbol.contains(QLatin1Char('!'))?m_symbol.section(QLatin1Char('!'),1):m_symbol},{"library",library}};if(m_symbol.contains(QLatin1Char('!')))config["originalImage"]=m_symbol.section(QLatin1Char('!'),0,0);QFile state(QDir(m_root).filePath(QStringLiteral(".ryte/hot-reload-state.json")));
	m_pendingLayout.clear();if(state.open(QIODevice::ReadOnly)){const auto raw=state.readAll();const auto layouts=QJsonDocument::fromJson(raw).object();m_pendingLayout=QCryptographicHash::hash(QJsonDocument(layouts).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256);if(m_pendingLayout!=m_layoutHash){config["state"]=layouts.value("state");config["stateHandlesOnly"]=layouts.value("stateHandlesOnly");}}
	QFile script(QStringLiteral(":/native/hotswap.py")),copy(QDir(m_directory).filePath(QStringLiteral("hotswap.py"))),settings(QDir(m_directory).filePath(QStringLiteral("config.json")));
	if(!script.open(QIODevice::ReadOnly)||!copy.open(QIODevice::WriteOnly)||copy.write(script.readAll())<0||!settings.open(QIODevice::WriteOnly)||settings.write(QJsonDocument(config).toJson())<0){emit output(tr("Could not create a hot reload directory."));return;}copy.close();settings.close();
	auto args=m_arguments;args<<m_source<<QStringLiteral("-o")<<library;m_phase=1;m_process->setWorkingDirectory(m_root);m_process->start(m_compiler,args);
}
void HotReload::finished(int code)
{
	if(m_phase==1&&code==0&&m_enabled){m_phase=2;const auto script=QDir(m_directory).filePath(QStringLiteral("hotswap.py")),config=QDir(m_directory).filePath(QStringLiteral("config.json"));m_process->start(m_debugger,{QStringLiteral("-b"),QStringLiteral("-o"),QStringLiteral("command script import ")+AiCli::shellCommand(script,{},false),QStringLiteral("-o"),QStringLiteral("ryte-hot-swap ")+AiCli::shellCommand(config,{},false)});return;}
	if(m_phase==2&&code==0){m_layoutHash=m_pendingLayout;emit applied();}else if(m_enabled){emit output(tr("Hot reload failed (exit %1). The previous function remains active unless LLDB reported a rollback failure.").arg(code));m_hash.clear();}
	m_phase=0;if(m_enabled&&m_pending){m_pending=false;m_timer->start();}
}
