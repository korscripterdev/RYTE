#include "reload/HotReload.h"
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
class TestHotReload:public QObject {
	Q_OBJECT
private slots:
	void watchesAndSerializes() {
#ifdef Q_OS_WIN
		QSKIP("The fake executable fixture uses POSIX shebangs");
#endif
		if(QStandardPaths::findExecutable("python3").isEmpty())QSKIP("python3 is required by the fixture");
		QTemporaryDir root;QVERIFY(QDir().mkpath(root.filePath("bin")));
		auto write=[](const QString &path,const QByteArray &content,bool executable=false){QFile file(path);if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate))return false;if(file.write(content)!=content.size())return false;file.close();if(executable)file.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner|QFile::ReadGroup|QFile::ExeGroup|QFile::ReadOther|QFile::ExeOther);return true;};
		const auto compiler=root.filePath("bin/compiler");
		QVERIFY(write(compiler,"#!/usr/bin/env python3\nimport sys,pathlib\nsrc=pathlib.Path(sys.argv[-3]).read_text()\nif 'FAIL' in src: sys.exit(1)\npathlib.Path(sys.argv[-1]).write_bytes(b'compiled')\n",true));
		QVERIFY(write(root.filePath("bin/lldb"),"#!/usr/bin/env python3\nprint('patch fixture completed')\n",true));
		const auto path=qgetenv("PATH");qputenv("PATH",root.filePath("bin").toUtf8()+':'+path);
		const auto source=root.filePath("program.cpp");QVERIFY(write(source,"one\n"));
		HotReload reload(root.path(),source,compiler,{},0,"fixture");reload.setDebugger(root.filePath("bin/lldb"));QSignalSpy applied(&reload,&HotReload::applied),messages(&reload,&HotReload::output);reload.start();
		QTRY_COMPARE_WITH_TIMEOUT(applied.size(),1,10000);
		QVERIFY(write(source,"two\n"));QTRY_COMPARE_WITH_TIMEOUT(applied.size(),2,10000);
		QVERIFY(write(source,"FAIL\n"));QTRY_VERIFY_WITH_TIMEOUT(messages.size()>2,10000);QTest::qWait(700);QCOMPARE(applied.size(),2);
		reload.stop();QVERIFY(write(source,"three\n"));QTest::qWait(700);QCOMPARE(applied.size(),2);qputenv("PATH",path);
	}
};
QTEST_GUILESS_MAIN(TestHotReload)
#include "tst_hotreload.moc"
