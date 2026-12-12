#include "codemap/CodeMap.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QDirIterator>
#include <functional>

void CodeMap::addClangAst(Map &map,const QJsonObject &ast,const QString &root,const QString &source)
{
	QHash<QString,QString> symbols, globals;
	QHash<QString,int> definitions, knownFunctions;
	for(int i=0;i<map.functions.size();++i)knownFunctions.insert(map.functions[i].name,i);
	const auto base=QDir(root);QString currentFile=source;
	std::function<void(const QJsonObject &,QString,bool)> collect=[&](const QJsonObject &n,QString scope,bool inFunction){
		const auto kind=n.value("kind").toString(),name=n.value("name").toString();
		const auto loc=n.value("loc").toObject();const auto file=loc.value("file").toString();if(!file.isEmpty())currentFile=file;
		const QString qualified=scope.isEmpty()?name:scope+QStringLiteral("::")+name;
		const bool function=kind==QLatin1String("FunctionDecl")||kind==QLatin1String("CXXMethodDecl")||kind==QLatin1String("CXXConstructorDecl");
		if(function&&!name.isEmpty()) {
			const QString key=n.value("mangledName").toString(qualified+QLatin1Char(' ')+n.value("type").toObject().value("qualType").toString());
			symbols[n.value("id").toString()]=key;
			bool body=false;for(const auto &c:n.value("inner").toArray())if(c.toObject().value("kind")==QLatin1String("CompoundStmt"))body=true;
			const QString path=QFileInfo(currentFile).absoluteFilePath();
			if(body && (path+QLatin1Char('/')).startsWith(base.absolutePath()+QLatin1Char('/'))) {
				Function f;f.name=key;f.displayName=qualified;f.file=base.relativeFilePath(path);f.line=loc.value("line").toInt(1);
				const auto range=n.value("range").toObject();f.lines=qMax(1,range.value("end").toObject().value("line").toInt(f.line)-f.line+1);
				int index=knownFunctions.value(key,-1);
				if(index<0){index=map.functions.size();map.functions<<f;knownFunctions.insert(key,index);}
				definitions[n.value("id").toString()]=index;
			}
		}
		if(!inFunction && (kind==QLatin1String("VarDecl")||kind==QLatin1String("FieldDecl")) && !name.isEmpty())globals[n.value("id").toString()]=qualified;
		const bool context=kind==QLatin1String("NamespaceDecl")||kind==QLatin1String("CXXRecordDecl")||kind==QLatin1String("RecordDecl");
		for(const auto &child:n.value("inner").toArray())collect(child.toObject(),context&&!name.isEmpty()?qualified:scope,inFunction||function);
	};
	collect(ast,QString(),false);
	std::function<void(const QJsonObject &,int,bool)> references=[&](const QJsonObject &node,int owner,bool write){
		const auto kind=node.value("kind").toString(),id=node.value("id").toString();
		if(definitions.contains(id))owner=definitions[id];
		if(owner>=0){
			const auto reference=node.value("referencedDecl").toObject();const QString target=reference.value("id").toString(node.value("referencedMemberDecl").toString());
			if(symbols.contains(target))map.functions[owner].calls.insert(symbols[target]);
			if(globals.contains(target)){map.functions[owner].reads.insert(globals[target]);if(write)map.functions[owner].writes.insert(globals[target]);}
		}
		const auto children=node.value("inner").toArray();
		const bool assignment=(kind==QLatin1String("BinaryOperator")&&node.value("opcode")==QLatin1String("="))||kind==QLatin1String("CompoundAssignOperator")|| (kind==QLatin1String("UnaryOperator")&&(node.value("opcode")==QLatin1String("++")||node.value("opcode")==QLatin1String("--")));
		for(int i=0;i<children.size();++i)references(children[i].toObject(),owner,write||(assignment&&i==0));
	};
	references(ast,-1,false);map.compilerBacked=true;
}

