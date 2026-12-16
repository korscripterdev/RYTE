#include "data/SqlSandbox.h"
#include "core/Env.h"
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
SqlSandbox::SqlSandbox(const QString &query,QWidget *parent):EditorTab(parent)
{
	auto *layout=new QVBoxLayout(this);auto *bar=new QHBoxLayout;
	auto *load=new QPushButton(tr("Open Database…"),this);auto *runButton=new QPushButton(tr("Run"),this);
	bar->addWidget(load);bar->addWidget(runButton);bar->addStretch();layout->addLayout(bar);
	m_query=new QPlainTextEdit(query.isEmpty()?QStringLiteral("SELECT * FROM sample WHERE score >= 20;"):query,this);layout->addWidget(m_query,1);
	m_status=new QLabel(tr("Queries are read-only. Editing runs again after a short delay; each query has a five-second limit."),this);m_status->setWordWrap(true);layout->addWidget(m_status);
	m_results=new QTableWidget(this);m_results->setEditTriggers(QAbstractItemView::NoEditTriggers);m_results->horizontalHeader()->setStretchLastSection(true);layout->addWidget(m_results,2);
	m_debounce=new QTimer(this);m_debounce->setSingleShot(true);m_debounce->setInterval(400);
	connect(m_query,&QPlainTextEdit::textChanged,this,[this]{m_debounce->start();});connect(m_debounce,&QTimer::timeout,this,&SqlSandbox::run);
	connect(runButton,&QPushButton::clicked,this,&SqlSandbox::run);
	connect(load,&QPushButton::clicked,this,[this]{const auto file=QFileDialog::getOpenFileName(this,tr("Open Database…"),QString(),QStringLiteral("SQLite (*.db *.sqlite *.sqlite3);;All files (*)"));if(!file.isEmpty()){m_database=file;run();}});
	run();
}
void SqlSandbox::run()
{
	if(m_process){m_process->disconnect(this);m_process->kill();m_process->deleteLater();}
	auto *process=new QProcess(this);m_process=process;process->setProcessEnvironment(Env::environment());
	const auto python=Env::findFirstTool({QStringLiteral("python3"),QStringLiteral("python")});
	if(python.isEmpty()){m_status->setText(tr("Python 3 is required for the SQL sandbox."));process->deleteLater();m_process=nullptr;return;}
	connect(process,&QProcess::finished,this,[this,process](int){if(m_process!=process)return;m_process=nullptr;const auto reply=QJsonDocument::fromJson(process->readAllStandardOutput()).object();const auto error=reply.value("error").toString();if(!error.isEmpty()||reply.isEmpty()){m_status->setText(tr("SQL: %1").arg(error.isEmpty()?QString::fromUtf8(process->readAllStandardError()):error));}else{m_results->clear();const auto names=reply.value("columns").toArray();QStringList headers;for(const auto &n:names)headers<<n.toString();const auto rows=reply.value("rows").toArray();m_results->setColumnCount(names.size());m_results->setRowCount(rows.size());m_results->setHorizontalHeaderLabels(headers);for(int r=0;r<rows.size();++r){const auto row=rows[r].toArray();for(int c=0;c<row.size();++c)m_results->setItem(r,c,new QTableWidgetItem(row[c].isNull()?QStringLiteral("NULL"):row[c].toVariant().toString()));}m_status->setText(tr("%1 rows (maximum 1000)").arg(rows.size()));}process->deleteLater();});
	connect(process,&QProcess::errorOccurred,this,[this,process]{if(m_process==process)m_status->setText(process->errorString());});
	process->start(python,{QStringLiteral("-c"),QString::fromLatin1(R"PY(import sys,json,sqlite3,time,pathlib
try:
 a=json.load(sys.stdin)
 db=sqlite3.connect(pathlib.Path(a['path']).resolve().as_uri()+'?mode=ro',uri=True) if a['path'] else sqlite3.connect(':memory:')
 if not a['path']:
  db.executescript("CREATE TABLE sample(id INTEGER PRIMARY KEY,name TEXT,score REAL); INSERT INTO sample VALUES(1,'Ada',42),(2,'Lin',18),(3,'Sam',27);")
 if hasattr(db,'enable_load_extension'):
  db.enable_load_extension(False)
 if hasattr(db,'setlimit'):
  db.setlimit(sqlite3.SQLITE_LIMIT_LENGTH,1024*1024)
  db.setlimit(sqlite3.SQLITE_LIMIT_SQL_LENGTH,262144)
  db.setlimit(sqlite3.SQLITE_LIMIT_COLUMN,256)
 db.execute('PRAGMA cache_size=-16384')
 db.execute('PRAGMA query_only=ON')
 allowed={sqlite3.SQLITE_SELECT,sqlite3.SQLITE_READ,sqlite3.SQLITE_FUNCTION,sqlite3.SQLITE_RECURSIVE}
 db.set_authorizer(lambda action,*args: sqlite3.SQLITE_OK if action in allowed else sqlite3.SQLITE_DENY)
 deadline=time.monotonic()+5
 db.set_progress_handler(lambda: int(time.monotonic()>deadline),1000)
 cursor=db.execute(a['query'])
 rows=[];budget=4*1024*1024
 for _ in range(1000):
  row=cursor.fetchone()
  if row is None: break
  clean=[]
  for value in row:
   if isinstance(value,(str,bytes)) and len(value)>1024*1024:
    raise ValueError('SQL value exceeds 1 MiB')
   if isinstance(value,bytes): value='0x'+value[:256].hex()+('...' if len(value)>256 else '')
   if isinstance(value,str) and len(value)>4096: value=value[:4096]+'...'
   clean.append(value)
  budget-=len(json.dumps(clean))
  if budget<0: break
  rows.append(clean)
 print(json.dumps({'columns':[c[0] for c in cursor.description or []],'rows':rows},default=str))
except Exception as e: print(json.dumps({'error':str(e)}))
)PY")});
	process->write(QJsonDocument(QJsonObject{{"path",m_database},{"query",m_query->toPlainText()}}).toJson(QJsonDocument::Compact));process->closeWriteChannel();
	QTimer::singleShot(6500,process,[process]{if(process->state()!=QProcess::NotRunning)process->kill();});
}
