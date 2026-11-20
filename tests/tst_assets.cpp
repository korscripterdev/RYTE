#include "project/AssetCheck.h"
#include "reverse/CompilerOutput.h"
#include "studio/PixelOps.h"
#include "studio/UiDocument.h"
#include "web/ShaderSource.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QTest>

// Asset checks and compression; shader translation for the live preview. With RYTE_SHADER_DUMP set
// to a folder, the generated fragment shaders are written there (for glslangValidator -S frag).
class TestAssets : public QObject
{
	Q_OBJECT

	void dump(const QString &name, const QString &shader)
	{
		const QString dir = qEnvironmentVariable("RYTE_SHADER_DUMP");
		if (!dir.isEmpty()) {
			QFile f(QDir(dir).filePath(name + QStringLiteral(".frag")));
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(shader.toUtf8());
		}
	}

private slots:
	void powerOfTwo()
	{
		QVERIFY(AssetCheck::isPowerOfTwo(1) && AssetCheck::isPowerOfTwo(512) && !AssetCheck::isPowerOfTwo(0) && !AssetCheck::isPowerOfTwo(600));
		QCOMPARE(AssetCheck::nearestPowerOfTwo(600), 512);
		QCOMPARE(AssetCheck::nearestPowerOfTwo(800), 1024);
		QCOMPARE(AssetCheck::nearestPowerOfTwo(768), 512); // a tie goes down
		QVERIFY(AssetCheck::looksLikeGameAsset(QString(), QStringLiteral("/p/Art/Textures/rock.png")));
		QVERIFY(!AssetCheck::looksLikeGameAsset(QString(), QStringLiteral("/p/docs/screenshot.png")));
	}

	void checkAndCompress()
	{
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("Textures/big.png"));
		QDir().mkpath(QFileInfo(path).absolutePath());
		// Noise, so the PNG is large: 3000×1000, not a power of two.
		QImage image(3000, 1000, QImage::Format_RGB32);
		quint32 seed = 1;
		for (int y = 0; y < image.height(); ++y) {
			auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
			for (int x = 0; x < image.width(); ++x) {
				seed = seed * 1664525u + 1013904223u;
				line[x] = qRgb(int(seed >> 24), (x * 255) / 3000, (y * 255) / 1000);
			}
		}
		QVERIFY(image.save(path, "PNG", 100));
		AssetCheck::Limits limits;
		const QList<LspDiagnostic> problems = AssetCheck::check(path, limits);
		QCOMPARE(problems.size(), 3); // too big, too wide, not a power of two
		QCOMPARE(problems.first().source, AssetCheck::kSource);
		QCOMPARE(AssetCheck::findAssets({ dir.path() }), QStringList { path });