CodeMap::Map CodeMap::analyzeCompiler(const QString &root)
{
	Map map;const auto compiler=QStandardPaths::findExecutable(QStringLiteral("clang++"));
	if(compiler.isEmpty()){map.diagnostics<<QStringLiteral("clang++ is not installed");return map;}
	QFile database(QDir(root).filePath(QStringLiteral("compile_commands.json")));
	if(!database.open(QIODevice::ReadOnly)){database.setFileName(QDir(root).filePath(QStringLiteral("build/compile_commands.json")));database.open(QIODevice::ReadOnly);}
		if(!database.isOpen()) {QDirIterator candidates(QDir(root).filePath(QStringLiteral("build")),{QStringLiteral("compile_commands.json")},QDir::Files,QDirIterator::Subdirectories);while(candidates.hasNext()){database.setFileName(candidates.next());if(database.open(QIODevice::ReadOnly))break;}}
	QJsonArray commands=QJsonDocument::fromJson(database.readAll()).array();
	if(commands.isEmpty()){const auto files=QDir(root).entryList({QStringLiteral("*.c"),QStringLiteral("*.cc"),QStringLiteral("*.cpp"),QStringLiteral("*.cxx")},QDir::Files);for(const auto &file:files)commands<<QJsonObject{{"file",QDir(root).filePath(file)},{"directory",root}};}
	QElapsedTimer total;total.start();
	for(const auto &entry:commands){
		if(map.files>=100||total.elapsed()>60000){map.truncated=true;break;}
		const auto item=entry.toObject();const auto dir=item.value("directory").toString(root);const auto file=QFileInfo(QDir(dir).filePath(item.value("file").toString())).absoluteFilePath();
		if(!(file+QLatin1Char('/')).startsWith(QDir(root).absolutePath()+QLatin1Char('/')))continue;
		QStringList original;for(const auto &arg:item.value("arguments").toArray())original<<arg.toString();if(original.isEmpty())original=QProcess::splitCommand(item.value("command").toString());
		QStringList args;for(int i=1;i<original.size();++i){const auto arg=original[i];if(arg==QLatin1String("-I")||arg==QLatin1String("-D")||arg==QLatin1String("-U")||arg==QLatin1String("-isystem")||arg==QLatin1String("-isysroot")||arg==QLatin1String("-include")||arg==QLatin1String("-F")||arg==QLatin1String("-iframework")||arg==QLatin1String("-x")){if(i+1<original.size()){args<<arg<<original[++i];}}else if(arg.startsWith(QLatin1String("-I"))||arg.startsWith(QLatin1String("-D"))||arg.startsWith(QLatin1String("-U"))||arg.startsWith(QLatin1String("-std="))||arg.startsWith(QLatin1String("-F"))||arg.startsWith(QLatin1String("-stdlib=")))args<<arg;}
		args<<QStringLiteral("-Xclang")<<QStringLiteral("-ast-dump=json")<<QStringLiteral("-fsyntax-only")<<file;
		QProcess process;process.setWorkingDirectory(dir);process.start(compiler,args);
		if(!process.waitForStarted(2000)||!process.waitForFinished(10000)){process.kill();process.waitForFinished();map.diagnostics<<file+QStringLiteral(": compiler timeout");continue;}
		const auto bytes=process.readAllStandardOutput();if(bytes.size()>64*1024*1024){map.truncated=true;continue;}
		QJsonParseError error;const auto ast=QJsonDocument::fromJson(bytes,&error);
		if(process.exitCode()!=0||error.error!=QJsonParseError::NoError){map.diagnostics<<file+QStringLiteral(": ")+QString::fromUtf8(process.readAllStandardError()).left(500);continue;}
		addClangAst(map,ast.object(),root,file);++map.files;
	}
	QHash<QString,int> byName;for(int i=0;i<map.functions.size();++i){map.functions[i].references=0;byName.insert(map.functions[i].name,i);}
	for(const auto &function:std::as_const(map.functions))for(const auto &call:function.calls)if(byName.contains(call))++map.functions[byName.value(call)].references;
	return map;
}
QSet<QString> CodeMap::impacted(const Map &map,const QString &changed)
{
	QSet<QString> result{changed};bool progress=true;
	while(progress){progress=false;QSet<QString> written;for(const auto &f:map.functions)if(result.contains(f.name))written.unite(f.writes);
		for(const auto &f:map.functions){if(result.contains(f.name))continue;bool affected=false;for(const auto &call:f.calls)if(result.contains(call)){affected=true;break;}if(!affected)for(const auto &read:f.reads)if(written.contains(read)){affected=true;break;}if(affected){result.insert(f.name);progress=true;}}
	}
	return result;
}
