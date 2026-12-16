// Optional microbenchmark; invocation and workload are documented in docs/CLI-PERFORMANCE.md.
#include "ai/AgentWorkspaceData.h"
#include "ai/AiCli.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>
int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	QElapsedTimer timer;
	AiCli::Cli missing;
	missing.executables = {QStringLiteral("ryte-missing-cli-benchmark")};
	timer.start();
	for (int i = 0; i < 500; ++i)
		AiCli::executable(missing);
	QTextStream(stdout) << "missing_lookup_500_ms=" << timer.nsecsElapsed() / 1e6 << Qt::endl;
	timer.restart();
	for (int i = 0; i < 500; ++i)
		AiCli::executable(*AiCli::find("claude"));
	QTextStream(stdout) << "installed_lookup_500_ms=" << timer.nsecsElapsed() / 1e6 << Qt::endl;
	const QByteArray row = "{\"type\":\"progress\",\"padding\":\"" + QByteArray(512 * 1024, 'x') + "\"}\n";
	timer.restart();
	for (int j = 0; j < 3; ++j) {
		AgentWork::Stream stream;
		for (qsizetype i = 0; i < row.size(); i += 32)
			stream.feed(row.mid(i, 32));
		stream.finish();
	}
	QTextStream(stdout) << "fragmented_512KiB_3_ms=" << timer.nsecsElapsed() / 1e6 << Qt::endl;
}