		QString report;
		QString error;
		const QString backups = dir.filePath(QStringLiteral("backup"));
		QVERIFY2(AssetCheck::compressImage(path, limits, backups, &report, &error), qPrintable(error));
		QCOMPARE(QImageReader(path).size(), QSize(2048, 512)); // scaled into 2048, then to powers of two
		QVERIFY(QFile::exists(QDir(backups).filePath(QStringLiteral("big.png"))));
		QCOMPARE(QImageReader(QDir(backups).filePath(QStringLiteral("big.png"))).size(), QSize(3000, 1000));
		QVERIFY(!report.isEmpty());
	}

	void glsl()
	{
		QString note;
		QString error;
		// WebGL 1 style with its own declarations of what the preview provides.
		const QString webgl1 = ShaderSource::fragmentShader(QStringLiteral(
			"precision mediump float;\nuniform float u_time;\nuniform vec2 u_resolution;\nvarying vec2 vUv;\nuniform sampler2D uTexture;\n"
			"void main() {\n  vec4 t = texture2D(uTexture, vUv);\n  gl_FragColor = vec4(t.rgb * (0.5 + 0.5 * sin(u_time)), 1.0);\n}\n"),
			QStringLiteral("a.frag"), &note, &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QVERIFY(!webgl1.contains(QLatin1String("uniform float u_time")));
		QVERIFY(webgl1.contains(QLatin1String("void ryte_user_main()")));
		dump(QStringLiteral("webgl1"), webgl1);

		const QString shadertoy = ShaderSource::fragmentShader(QStringLiteral(
			"void mainImage(out vec4 fragColor, in vec2 fragCoord) {\n  vec2 uv = fragCoord / iResolution.xy;\n  fragColor = vec4(uv, 0.5 + 0.5 * sin(iTime), 1.0);\n}\n"),
			QStringLiteral("toy.glsl"), &note, &error);
		QVERIFY(error.isEmpty());
		QVERIFY(shadertoy.contains(QLatin1String("mainImage(c, vUv * iResolution.xy)")));
		dump(QStringLiteral("shadertoy"), shadertoy);

		const QString es3 = ShaderSource::fragmentShader(QStringLiteral(
			"#version 300 es\nprecision highp float;\nin vec2 vUv;\nout vec4 color;\nvoid main() { color = vec4(vUv, 0.0, 1.0); }\n"),
			QStringLiteral("b.frag"), &note, &error);
		QVERIFY(es3.contains(QLatin1String("fragColor = color;")));
		dump(QStringLiteral("es3"), es3);

		ShaderSource::fragmentShader(QStringLiteral("float f() { return 1.0; }"), QStringLiteral("c.frag"), &note, &error);
		QVERIFY(!error.isEmpty());
	}

	void hlslAndShaderLab()
	{
		QString note;
		QString error;
		const QString hlsl = ShaderSource::fragmentShader(QStringLiteral(
			"Texture2D tex : register(t0);\nSamplerState samp : register(s0);\n"
			"struct PSInput { float4 position : SV_POSITION; float2 uv : TEXCOORD0; float3 normal : NORMAL; };\n"
			"float4 PSMain(PSInput input) : SV_TARGET {\n"
			"  float3 c = tex.Sample(samp, input.uv).rgb;\n"
			"  float l = saturate(dot(normalize(input.normal), float3(0.5f, 0.8f, 0.6f)));\n"
			"  return float4(lerp(c * 0.2, c, l), 1.0f);\n}\n"),
			QStringLiteral("p.hlsl"), &note, &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QVERIFY(hlsl.contains(QLatin1String("vec4 PSMain(PSInput ryte_input)")));
		QVERIFY(hlsl.contains(QLatin1String("ryte_in0.uv = vUv;")));
		QVERIFY(hlsl.contains(QLatin1String("texture(iChannel0,")));
		dump(QStringLiteral("hlsl"), hlsl);

		const QString lab = ShaderSource::fragmentShader(QStringLiteral(
			"Shader \"Custom/Pulse\" {\n Properties {\n  _MainTex (\"Texture\", 2D) = \"white\" {}\n  _Color (\"Tint\", Color) = (1, 0.5, 0.25, 1)\n"
			"  _Speed (\"Speed\", Range(0, 10)) = 2\n }\n SubShader {\n  Pass {\n   CGPROGRAM\n   #pragma vertex vert\n   #pragma fragment frag\n"
			"   #include \"UnityCG.cginc\"\n   struct appdata { float4 vertex : POSITION; float2 uv : TEXCOORD0; };\n"
			"   struct v2f { float2 uv : TEXCOORD0; float4 vertex : SV_POSITION; };\n   sampler2D _MainTex; float4 _MainTex_ST;\n"
			"   fixed4 _Color;\n   float _Speed;\n"
			"   v2f vert (appdata v) { v2f o; o.vertex = UnityObjectToClipPos(v.vertex); o.uv = TRANSFORM_TEX(v.uv, _MainTex); return o; }\n"
			"   fixed4 frag (v2f i) : SV_Target {\n    fixed4 col = tex2D(_MainTex, i.uv) * _Color;\n"
			"    col.rgb *= 0.75 + 0.25 * sin(_Time.y * _Speed);\n    return col;\n   }\n   ENDCG\n  }\n }\n}\n"),
			QStringLiteral("Pulse.shader"), &note, &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QVERIFY(!lab.contains(QLatin1String("UnityObjectToClipPos"))); // the vertex function is gone
		QVERIFY(lab.contains(QLatin1String("vec4 _Color = vec4(1, 0.5, 0.25, 1);")));
		QVERIFY(lab.contains(QLatin1String("float _Speed = 2.0;")));
		dump(QStringLiteral("shaderlab"), lab);
	}

	void compilerOutput()
	{
		// clang on arm64 macOS, trimmed.
		const QString assembly = QStringLiteral(
			"\t.section\t__TEXT,__text,regular,pure_instructions\n\t.globl\t_square ; -- Begin function square\n\t.p2align\t2\n"
			"_square:                                ; @square\nLfunc_begin0:\n\t.file\t0 \"/tmp\" \"t.c\" md5 0x1\n\t.cfi_startproc\n; %bb.0:\n"
			"\t;DEBUG_VALUE: square:x <- $w0\n\t.loc\t0 3 30 prologue_end ; t.c:3:30\n\tmul\tw0, w0, w0\nLtmp0:\n\t.loc\t0 3 21 is_stmt 0\n\tret\n"
			"Lfunc_end0:\n\t.cfi_endproc\n\t.section\t__DWARF,__debug_loclists,regular,debug\n\t.byte\t4\n");
		const QList<CompilerOutput::AsmLine> lines = CompilerOutput::filterAssembly(assembly, QStringLiteral("/x/t.c"));
		QCOMPARE(lines.size(), 3);
		QVERIFY(lines.at(0).label && lines.at(0).text == QLatin1String("_square:"));
		QCOMPARE(lines.at(1).text, QStringLiteral("    mul w0, w0, w0"));
		QCOMPARE(lines.at(1).sourceLine, 3);
		QCOMPARE(lines.at(2).text, QStringLiteral("    ret"));

		const QString dump = QStringLiteral(
			"\n*** Dumping AST Record Layout\n         0 | struct __NSConstantString_tag\n         0 |   const int * isa\n           | [sizeof=32, align=8]\n"
			"\n*** Dumping AST Record Layout\n         0 | struct Node\n         0 |   char tag\n         4 |   int value\n         8 |   struct Node * next\n"
			"        16 |   short id\n           | [sizeof=24, align=8]\n"
			"\n*** Dumping AST Record Layout\n         0 | struct Outer\n         0 |   struct Node n\n         0 |     char tag\n        24 |   char flags[3]\n"
			"        27:0-3 |   unsigned int bits\n           | [sizeof=32, align=8]\n");
		const QList<CompilerOutput::Record> records = CompilerOutput::parseRecordLayouts(dump);
		QCOMPARE(records.size(), 2); // the compiler's own record is left out
		const CompilerOutput::Record &node = records.first();
		QCOMPARE(node.name, QStringLiteral("Node"));
		QCOMPARE(node.fields.size(), 4);
		QCOMPARE(node.fields.at(2).type, QStringLiteral("struct Node *"));
		QCOMPARE(node.fields.at(2).size, 8);
		QCOMPARE(node.padding(), 24 - (1 + 4 + 8 + 2));
		QCOMPARE(node.packedSize(), 16); // next, value, id, tag
		const CompilerOutput::Record &outer = records.at(1);
		QCOMPARE(outer.fields.size(), 3); // nested fields of n are not direct fields
		QCOMPARE(outer.fields.at(0).size, 24);
		QCOMPARE(outer.fields.at(1).size, 3);
		QVERIFY(outer.fields.at(2).bitfield);
	}
	void pixelOps()
	{
		QImage img = PixelOps::blank(8, 8);
		PixelOps::plot(img, PixelOps::line({ 0, 3 }, { 7, 3 }), qRgb(255, 0, 0), false); // a wall across
		QCOMPARE(PixelOps::floodFill(img, { 0, 0 }, qRgb(0, 0, 255)), 24); // only the top part
		QCOMPARE(img.pixel(0, 5), qRgba(0, 0, 0, 0));
		QCOMPARE(PixelOps::floodFill(img, { 0, 0 }, qRgb(0, 0, 255)), 0); // same colour: nothing
		QCOMPARE(PixelOps::line({ 0, 0 }, { 3, 1 }).size(), 4);
		QCOMPARE(PixelOps::line({ 2, 2 }, { 2, 2 }).size(), 1);
		QImage m = PixelOps::blank(8, 1);
		PixelOps::plot(m, { QPoint(1, 0) }, qRgb(1, 2, 3), true);
		QCOMPARE(m.pixel(6, 0), qRgb(1, 2, 3)); // mirrored
		QCOMPARE(PixelOps::blank(0, 99999).size(), QSize(1, 4096));
	}

	void uiDocument()
	{
		UiDocument::Document doc;
		doc.title = QStringLiteral("Login <screen>");
		doc.elements << UiDocument::make(UiDocument::Kind::Button, { 10, 20 }, 1) << UiDocument::make(UiDocument::Kind::Input, { 10, 80 }, 2);
		doc.elements[0].text = QStringLiteral("Sign <in>");
		doc.elements[0].background = QColor(61, 109, 242, 128);
		QString error;
		UiDocument::Document back;
		QVERIFY2(UiDocument::fromJson(UiDocument::toJson(doc), &back, &error), qPrintable(error));
		QCOMPARE(back.elements.size(), 2);
		QCOMPARE(back.elements.at(0).text, QStringLiteral("Sign <in>"));
		QCOMPARE(back.elements.at(0).background, QColor(61, 109, 242, 128));
		QCOMPARE(back.elements.at(1).kind, UiDocument::Kind::Input);
		QCOMPARE(UiDocument::toJson(back), UiDocument::toJson(doc));

		const QString html = UiDocument::toHtml(doc);
		QVERIFY(html.contains(QLatin1String("<button")) && html.contains(QLatin1String("Sign &lt;in&gt;")) && html.contains(QLatin1String("<input")));
		QVERIFY(!html.contains(QLatin1String("<in>")));

		// Out-of-range values are clamped, unknown kinds skipped, bad files refused.
		QVERIFY(UiDocument::fromJson(R"({"width": 5, "elements": [{"kind": "rocket"}, {"kind": "box", "opacity": 7, "width": -3}]})", &back, &error));
		QCOMPARE(back.width, 64);
		QCOMPARE(back.elements.size(), 1);
		QCOMPARE(back.elements.at(0).opacity, 1.0);
		QCOMPARE(back.elements.at(0).geometry.width(), 1.0);
		QVERIFY(!UiDocument::fromJson("nope", &back, &error));
		QVERIFY(!UiDocument::fromJson(R"({"formatVersion": 9})", &back, &error));
	}
};

QTEST_GUILESS_MAIN(TestAssets)
#include "tst_assets.moc"
