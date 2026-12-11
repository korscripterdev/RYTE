#include "docker/Docker.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

// A stand-in docker CLI: prints canned `--format '{{json .}}'` lines and logs its arguments.
static const char *kFakeDocker = R"SH(#!/bin/sh
echo "$*" >> "$(dirname "$0")/calls.txt"
case "$1" in
ps) printf '%s\n' '{"ID":"1111aaaa","Image":"postgres:16","Labels":"com.docker.compose.project=web,com.docker.compose.service=db","Names":"web-db-1","Ports":"0.0.0.0:5432->5432/tcp","State":"running","Status":"Up 2 hours"}' '{"ID":"3333cccc","Image":"alpine","Labels":"","Names":"scratchpad","Ports":"","State":"exited","Status":"Exited (0) 5 minutes ago"}' ;;
images) printf '%s\n' '{"ID":"sha256:aaaa","Repository":"postgres","Tag":"16","Size":"438MB","CreatedSince":"5 weeks ago"}' '{"ID":"cccc","Repository":"<none>","Tag":"<none>","Size":"12MB","CreatedSince":"5 weeks ago"}' ;;
stop) echo "Error response from daemon: No such container: $2" >&2; exit 1 ;;
esac
)SH";

class TestDocker : public QObject
{
	Q_OBJECT

private slots:
	void parseContainersAndImages()
	{
		const QList<DockerContainer> c = Docker::parseContainers(QStringLiteral(
			"{\"ID\":\"a1\",\"Image\":\"nginx\",\"Labels\":\"x=1,com.docker.compose.project=shop\",\"Names\":\"shop-web-1,alias\",\"Ports\":\"0.0.0.0:80->80/tcp\",\"State\":\"running\",\"Status\":\"Up 3 minutes\"}\n"
			"not json\n"
			"{\"ID\":\"b2\",\"Image\":\"redis\",\"Names\":\"cache\",\"Status\":\"Exited (137) 1 hour ago\"}\n"));
		QCOMPARE(c.size(), 2);
		QCOMPARE(c[0].name, QStringLiteral("shop-web-1"));
		QCOMPARE(c[0].project, QStringLiteral("shop"));
		QVERIFY(c[0].running());
		QCOMPARE(c[1].state, QStringLiteral("exited")); // no State field: read from Status
		QVERIFY(c[1].project.isEmpty());
		const QList<DockerImage> i = Docker::parseImages(QStringLiteral(
			"{\"ID\":\"sha256:1\",\"Repository\":\"postgres\",\"Tag\":\"16\"}\n{\"ID\":\"sha256:2\",\"Repository\":\"<none>\",\"Tag\":\"<none>\"}\n"));
		QCOMPARE(i[0].reference(), QStringLiteral("postgres:16"));
		QCOMPARE(i[1].reference(), QStringLiteral("sha256:2"));
	}

	void composeFile()
	{
		QTemporaryDir dir;
		QVERIFY(Docker::composeFile(dir.path()).isEmpty());
		QFile f(dir.filePath("docker-compose.yml"));
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.close();
		QCOMPARE(Docker::composeFile(dir.path()), dir.filePath("docker-compose.yml"));
	}

	void runsTheCli()
	{
#ifdef Q_OS_WIN
		QSKIP("the stand-in docker is a shell script");
#endif
		QTemporaryDir dir;
		QFile script(dir.filePath("docker"));
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write(kFakeDocker);
		script.close();
		script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
		Docker docker;
		docker.setTool(script.fileName());
		QList<DockerContainer> containers;
		bool done = false;
		docker.containers([&](const QList<DockerContainer> &list, const QString &error) {
			QVERIFY(error.isEmpty());
			containers = list;
			done = true;
		});
		QTRY_VERIFY(done);
		QCOMPARE(containers.size(), 2);
		QCOMPARE(containers[1].name, QStringLiteral("scratchpad"));
		done = false;
		QList<DockerImage> images;
		docker.images([&](const QList<DockerImage> &list, const QString &) {
			images = list;
			done = true;
		});
		QTRY_VERIFY(done);
		QCOMPARE(images.size(), 2);
		done = false;
		int code = 0;
		QString err;
		docker.run({ "stop", "gone" }, [&](int c, const QString &, const QString &e) {
			code = c;
			err = e;
			done = true;
		});
		QTRY_VERIFY(done);
		QCOMPARE(code, 1);
		QVERIFY(err.contains("No such container: gone"));
		QFile calls(dir.filePath("calls.txt"));
		QVERIFY(calls.open(QIODevice::ReadOnly));
		QCOMPARE(QString::fromUtf8(calls.readAll()), QStringLiteral("ps -a --no-trunc --format {{json .}}\nimages --format {{json .}}\nstop gone\n"));

		Docker missing;
		missing.setTool({});
		done = false;
		missing.run({ "ps" }, [&](int c, const QString &, const QString &e) {
			code = c;
			err = e;
			done = true;
		});
		QVERIFY(done); // reported at once
		QCOMPARE(code, -1);
		QVERIFY(!err.isEmpty());
	}
};

QTEST_GUILESS_MAIN(TestDocker)
#include "tst_docker.moc"
