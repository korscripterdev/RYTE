#include "studio/game/LogicGraph.h"
#include "codemap/CodeMap.h"
#include "profiler/GpuProfile.h"
#include "sbom/Sbom.h"
#include "ports/Ports.h"
#include "http/ApiSpec.h"
#include <QJsonArray>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTest>
class TestAdvanced:public QObject {
	Q_OBJECT
private slots:
	void graphs(){QJsonObject event{{"id","e"},{"type","event"},{"when","start"},{"next","a"}},action{{"id","a"},{"type","action"},{"do",QJsonObject{{"action","setVar"}}}};QJsonObject graph{{"nodes",QJsonArray{event,action}}};QVERIFY(GameLogic::validate(graph).isEmpty());action["next"]="a";graph["nodes"]=QJsonArray{event,action};QCOMPARE(GameLogic::validate(graph),QString("cycle"));event["next"]="missing";action.remove("next");graph["nodes"]=QJsonArray{event,action};QCOMPARE(GameLogic::validate(graph),QString("invalid-target"));}
	void compiler(){if(QStandardPaths::findExecutable("clang++").isEmpty())QSKIP("clang++ missing");QTemporaryDir dir;QFile file(dir.filePath("program.cpp"));QVERIFY(file.open(QIODevice::WriteOnly));file.write("namespace app { int shared; int write(){ shared=42; return shared; } int read(){return shared;} int caller(){return write();} }\n");file.close();const auto map=CodeMap::analyzeCompiler(dir.path());QVERIFY2(map.compilerBacked,qPrintable(map.diagnostics.join('\n')));QCOMPARE(map.functions.size(),3);QString writer,caller,reader;for(const auto &f:map.functions){if(f.displayName=="app::write")writer=f.name;if(f.displayName=="app::caller")caller=f.name;if(f.displayName=="app::read")reader=f.name;}QVERIFY(!writer.isEmpty()&&!caller.isEmpty()&&!reader.isEmpty());const auto affected=CodeMap::impacted(map,writer);QVERIFY(affected.contains(caller));QVERIFY(affected.contains(reader));}
	void gpu(){const auto report=GpuProfile::parse("File,Line,Metric,Value,Unit\nkernel.cu,12,Stalls,42,samples\nkernel.cu,13,Time,3.5,ns\nkernel.cu,14,Invalid,nan,ns\n");QVERIFY(report.error.isEmpty());QCOMPARE(report.lines.size(),2);QCOMPARE(report.lines[0].unit,QString("samples"));QCOMPARE(report.lines[1].value,3.5);QVERIFY(!GpuProfile::parse("Value\n5\n").error.isEmpty());}
	void nuget(){const auto packages=Sbom::fromCsproj("<Project><ItemGroup><PackageReference Include=\"Example.Core\" Version=\"1.2.3\"/><PackageReference Include=\"Other\"><Version>2.0</Version></PackageReference></ItemGroup></Project>");QCOMPARE(packages.size(),2);QCOMPARE(packages[1].version,QString("2.0"));auto p=packages[0];p.latest="3.0.0";p.manifest="project.csproj";QCOMPARE(Sbom::updateCommand(p).first(),QString("dotnet"));p.name="--bad";QVERIFY(Sbom::updateCommand(p).isEmpty());}
	void environmentPorts(){const QString before="PORT=3000 # server\nexport WEB_PORT='3000'\nREPORT_ID=3000\nURL=http://localhost:3000\n";const auto after=Ports::replaceEnvPort(before,3000,4000);QVERIFY(after.contains("PORT=4000 # server"));QVERIFY(after.contains("WEB_PORT='4000'"));QVERIFY(after.contains("REPORT_ID=3000"));QVERIFY(after.contains("localhost:3000"));QCOMPARE(Ports::replaceEnvPort(before,3000,99999),before);}
	void schema(){const QJsonObject schema{{"type","object"},{"properties",QJsonObject{{"id",QJsonObject{{"type","integer"},{"example",7}}},{"name",QJsonObject{{"type","string"},{"default","Ada"}}}}}};const auto mock=ApiSpec::example(schema,schema).toObject();QCOMPARE(mock.value("id").toInt(),7);QCOMPARE(mock.value("name").toString(),QString("Ada"));}
};
QTEST_GUILESS_MAIN(TestAdvanced)
#include "tst_advanced.moc"
