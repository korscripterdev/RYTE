#include "ui/MainWindow.h"
#include "core/Env.h"
#include "ui/MainWindowPanels.h"
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>
#include <QUuid>
#include "profiler/GpuProfile.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"
#include "ui/Toast.h"
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QTextBlock>
#include <cmath>
void MainWindow::importGpuProfile(const QString &supplied)
{
	const auto path=supplied.isEmpty()?QFileDialog::getOpenFileName(this,tr("Import GPU Source Profile…"),m_root,QStringLiteral("CSV (*.csv);;All files (*)")):supplied;if(path.isEmpty())return;
	QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>64*1024*1024){notify(tr("Could not read %1").arg(path),Toast::Error);return;}
	const auto report=GpuProfile::parse(QString::fromUtf8(file.readAll()));if(!report.error.isEmpty()){notify(tr("GPU profile: %1").arg(report.error),Toast::Error);return;}
	QStringList metrics;for(const auto &line:report.lines){const auto key=line.metric+QStringLiteral(" [")+line.unit+QLatin1Char(']');if(!metrics.contains(key))metrics<<key;}
	bool ok=false;const auto metric=QInputDialog::getItem(this,tr("Import GPU Source Profile…"),tr("Metric"),metrics,0,false,&ok);if(!ok)return;
	QHash<QString,QHash<int,double>> files;double maximum=0;
	for(const auto &line:report.lines){if(line.metric+QStringLiteral(" [")+line.unit+QLatin1Char(']')!=metric)continue;const auto absolute=QFileInfo(QDir(m_root).filePath(line.file)).absoluteFilePath();files[absolute][line.line-1]+=line.value;maximum=qMax(maximum,files[absolute][line.line-1]);}
	for(auto *tab:allTabs())if(auto *code=qobject_cast<CodeEditorTab*>(tab)){
		auto *editor=code->editor();editor->removeExtensionDecorations(QStringLiteral("ryte.gpu#"));const auto lines=files.value(QFileInfo(code->filePath()).absoluteFilePath());
		for(auto it=lines.begin();it!=lines.end();++it){const auto block=editor->document()->findBlockByNumber(it.key());if(!block.isValid())continue;QTextCursor cursor(block);cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);QColor color=RYTE_THEME.theme().color("error");color.setAlpha(20+int(125*std::log1p(it.value())/qMax(1e-12,std::log1p(maximum))));
			editor->setExtensionDecorations(QStringLiteral("ryte.gpu#")+QString::number(it.key()),{{"backgroundColor",color.name(QColor::HexRgb)+QStringLiteral("%1").arg(color.alpha(),2,16,QLatin1Char('0'))}},{{cursor,QStringLiteral("%1: %2").arg(metric).arg(it.value()),QString()}});
		}
	}
	notify(tr("GPU profile applied to matching open files. Units are preserved; samples are not nanoseconds."));
}

void MainWindow::captureGpuProfile()
{
	if(m_gpuProcess&&m_gpuProcess->state()!=QProcess::NotRunning){notify(tr("Working…"));return;}
	const auto ncu=Env::findTool(QStringLiteral("ncu")),python=Env::findFirstTool({QStringLiteral("python3"),QStringLiteral("python")});
	if(ncu.isEmpty()||python.isEmpty()){notify(tr("Install NVIDIA Nsight Compute and Python 3 to capture GPU source measurements."),Toast::Warning);return;}
	const auto program=QFileDialog::getOpenFileName(this,tr("GPU: Capture Source Profile…"),m_root);if(program.isEmpty())return;
	bool ok=false;const auto arguments=QInputDialog::getText(this,tr("Arguments"),tr("Arguments"),QLineEdit::Normal,QString(),&ok);if(!ok)return;
	const auto moduleFolder=QFileDialog::getExistingDirectory(this,tr("Nsight Python Module Folder (optional)"),QFileInfo(ncu).absolutePath()+QStringLiteral("/../extras/python"));
	const auto folder=QDir(m_root.isEmpty()?QDir::tempPath():m_root).filePath(QStringLiteral(".ryte/gpu-profiles/")+QUuid::createUuid().toString(QUuid::WithoutBraces));if(!QDir().mkpath(folder))return;
	const auto helper=QDir(folder).filePath(QStringLiteral("ncu_source.py")),report=QDir(folder).filePath(QStringLiteral("capture.ncu-rep")),csv=QDir(folder).filePath(QStringLiteral("source.csv"));
	QFile resource(QStringLiteral(":/native/ncu_source.py")),file(helper);if(!resource.open(QIODevice::ReadOnly)||!file.open(QIODevice::WriteOnly)||file.write(resource.readAll())<0)return;file.close();
	auto *process=new QProcess(this);m_gpuProcess=process;process->setWorkingDirectory(m_root.isEmpty()?QFileInfo(program).absolutePath():m_root);process->setProcessEnvironment(Env::programEnvironment());process->setProcessChannelMode(QProcess::MergedChannels);
	auto phase=std::make_shared<int>(0);showBottomTab(OutputTab);
	connect(process,&QProcess::readyReadStandardOutput,this,[this,process]{appendOutput(QString::fromUtf8(process->readAllStandardOutput()));});
	connect(process,&QProcess::errorOccurred,this,[this,process](QProcess::ProcessError error){appendOutput(process->errorString());if(error==QProcess::FailedToStart){if(m_gpuProcess==process)m_gpuProcess=nullptr;process->deleteLater();}});
	connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[=,this](int code,QProcess::ExitStatus status){
		if(code!=0||status!=QProcess::NormalExit){notify(tr("GPU profile capture failed; see Output."),Toast::Error);if(m_gpuProcess==process)m_gpuProcess=nullptr;process->deleteLater();return;}
		if(*phase==0){*phase=1;QStringList args{QStringLiteral("--target-processes"),QStringLiteral("all"),QStringLiteral("--set"),QStringLiteral("full"),QStringLiteral("--import-source"),QStringLiteral("yes"),QStringLiteral("--export"),report,program};args+=QProcess::splitCommand(arguments);process->start(ncu,args);return;}
		if(*phase==1){*phase=2;process->start(python,{helper,report,moduleFolder,csv});return;}
		if(m_gpuProcess==process)m_gpuProcess=nullptr;process->deleteLater();importGpuProfile(csv);
	});
	process->start(python,{helper,QStringLiteral("--probe"),moduleFolder});
}
