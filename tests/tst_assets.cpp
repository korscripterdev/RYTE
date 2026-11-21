#include "project/AssetCheck.h"
#include "reverse/CompilerOutput.h"
#include "studio/PixelDoc.h"
#include "studio/PixelOps.h"
#include "studio/UiDocument.h"
#include "web/ShaderSource.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QStandardPaths>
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
	void pixelLayersAndFrames()
	{
		PixelDoc::Document d = PixelDoc::make(4, 3);
		d.frames[0][0].setPixel(0, 0, qRgb(255, 0, 0));
		QVERIFY(PixelDoc::addLayer(d, 0, QStringLiteral("Top")));
		d.frames[0][1].setPixel(0, 0, qRgb(0, 0, 255)); // covers the red pixel
		QCOMPARE(PixelDoc::composite(d, 0).pixel(0, 0), qRgb(0, 0, 255));
		d.layers[1].visible = false;
		QCOMPARE(PixelDoc::composite(d, 0).pixel(0, 0), qRgb(255, 0, 0));
		QVERIFY(PixelDoc::moveLayer(d, 1, 0));
		QCOMPARE(d.layers.at(0).name, QStringLiteral("Top"));
		QVERIFY(!PixelDoc::moveLayer(d, 0, 5));

		// Frames copy every layer; the sprite sheet puts them side by side.
		QVERIFY(PixelDoc::addFrame(d, 0, true));
		QVERIFY(PixelDoc::addFrame(d, 1, false));
		QCOMPARE(d.frames.size(), 3);
		QCOMPARE(d.frames.at(1).size(), 2);
		QCOMPARE(d.frames.at(2).at(1).pixel(0, 0), qRgba(0, 0, 0, 0));
		const QImage sheet = PixelDoc::spriteSheet(d);
		QCOMPARE(sheet.size(), QSize(12, 3));
		QCOMPARE(sheet.pixel(4, 0), qRgb(255, 0, 0));
		QVERIFY(PixelDoc::removeFrame(d, 2));
		QVERIFY(PixelDoc::removeLayer(d, 0));
		QVERIFY(!PixelDoc::removeLayer(d, 0)); // never the last one
		QVERIFY(PixelDoc::addLayer(d, 0, QStringLiteral("Again")));

		// .rypix round trip.
		d.fps = 12;
		PixelDoc::Document back;
		QString error;
		QVERIFY2(PixelDoc::fromJson(PixelDoc::toJson(d), &back, &error), qPrintable(error));
		QVERIFY(back == d);

		// Hostile files: a budget-breaking claim, a layer count mismatch, a PNG of the wrong size.
		QJsonObject o = QJsonDocument::fromJson(PixelDoc::toJson(d)).object();
		QJsonObject huge = o;
		huge[QStringLiteral("width")] = 4096;
		huge[QStringLiteral("height")] = 4096;
		QJsonArray manyFrames;
		for (int i = 0; i < 8; ++i) {
			manyFrames.append(o.value(QStringLiteral("frames")).toArray().at(0));
		}
		huge[QStringLiteral("frames")] = manyFrames;
		QVERIFY(!PixelDoc::fromJson(QJsonDocument(huge).toJson(), &back, &error));
		QJsonObject mismatch = o;
		mismatch[QStringLiteral("layers")] = QJsonArray { QJsonObject { { QStringLiteral("name"), QStringLiteral("only") } } };
		QVERIFY(!PixelDoc::fromJson(QJsonDocument(mismatch).toJson(), &back, &error));
		QJsonObject wrongSize = o;
		wrongSize[QStringLiteral("width")] = 5;
		QVERIFY(!PixelDoc::fromJson(QJsonDocument(wrongSize).toJson(), &back, &error));
		QJsonObject newer = o;
		newer[QStringLiteral("formatVersion")] = 2;
		QVERIFY(!PixelDoc::fromJson(QJsonDocument(newer).toJson(), &back, &error));
		QVERIFY(!PixelDoc::fitsBudget(4096, 4096, 64, 256));
	}

	void uiLayoutAndExport()
	{
		UiDocument::Document d;
		d.width = 800;
		d.height = 600;
		UiDocument::Element a = UiDocument::make(UiDocument::Kind::Button, { 10, 10 }, 1);
		UiDocument::Element b = UiDocument::make(UiDocument::Kind::Box, { 300, 100 }, 2);
		UiDocument::Element c = UiDocument::make(UiDocument::Kind::Text, { 600, 40 }, 3);
		a.geometry.setSize({ 100, 40 });
		b.geometry.setSize({ 100, 40 });
		c.geometry.setSize({ 100, 40 });
		d.elements << a << b << c;
		const QStringList all { a.id, b.id, c.id };

		UiDocument::align(d, all, UiDocument::Align::Top);
		QCOMPARE(d.elements.at(1).geometry.top(), 10.0);
		UiDocument::align(d, { a.id }, UiDocument::Align::HCenter); // one element: the screen
		QCOMPARE(d.elements.at(0).geometry.center().x(), 400.0);
		d.elements[0].geometry.moveLeft(0);
		QVERIFY(UiDocument::distribute(d, all, true));
		QCOMPARE(d.elements.at(1).geometry.left(), 300.0); // 0 … 700: gaps of 200
		QVERIFY(!UiDocument::distribute(d, { a.id, b.id }, true));
		UiDocument::arrange(d, all, UiDocument::Arrange::Column, 8);
		QCOMPARE(d.elements.at(1).geometry.topLeft(), QPointF(0, 58));
		QCOMPARE(d.elements.at(2).geometry.topLeft(), QPointF(0, 106));
		UiDocument::arrange(d, all, UiDocument::Arrange::Grid, 10, 2);
		QCOMPARE(d.elements.at(1).geometry.topLeft(), QPointF(110, 10));
		QCOMPARE(d.elements.at(2).geometry.topLeft(), QPointF(0, 60));

		// Anchors: right keeps its margin, stretch grows, center stays centred.
		d.elements[0].geometry = QRectF(690, 10, 100, 40);
		d.elements[0].anchorX = QStringLiteral("right");
		d.elements[1].geometry = QRectF(10, 100, 780, 40);
		d.elements[1].anchorX = QStringLiteral("stretch");
		d.elements[2].geometry = QRectF(350, 280, 100, 40);
		d.elements[2].anchorX = QStringLiteral("center");
		d.elements[2].anchorY = QStringLiteral("bottom");
		UiDocument::resizeScreen(d, 1000, 700);
		QCOMPARE(d.elements.at(0).geometry.left(), 890.0);
		QCOMPARE(d.elements.at(1).geometry.width(), 980.0);
		QCOMPARE(d.elements.at(2).geometry.center().x(), 500.0);
		QCOMPARE(d.elements.at(2).geometry.top(), 380.0);
		UiDocument::Document back;
		QString error;
		QVERIFY(UiDocument::fromJson(UiDocument::toJson(d), &back, &error));
		QCOMPARE(back.elements.at(1).anchorX, QStringLiteral("stretch"));
		QCOMPARE(back.elements.at(2).anchorY, QStringLiteral("bottom"));

		const QString html = UiDocument::toHtml(d);
		QVERIFY(html.contains(QStringLiteral("right:10px;width:100px")));
		QVERIFY(html.contains(QStringLiteral("left:10px;right:10px")));
		QVERIFY(html.contains(QStringLiteral("height:100vh")));

		d.elements[1].name = QStringLiteral("2 bad \"name\"");
		d.elements[1].gradientTo = QColor(Qt::red);
		d.elements[1].shadowBlur = 12;
		d.elements[0].text = QStringLiteral("Say \"hi\"\n");
		const QString qml = UiDocument::toQml(d);
		QVERIFY(qml.contains(QStringLiteral("anchors.right: parent.right")));
		QVERIFY(qml.contains(QStringLiteral("id: item2_bad_name_2")));
		const QString lint = QStandardPaths::findExecutable(QStringLiteral("qmllint"));
		if (lint.isEmpty()) {
			QSKIP("qmllint is not installed; the QML text was checked only");
		}
		QTemporaryDir dir;
		const QString file = dir.filePath(QStringLiteral("Screen.qml"));
		QFile f(file);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(qml.toUtf8());
		f.close();
		QProcess p;
		p.start(lint, { file });
		QVERIFY(p.waitForFinished(30000));
		QVERIFY2(p.exitCode() == 0, qPrintable(QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError())));
	}

	void pixelPaintAndExport()
	{
		// Brush, flip, rotate, clear, stamp.
		QCOMPARE(PixelOps::brush({ { 5, 5 } }, 3).size(), 9);
		QVERIFY(PixelOps::brush({ { 5, 5 } }, 3).contains(QPoint(4, 4)));
		QImage img = PixelOps::blank(4, 4);
		img.setPixel(0, 0, qRgb(255, 0, 0));
		PixelOps::flip(img, img.rect(), true);
		QCOMPARE(img.pixel(3, 0), qRgb(255, 0, 0));
		QVERIFY(PixelOps::rotate90(img, img.rect()));
		QCOMPARE(img.pixel(3, 3), qRgb(255, 0, 0)); // top-right turns to bottom-right
		QVERIFY(!PixelOps::rotate90(img, QRect(0, 0, 2, 3)));
		PixelOps::clear(img, QRect(2, 2, 10, 10)); // clipped
		QCOMPARE(img.pixel(3, 3), qRgba(0, 0, 0, 0));
		QImage dot = PixelOps::blank(2, 2);
		dot.setPixel(1, 1, qRgb(0, 255, 0));
		img.setPixel(0, 0, qRgb(0, 0, 255));
		PixelOps::stamp(img, dot, QPoint(0, 0));
		QCOMPARE(img.pixel(0, 0), qRgb(0, 0, 255)); // shows through the transparent pixel
		QCOMPARE(img.pixel(1, 1), qRgb(0, 255, 0));

		// Layer opacity and blend modes.
		PixelDoc::Document d = PixelDoc::make(2, 1);
		d.frames[0][0].fill(qRgb(200, 100, 50));
		QVERIFY(PixelDoc::addLayer(d, 0, QStringLiteral("Top")));
		d.frames[0][1].fill(qRgb(128, 128, 128));
		d.layers[1].blend = QStringLiteral("multiply");
		const QRgb multiplied = PixelDoc::composite(d, 0).pixel(0, 0);
		QVERIFY(qAbs(qRed(multiplied) - 100) <= 2 && qAbs(qGreen(multiplied) - 50) <= 2);
		d.layers[1].blend = QStringLiteral("normal");
		d.layers[1].opacity = 0;
		QCOMPARE(PixelDoc::composite(d, 0).pixel(0, 0), qRgb(200, 100, 50));
		d.layers[1].opacity = 40;
		PixelDoc::Document back;
		QString error;
		QVERIFY(PixelDoc::fromJson(PixelDoc::toJson(d), &back, &error));
		QVERIFY(back == d);

		// Canvas size: centred keeps the picture in the middle.
		PixelDoc::Document c = PixelDoc::make(2, 2);
		c.frames[0][0].setPixel(0, 0, qRgb(1, 2, 3));
		QVERIFY(PixelDoc::resizeCanvas(c, 4, 4, true));
		QCOMPARE(c.frames.at(0).at(0).pixel(1, 1), qRgb(1, 2, 3));
		QVERIFY(PixelDoc::resizeCanvas(c, 1, 1, false));
		QCOMPARE(c.width, 1);
		QVERIFY(!PixelDoc::resizeCanvas(c, 5000, 5, false));

		// GIF: frames, colours and transparency read back by Qt's GIF reader.
		if (!QImageReader::supportedImageFormats().contains("gif")) {
			QSKIP("This Qt has no GIF reader");
		}
		PixelDoc::Document anim = PixelDoc::make(70, 60);
		QImage &f0 = anim.frames[0][0];
		for (int y = 0; y < 60; ++y) {
			for (int x = 0; x < 70; ++x) {
				// Many colours and noise: more than 4096 LZW codes, so the table restarts.
				if ((x * 7 + y * 13) % 5 != 0) {
					f0.setPixel(x, y, qRgb((x * 37 + y * 11) % 200, (x * 3) % 250, (y * 17) % 250));
				}
			}
		}
		QVERIFY(PixelDoc::addFrame(anim, 0, false));
		anim.frames[1][0].setPixel(5, 5, qRgb(255, 255, 0));
		bool reduced = true;
		const QByteArray gif = PixelDoc::toGif(anim, &reduced);
		QBuffer buffer;
		buffer.setData(gif);
		QImageReader reader(&buffer, "gif");
		QCOMPARE(reader.imageCount(), 2);
		const QImage r0 = reader.read();
		QVERIFY2(!r0.isNull(), qPrintable(reader.errorString()));
		const QImage expected = PixelDoc::composite(anim, 0);
		int wrong = 0;
		for (int y = 0; y < 60; ++y) {
			for (int x = 0; x < 70; ++x) {
				const QRgb want = expected.pixel(x, y);
				const QRgb got = r0.pixel(x, y);
				if (qAlpha(want) == 0 ? qAlpha(got) != 0 : (reduced ? false : got != want)) {
					++wrong;
				}
			}
		}
		QCOMPARE(wrong, 0);
		const QImage r1 = reader.read();
		QCOMPARE(r1.pixel(5, 5), qRgb(255, 255, 0));
		QCOMPARE(qAlpha(r1.pixel(0, 0)), 0);

		// 200 colours in a scrambled 300×300 picture: exact, through several LZW table restarts.
		PixelDoc::Document exact = PixelDoc::make(300, 300);
		quint32 seed = 12345;
		for (int y = 0; y < 300; ++y) {
			for (int x = 0; x < 300; ++x) {
				seed = seed * 1103515245 + 12345;
				const int k = int((seed >> 16) % 201);
				exact.frames[0][0].setPixel(x, y, k == 200 ? qRgba(0, 0, 0, 0) : qRgb(k, 255 - k, (k * 7) % 256));
			}
		}
		const QByteArray gif2 = PixelDoc::toGif(exact, &reduced);
		QVERIFY(!reduced);
		QBuffer buffer2;
		buffer2.setData(gif2);
		QImageReader reader2(&buffer2, "gif");
		const QImage e0 = reader2.read().convertToFormat(QImage::Format_ARGB32);
		int mismatches = 0;
		for (int y = 0; y < 300; ++y) {
			for (int x = 0; x < 300; ++x) {
				const QRgb want = exact.frames.at(0).at(0).pixel(x, y);
				const QRgb got = e0.pixel(x, y);
				mismatches += qAlpha(want) == 0 ? qAlpha(got) != 0 : got != want;
			}
		}
		QCOMPARE(mismatches, 0);
	}

	void uiChangeSets()
	{
		UiDocument::Document doc;
		doc.elements << UiDocument::make(UiDocument::Kind::Text, { 0, 0 }, 1);
		doc.elements[0].name = QStringLiteral("title");
		QStringList summary;
		QString error;
		// "Add a round button with a blue gradient", as the AI sends it.
		const QJsonObject changes = QJsonDocument::fromJson(
			"{\"add\": [{\"kind\": \"button\", \"text\": \"Start\", \"x\": 100, \"y\": 200, \"radius\": 22, \"background\": \"#3d6df2\","
			" \"gradientTo\": \"#1b3fb0\", \"shadowBlur\": 12}], \"update\": [{\"id\": \"title\", \"text\": \"Welcome\", \"fontSize\": 32}]}").object();
		QVERIFY2(UiDocument::applyChanges(doc, changes, &summary, &error), qPrintable(error));
		QCOMPARE(doc.elements.size(), 2);
		QCOMPARE(doc.elements.at(0).text, QStringLiteral("Welcome"));
		QCOMPARE(doc.elements.at(0).fontSize, 32.0);
		const UiDocument::Element &b = doc.elements.at(1);
		QCOMPARE(b.kind, UiDocument::Kind::Button);
		QCOMPARE(b.radius, 22.0);
		QCOMPARE(b.gradientTo, QColor(QStringLiteral("#1b3fb0")));
		QCOMPARE(b.foreground, QColor(Qt::white)); // the button's own defaults fill the gaps
		QCOMPARE(summary.size(), 2);
		QVERIFY(UiDocument::toHtml(doc).contains(QLatin1String("linear-gradient(180deg")));
		QVERIFY(UiDocument::toHtml(doc).contains(QLatin1String("box-shadow")));

		// All or nothing: one bad part leaves the document as it was.
		const UiDocument::Document before = doc;
		QVERIFY(!UiDocument::applyChanges(doc, QJsonDocument::fromJson(R"({"add": [{"kind": "text"}], "remove": ["nope"]})").object(), &summary, &error));
		QCOMPARE(UiDocument::toJson(doc), UiDocument::toJson(before));
		QVERIFY(!UiDocument::applyChanges(doc, QJsonDocument::fromJson(R"({"add": [{"kind": "rocket"}]})").object(), &summary, &error));
		QVERIFY(!UiDocument::applyChanges(doc, QJsonObject(), &summary, &error));
		QVERIFY(UiDocument::applyChanges(doc, QJsonDocument::fromJson(R"({"remove": ["title"]})").object(), &summary, &error));
		QCOMPARE(doc.elements.size(), 1);
	}
};

QTEST_GUILESS_MAIN(TestAssets)
#include "tst_assets.moc"
