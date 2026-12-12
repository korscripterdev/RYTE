#include "ui/MainWindow.h"
#include "reload/HotReload.h"
#include "ai/AiCli.h"
#include "core/Env.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "editor/CodeEditorTab.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QSaveFile>
#include <QUuid>
#include <QStandardPaths>

void MainWindow::nativeRecord(const QString &action)
{
	const auto rr=Env::findTool(QStringLiteral("rr"));
#ifdef Q_OS_LINUX
	if(rr.isEmpty()){notify(tr("Install rr to record and reverse native programs."),Toast::Warning);return;}
#else
	Q_UNUSED(rr)
	notify(tr("Native rr recording requires Linux and a supported CPU. Python trace inspection remains available here."),Toast::Warning);return;
#endif
	showBottomTab(TerminalTab);
	if(action==QLatin1String("back")){if(m_nativeReplayTerminal && m_nativeReplayTerminal->isBusy())m_nativeReplayTerminal->sendInput(QStringLiteral("reverse-stepi\n"));return;}
	if(action==QLatin1String("import")){
		const auto archive=QFileDialog::getOpenFileName(this,tr("Native Replay"),m_root,QStringLiteral("Native trace (*.trace)"));if(archive.isEmpty())return;
		const auto python=Env::findFirstTool({QStringLiteral("python3"),QStringLiteral("python")});if(python.isEmpty())return;
		const auto staging=QDir(m_root.isEmpty()?QDir::tempPath():m_root).filePath(QStringLiteral(".ryte/traces/import-")+QUuid::createUuid().toString(QUuid::WithoutBraces));QDir().mkpath(staging);
		QFile script(QStringLiteral(":/native/trace_archive.py"));QFile helper(QDir(staging).filePath(QStringLiteral("trace_archive.py")));if(!script.open(QIODevice::ReadOnly)||!helper.open(QIODevice::WriteOnly)||helper.write(script.readAll())<0)return;helper.close();
		m_nativeReplayTerminal=m_terminal->runInNewTerminal(AiCli::shellCommand(python,{helper.fileName(),QStringLiteral("unpack"),archive,QDir(staging).filePath(QStringLiteral("recording")),rr},false),staging,tr("Native Replay"));return;
	}
	if(action==QLatin1String("record")){
		const auto program=QFileDialog::getOpenFileName(this,tr("Program"),m_root);if(program.isEmpty())return;bool ok=false;
		const auto args=QInputDialog::getText(this,tr("Arguments"),tr("Arguments"),QLineEdit::Normal,QString(),&ok);if(!ok)return;
		m_nativeTrace=QDir(m_root.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation):m_root).filePath(QStringLiteral(".ryte/traces/")+QUuid::createUuid().toString(QUuid::WithoutBraces));QDir().mkpath(QFileInfo(m_nativeTrace).absolutePath());
		QStringList parameters{QStringLiteral("record"),QStringLiteral("-o"),m_nativeTrace,program};parameters+=QProcess::splitCommand(args);
		m_terminal->runInNewTerminal(AiCli::shellCommand(rr,parameters,Env::isWindows()),QFileInfo(program).absolutePath(),tr("Native Recording"));return;
	}
	if(action==QLatin1String("replay")){
		const auto folder=QFileDialog::getExistingDirectory(this,tr("Native Replay"),m_nativeTrace);if(folder.isEmpty())return;m_nativeTrace=folder;
		m_nativeReplayTerminal=m_terminal->runInNewTerminal(AiCli::shellCommand(rr,{QStringLiteral("replay"),folder},false),m_root,tr("Native Replay"));return;
	}
	if(action==QLatin1String("export")){
		if(m_nativeTrace.isEmpty())return;const auto path=QFileDialog::getSaveFileName(this,tr("Save Trace…"),m_nativeTrace+QStringLiteral(".trace"),QStringLiteral("Native trace (*.trace)"));if(path.isEmpty())return;
		const auto python=Env::findFirstTool({QStringLiteral("python3"),QStringLiteral("python")});if(python.isEmpty())return;
		const auto helperPath=QDir(QFileInfo(m_nativeTrace).absolutePath()).filePath(QStringLiteral("trace_archive.py"));QFile script(QStringLiteral(":/native/trace_archive.py")),helper(helperPath);if(!script.open(QIODevice::ReadOnly)||!helper.open(QIODevice::WriteOnly)||helper.write(script.readAll())<0)return;helper.close();
		const auto command=AiCli::shellCommand(rr,{QStringLiteral("pack"),m_nativeTrace},false)+QStringLiteral(" && ")+AiCli::shellCommand(python,{helperPath,QStringLiteral("pack"),m_nativeTrace,path},false);
		m_terminal->runInNewTerminal(command,m_root,tr("Save Trace…"));
	}
}

