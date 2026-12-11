// A language server started through an ExecTarget: a stand-in "docker" runs the command here, in a
// folder that is the project under another path, so the URIs the server sees and sends are the
// "remote" ones. Uses the real clangd when it is installed.
#include "lsp/LspClient.h"
#include "remote/ExecTarget.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestLspRemote : public QObject
{
	Q_OBJECT
private slots:
	void diagnosticsComeBackWithLocalPaths()
	{
		if (QStandardPaths::findExecutable(QStringLiteral("clangd")).isEmpty()) QSKIP("clangd is not installed");
		QTemporaryDir temp;
		const QString base = QDir(temp.path()).canonicalPath();
		const QString local = base + QStringLiteral("/local project");
		const QString remote = base + QStringLiteral("/workspaces/app");
		QVERIFY(QDir().mkpath(local));
		QVERIFY(QDir().mkpath(base + QStringLiteral("/workspaces")));
		QVERIFY(QFile::link(local, remote)); // the same files under the container's path
		const QString source = local + QStringLiteral("/main.cpp");
		const QByteArray text = "int main() { return missing; }\n";
		QFile f(source);
		QVERIFY(f.open(QIODevice::WriteOnly) && f.write(text) == text.size());
		f.close();

		// docker exec -i [options] -w DIR NAME sh -lc CMD  →  cd DIR && sh -lc CMD
		const QString docker = base + QStringLiteral("/docker");
		QFile script(docker);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("#!/bin/sh\nshift\nwhile [ \"$1\" != \"-w\" ]; do shift; done\ncd \"$2\" || exit 1\nshift 3\nexec \"$@\"\n");
		script.close();
		script.setPermissions(script.permissions() | QFileDevice::ExeOwner);

		ExecTarget::Target t;
		t.kind = ExecTarget::Target::Container;
		t.localRoot = local;
		t.remoteRoot = remote;
		t.program = docker;
		t.container = QStringLiteral("test");
		QString program;
		QStringList args;
		t.command(QStringLiteral("exec clangd"), local, false, &program, &args);

		LspClient client(QStringLiteral("clangd"), program, args, local);
		client.setTarget(t);
		QSignalSpy ready(&client, &LspClient::ready);
		QSignalSpy diagnostics(&client, &LspClient::diagnosticsPublished);
		client.start();
		QVERIFY(ready.wait(20000));
		client.openDocument(source, QStringLiteral("cpp"), QString::fromUtf8(text));
		bool found = false;
		for (int i = 0; i < 20 && !found; ++i) {
			if (diagnostics.isEmpty() && !diagnostics.wait(2000)) continue;
			for (const auto &call : std::as_const(diagnostics)) {
				const auto list = call.at(1).value<QList<LspDiagnostic>>();
				// The server only knows /…/workspaces/app/main.cpp; the client must get the local path back.
				if (call.at(0).toString() == source && !list.isEmpty()) found = true;
				QVERIFY2(!call.at(0).toString().contains(QStringLiteral("workspaces")), qPrintable(call.at(0).toString()));
			}
			diagnostics.clear();
		}
		QVERIFY(found);
		client.shutdown();
	}
};

QTEST_GUILESS_MAIN(TestLspRemote)
#include "tst_lspremote.moc"
