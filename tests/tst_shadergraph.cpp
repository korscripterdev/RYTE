// Node-based shader editor: the graph -> GLSL fragment-shader code generator.
#include "studio/shader/ShaderGraph.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QProcess>

namespace {

QJsonObject node(const QString &id, const QString &type, const QJsonObject &extra = {})
{
	QJsonObject n { { "id", id }, { "type", type } };
	for (auto it = extra.begin(); it != extra.end(); ++it) n.insert(it.key(), it.value());
	return n;
}
QJsonObject link(const QString &from, const QString &to, const QString &toPort)
{
	return QJsonObject { { "from", from }, { "to", to }, { "toPort", toPort } };
}
QJsonObject graph(const QJsonArray &nodes, const QJsonArray &links)
{
	return QJsonObject { { "nodes", nodes }, { "links", links } };
}

} // namespace

class TestShaderGraph : public QObject
{
	Q_OBJECT
private slots:
	void compileGeneratedShader()
	{
		const auto compiler = QStandardPaths::findExecutable(QStringLiteral("glslangValidator"));
		if (compiler.isEmpty()) QSKIP("glslangValidator is not installed");
		const auto result = ShaderGraph::generate(graph({node("a-b","float",{{"v",0.25}}),node("a_b","uv"),node("m","mix"),node("o","output")},
			{link("a-b","m","a"),link("a_b","m","b"),link("m","o","color")}));
		QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
		QTemporaryDir dir;
		QFile vertex(dir.filePath("generated.vert")), fragment(dir.filePath("generated.frag"));
		QVERIFY(vertex.open(QIODevice::WriteOnly)); vertex.write(ShaderGraph::vertexShader().toUtf8()); vertex.close();
		QVERIFY(fragment.open(QIODevice::WriteOnly)); fragment.write(result.frag.toUtf8()); fragment.close();
		QProcess process; process.start(compiler,{"-l",vertex.fileName(),fragment.fileName()});
		QVERIFY(process.waitForFinished(15000));
		QCOMPARE(process.exitStatus(),QProcess::NormalExit);
		QVERIFY2(process.exitCode()==0,process.readAllStandardOutput().constData());
	}
	void malformedLinksAndIds()
	{
		QVERIFY(!ShaderGraph::generate(graph({node("c","color"),node("c","color"),node("o","output")},{})).error.isEmpty());
		QVERIFY(!ShaderGraph::generate(graph({node("","color"),node("o","output")},{})).error.isEmpty());
		const auto nodes = QJsonArray{node("c","color"),node("o","output")};
		QVERIFY(!ShaderGraph::generate(graph(nodes,{link("missing","o","color")})).error.isEmpty());
		QVERIFY(!ShaderGraph::generate(graph(nodes,{link("c","o","wrong")})).error.isEmpty());
		QVERIFY(!ShaderGraph::generate(graph(nodes,{link("c","o","color"),link("c","o","color")})).error.isEmpty());
		QVERIFY(!ShaderGraph::generate(graph({node("c","float",{{"v","not a number"}}),node("o","output")},{link("c","o","color")})).error.isEmpty());
	}
	void uniqueVariablesAndVectorMix()
	{
		const auto result = ShaderGraph::generate(graph({node("a-b","float",{{"v",0.5}}),node("a_b","color"),node("m","mix"),node("o","output")},
			{link("a-b","m","a"),link("a_b","m","b"),link("m","o","color")}));
		QVERIFY2(result.error.isEmpty(),qPrintable(result.error));
		QVERIFY(result.frag.contains("vec4 n_2 = mix(vec4(n_0), n_1"));
		const auto loop = graph({node("a","sin"),node("b","sin"),node("c","color"),node("o","output")},
			{link("a","b","x"),link("b","a","x"),link("c","o","color")});
		QVERIFY(!ShaderGraph::generate(loop).error.isEmpty()); // even a disconnected cycle is invalid GLSL input
		QVERIFY(ShaderGraph::validate(loop,false).isEmpty()); // retain editable, unfinished documents
	}
	void colorToOutput()
	{
		auto g = graph(
			{ node("c", "color", { { "rgba", QJsonArray { 1, 0, 0, 1 } } }), node("o", "output") },
			{ link("c", "o", "color") });
		auto r = ShaderGraph::generate(g);
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QVERIFY(r.frag.contains("vec4(1.0, 0.0, 0.0, 1.0)"));
		QVERIFY(r.frag.contains("gl_FragColor ="));
	}

	void uvCoercedToVec4()
	{
		// vec2 uv feeding a vec4 output must be padded, not left vec2.
		auto g = graph({ node("u", "uv"), node("o", "output") }, { link("u", "o", "color") });
		auto r = ShaderGraph::generate(g);
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QVERIFY(r.frag.contains("vUv"));
		QVERIFY(r.frag.contains("0.0, 1.0")); // vec4(vUv, 0.0, 1.0)
	}

	void animatedMix()
	{
		// mix(red, uv.xyxy, fract(time)) — exercises time, fract, mix, cast-up.
		auto g = graph(
			{ node("t", "time"), node("f", "fract"), node("c", "color", { { "rgba", QJsonArray { 1, 0, 0, 1 } } }),
			  node("u", "uv"), node("m", "mix"), node("o", "output") },
			{ link("t", "f", "x"), link("c", "m", "a"), link("u", "m", "b"), link("f", "m", "t"), link("m", "o", "color") });
		auto r = ShaderGraph::generate(g);
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QVERIFY(r.frag.contains("= iTime;"));  // time node declares a var
		QVERIFY(r.frag.contains("fract("));
		QVERIFY(r.frag.contains("mix("));
	}

	void cycleIsRejected()
	{
		auto g = graph({ node("a", "sin"), node("b", "sin"), node("o", "output") },
			{ link("a", "b", "x"), link("b", "a", "x"), link("b", "o", "color") });
		QVERIFY(!ShaderGraph::generate(g).error.isEmpty());
	}

	void missingOutputIsRejected()
	{
		QVERIFY(!ShaderGraph::generate(graph({ node("c", "color") }, {})).error.isEmpty());
	}

	void unknownTypeIsRejected()
	{
		QVERIFY(!ShaderGraph::generate(graph({ node("x", "bogus"), node("o", "output") }, {})).error.isEmpty());
	}
};

QTEST_MAIN(TestShaderGraph)
#include "tst_shadergraph.moc"