void MainWindow::nativeHotSwap()
{
	if(m_hotReload && m_hotReload->busy()){notify(tr("Working…"));return;}
	auto *tab=currentCodeTab();if(!tab)return;
	const auto file=tab->filePath();const auto suffix=QFileInfo(file).suffix().toLower();
	if(suffix==QLatin1String("cs")){
		if(m_dotnetWatchTerminal && m_dotnetWatchTerminal->isBusy())return;
		const auto dotnet=Env::findTool(QStringLiteral("dotnet"));if(dotnet.isEmpty()){notify(tr("The package manager is not installed."),Toast::Warning);return;}
		QString project=QFileInfo(file).absolutePath();for(int depth=0;depth<12;++depth){QDir directory(project);if(!directory.entryList({QStringLiteral("*.csproj")},QDir::Files).isEmpty())break;const auto before=project;if(!directory.cdUp())break;project=directory.absolutePath();if(project==before||(!m_root.isEmpty()&&!project.startsWith(m_root))){project=m_root;break;}}
		showBottomTab(TerminalTab);m_dotnetWatchTerminal=m_terminal->runInNewTerminal(AiCli::shellCommand(dotnet,{QStringLiteral("watch")},Env::isWindows()),project,tr("Hot Reload"));return;
	}
	const auto debugger=Env::findTool(QStringLiteral("lldb"));const auto compiler=Env::findTool(suffix==QLatin1String("rs")?QStringLiteral("rustc"):suffix==QLatin1String("c")?QStringLiteral("clang"):QStringLiteral("clang++"));
	if(debugger.isEmpty()||compiler.isEmpty()){notify(tr("Install LLDB and the source compiler before hot swapping."),Toast::Warning);return;}
	bool ok=false;const int pid=QInputDialog::getInt(this,tr("Hot Reload"),tr("PID"),1,1,2147483647,1,&ok);if(!ok)return;
	const auto symbol=QInputDialog::getText(this,tr("Hot Reload"),tr("Exported function name"),QLineEdit::Normal,QString(),&ok).trimmed();if(!ok||symbol.isEmpty())return;
	const auto options=QInputDialog::getText(this,tr("Hot Reload"),tr("Additional compiler arguments"),QLineEdit::Normal,QString(),&ok);if(!ok)return;
	QStringList arguments=suffix==QLatin1String("rs")?QStringList{QStringLiteral("--crate-type"),QStringLiteral("cdylib")}:QStringList{Env::isMac()?QStringLiteral("-dynamiclib"):QStringLiteral("-shared"),QStringLiteral("-fPIC"),QStringLiteral("-g"),QStringLiteral("-O0")};
	if(Env::isMac()&&suffix!=QLatin1String("rs"))arguments<<QStringLiteral("-undefined")<<QStringLiteral("dynamic_lookup");
	arguments+=QProcess::splitCommand(options);
	if(QMessageBox::question(this,tr("Hot Reload"),tr("Watch this file, compile changes, and patch the exported function in process %1? In-flight calls and incompatible layouts are rejected. OS debugging permissions are required.").arg(pid)+QLatin1Char('\n')+AiCli::shellCommand(compiler,arguments,Env::isWindows())+QLatin1Char(' ')+file)!=QMessageBox::Yes)return;
	if(!tab->saveWithoutFormatting())return;
	if(m_hotReload){m_hotReload->stop();m_hotReload->deleteLater();}
	auto *reload=new HotReload(m_root.isEmpty()?QFileInfo(file).absolutePath():m_root,file,compiler,arguments,pid,symbol,this);m_hotReload=reload;
	connect(reload,&HotReload::output,this,[this](const QString &text){appendOutput(text);});connect(reload,&HotReload::applied,this,[this]{notify(tr("Hot reload applied."));});reload->start();
}
