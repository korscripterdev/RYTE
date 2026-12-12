#include "project/AssetCheck.h"
#include "reverse/CompilerOutput.h"
#include "android/Adb.h"
#include "core/Zip.h"
#include "media/audio/Audio.h"
#include "office/cad/Dxf.h"
#include "office/model3d/Mesh.h"
#include "office/viewers/OfficeDoc.h"
#include "studio/flow/Flow.h"
#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelOps.h"
#include "studio/ui/UiDocument.h"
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

namespace {
// A ZIP as Office and Hancom write them: deflated entries (raw DEFLATE cut out of Qt's zlib output).
QByteArray makeZip(const QList<QPair<QString, QByteArray>> &files, bool deflate = true)
{
	QByteArray out;
	QByteArray central;
	const auto u16 = [](QByteArray &b, quint16 v) { b.append(char(v & 0xff)).append(char(v >> 8)); };
	const auto u32 = [](QByteArray &b, quint32 v) {
		for (int i = 0; i < 4; ++i) {
			b.append(char((v >> (8 * i)) & 0xff));
		}
	};
	for (const auto &[name, data] : files) {
		const QByteArray z = qCompress(data, 9);
		const QByteArray body = deflate ? z.mid(6, z.size() - 10) : data;
		const quint32 crc = Zip::crc32(data);
		const quint32 offset = quint32(out.size());
		const QByteArray n = name.toUtf8();
		u32(out, 0x04034b50);
		u16(out, 20);
		u16(out, 0);
		u16(out, deflate ? 8 : 0);
		u16(out, 0);
		u16(out, 0);
		u32(out, crc);
		u32(out, quint32(body.size()));
		u32(out, quint32(data.size()));
		u16(out, quint16(n.size()));
		u16(out, 0);
		out += n + body;
		u32(central, 0x02014b50);
		u16(central, 20);
		u16(central, 20);
		u16(central, 0);
		u16(central, deflate ? 8 : 0);
		u16(central, 0);
		u16(central, 0);
		u32(central, crc);
		u32(central, quint32(body.size()));
		u32(central, quint32(data.size()));
		u16(central, quint16(n.size()));
		u16(central, 0);
		u16(central, 0);
		u16(central, 0);
		u16(central, 0);
		u32(central, 0);
		u32(central, offset);
		central += n;
	}
	const quint32 dirOffset = quint32(out.size());
	out += central;
	u32(out, 0x06054b50);
	u16(out, 0);
	u16(out, 0);
	u16(out, quint16(files.size()));
	u16(out, quint16(files.size()));
	u32(out, quint32(central.size()));
	u32(out, dirOffset);
	u16(out, 0);
	return out;
}

void writeFile(const QString &path, const QByteArray &data)
{
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	f.write(data);
}

// An OLE compound file with its small streams in the mini stream, the way .hwp files keep them.
// streams: FileHeader, then BodyText/Section0.
QByteArray makeCompoundFile(const QList<QPair<QString, QByteArray>> &streams)
{
	const auto put32 = [](QByteArray &b, int at, quint32 v) {
		for (int i = 0; i < 4; ++i) {
			b[at + i] = char((v >> (8 * i)) & 0xff);
		}
	};
	const auto put16 = [](QByteArray &b, int at, quint16 v) {
		b[at] = char(v & 0xff);
		b[at + 1] = char(v >> 8);
	};
	QByteArray mini;
	QList<quint32> miniFat;
	QList<QPair<quint32, quint32>> placed; // first mini sector, size
	for (const auto &s : streams) {
		const quint32 first = quint32(mini.size() / 64);
		QByteArray d = s.second;
		const int sectors = int((d.size() + 63) / 64);
		d.resize(sectors * 64, '\0');
		mini += d;
		for (int i = 0; i < sectors; ++i) {
			miniFat << (i == sectors - 1 ? 0xfffffffeu : first + i + 1);
		}
		placed << qMakePair(first, quint32(s.second.size()));
	}
	// Sectors: 0 FAT, 1 directory, 2 mini FAT, 3… the mini stream.
	const int miniSectors = int((mini.size() + 511) / 512);
	QByteArray file(512 * (4 + miniSectors), '\0');
	file.replace(0, 8, QByteArray::fromHex("d0cf11e0a1b11ae1"));
	put16(file, 0x1a, 0x3e);
	put16(file, 0x1c, 0xfffe);
	put16(file, 0x1e, 9);
	put16(file, 0x20, 6);
	put32(file, 0x2c, 1);
	put32(file, 0x30, 1);
	put32(file, 0x38, 4096);
	put32(file, 0x3c, 2);
	put32(file, 0x40, 1);
	put32(file, 0x44, 0xfffffffe);
	put32(file, 0x4c, 0);
	for (int i = 1; i < 109; ++i) {
		put32(file, 0x4c + i * 4, 0xffffffff);
	}
	const auto sector = [](int id) { return 512 * (id + 1); };
	for (int i = 0; i < 128; ++i) {
		put32(file, sector(0) + i * 4, 0xffffffff);
	}
	put32(file, sector(0), 0xfffffffd);
	put32(file, sector(0) + 4, 0xfffffffe);
	put32(file, sector(0) + 8, 0xfffffffe);
	for (int i = 0; i < miniSectors; ++i) {
		put32(file, sector(0) + (3 + i) * 4, i == miniSectors - 1 ? 0xfffffffe : quint32(4 + i));
	}
	const auto entry = [&](int index, const QString &name, int type, quint32 left, quint32 right, quint32 child, quint32 start, quint32 size) {
		const int at = sector(1) + index * 128;
		for (int i = 0; i < name.size(); ++i) {
			put16(file, at + i * 2, name.at(i).unicode());
		}
		put16(file, at + 0x40, quint16((name.size() + 1) * 2));
		file[at + 0x42] = char(type);
		put32(file, at + 0x44, left);
		put32(file, at + 0x48, right);
		put32(file, at + 0x4c, child);
		put32(file, at + 0x74, start);
		put32(file, at + 0x78, size);
	};
	const quint32 none = 0xffffffff;
	entry(0, QStringLiteral("Root Entry"), 5, none, none, 1, 3, quint32(mini.size()));
	entry(1, QStringLiteral("FileHeader"), 2, none, 2, none, placed.at(0).first, placed.at(0).second);
	entry(2, QStringLiteral("BodyText"), 1, none, none, 3, 0, 0);
	entry(3, QStringLiteral("Section0"), 2, none, none, none, placed.at(1).first, placed.at(1).second);
	for (int i = 0; i < 128; ++i) {
		put32(file, sector(2) + i * 4, i < miniFat.size() ? miniFat.at(i) : 0xffffffff);
	}
	file.replace(sector(3), mini.size(), mini);
	return file;
}

} // namespace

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

	void uiSmartGuidesAndStyle()
	{
		QList<QLineF> guides;
		// 3 px from lining up its left edge with the other box: snaps, one vertical guide
		QPointF shift = UiDocument::smartSnap(QRectF(103, 300, 50, 20), { QRectF(100, 100, 80, 40) }, 6, &guides);
		QCOMPARE(shift, QPointF(-3, 0));
		QCOMPARE(guides.size(), 1);
		QCOMPARE(guides.first(), QLineF(100, 100, 100, 320));
		// centres: a 40-wide box centred on a 400-wide screen
		shift = UiDocument::smartSnap(QRectF(178, 50, 40, 40), { QRectF(0, 0, 400, 300) }, 6, &guides);
		QCOMPARE(shift.x(), 2.0);
		// too far: nothing moves, no lines
		shift = UiDocument::smartSnap(QRectF(120, 200, 10, 10), { QRectF(0, 0, 50, 50) }, 6, &guides);
		QCOMPARE(shift, QPointF(0, 0));
		QVERIFY(guides.isEmpty());

		UiDocument::Document doc;
		UiDocument::Element a = UiDocument::make(UiDocument::Kind::Button, { 10, 10 }, 1);
		UiDocument::Element b = UiDocument::make(UiDocument::Kind::Button, { 10, 80 }, 2);
		a.background = QColor("#ff0000");
		a.radius = 12;
		a.text = QStringLiteral("Keep me");
		b.text = QStringLiteral("Mine");
		doc.elements << a << b;
		const QJsonObject style = UiDocument::elementStyle(a);
		QVERIFY(!style.contains("text") && !style.contains("x") && !style.contains("id"));
		QString error;
		QVERIFY2(UiDocument::pasteStyle(doc, { b.id }, style, &error), qPrintable(error));
		QCOMPARE(doc.elements[1].background, QColor("#ff0000"));
		QCOMPARE(doc.elements[1].radius, 12.0);
		QCOMPARE(doc.elements[1].text, QString("Mine")); // only the looks change
		QCOMPARE(doc.elements[1].geometry.topLeft(), QPointF(10, 80));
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

	void pixelRegionsAndAdjustments()
	{
		QImage img = PixelOps::blank(6, 4);
		img.fill(qRgb(10, 10, 10));
		for (int y = 0; y < 4; ++y) {
			img.setPixel(0, y, qRgb(200, 0, 0)); // a red column on the left
		}
		img.setPixel(5, 0, qRgb(200, 0, 0));
		// Magic wand: contiguous takes the column only; not contiguous also the far pixel.
		QVERIFY((PixelOps::colorRegion(img, { 0, 0 }, 0, true) ^ QRegion(0, 0, 1, 4)).isEmpty());
		QVERIFY(PixelOps::colorRegion(img, { 0, 0 }, 0, false).contains(QPoint(5, 0)));
		QVERIFY(PixelOps::colorRegion(img, { 1, 1 }, 5, true).contains(QPoint(4, 3)));
		QVERIFY(PixelOps::colorRegion(img, { 99, 0 }, 5, true).isEmpty());

		// A non-rectangular region: only its pixels change.
		const QRegion lShape = QRegion(0, 0, 1, 4) + QRegion(0, 3, 3, 1);
		QImage copy = img;
		PixelOps::invert(copy, lShape);
		QCOMPARE(copy.pixel(0, 0), qRgb(55, 255, 255));
		QCOMPARE(copy.pixel(2, 3), qRgb(245, 245, 245));
		QCOMPARE(copy.pixel(2, 2), qRgb(10, 10, 10));
		QCOMPARE(PixelOps::extract(img, lShape).size(), QSize(3, 4));
		QCOMPARE(qAlpha(PixelOps::extract(img, lShape).pixel(2, 0)), 0);

		// Rotating a 1×4 column makes a 4×1 row centred where it was.
		copy = PixelOps::blank(4, 4);
		for (int y = 0; y < 4; ++y) {
			copy.setPixel(1, y, qRgb(1, 2, 3));
		}
		PixelOps::rotate90(copy, QRegion(1, 0, 1, 4));
		QCOMPARE(qAlpha(copy.pixel(1, 0)), 0);
		int row = 0;
		for (int x = 0; x < 4; ++x) {
			row += copy.pixel(x, 1) == qRgb(1, 2, 3);
		}
		QCOMPARE(row, 4);

		// Scale ×2 without smoothing keeps the colours exact.
		copy = PixelOps::blank(8, 8);
		copy.setPixel(3, 3, qRgb(9, 9, 9));
		copy.setPixel(4, 4, qRgb(9, 9, 9));
		const QRect landed = PixelOps::transform(copy, QRegion(3, 3, 2, 2), 2.0, 0, false);
		QCOMPARE(landed.size(), QSize(4, 4));
		int nine = 0;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) {
				nine += copy.pixel(x, y) == qRgb(9, 9, 9);
			}
		}
		QCOMPARE(nine, 8);

		// Adjustments.
		QImage gray = PixelOps::blank(1, 1);
		gray.setPixel(0, 0, qRgb(200, 100, 50));
		PixelOps::grayscale(gray, gray.rect());
		QCOMPARE(qRed(gray.pixel(0, 0)), qGreen(gray.pixel(0, 0)));
		QImage bright = PixelOps::blank(1, 1);
		bright.setPixel(0, 0, qRgb(100, 100, 100));
		PixelOps::adjust(bright, bright.rect(), 20, 0, 0);
		QCOMPARE(qRed(bright.pixel(0, 0)), 151);
		QImage spot = PixelOps::blank(5, 5);
		spot.fill(qRgb(0, 0, 0));
		spot.setPixel(2, 2, qRgb(250, 250, 250));
		PixelOps::blur(spot, spot.rect(), 1);
		QCOMPARE(qRed(spot.pixel(2, 2)), 250 / 9);
		QCOMPARE(qRed(spot.pixel(1, 1)), 250 / 9);

		// Soft brush: full colour in the middle, fading towards the edge, nothing far away.
		QImage canvas = PixelOps::blank(20, 20);
		PixelOps::softLine(canvas, { 10, 10 }, { 10, 10 }, 8, QColor(255, 0, 0), 0.5);
		QVERIFY(qAlpha(canvas.pixel(10, 10)) > 200);
		QVERIFY(qAlpha(canvas.pixel(13, 10)) < qAlpha(canvas.pixel(10, 10)));
		QCOMPARE(qAlpha(canvas.pixel(0, 0)), 0);

		// Palettes.
		QString error;
		QCOMPARE(PixelDoc::parsePalette("GIMP Palette\nName: Test\nColumns: 4\n#\n255   0   0\tRed\n  0 255   0 Green\n", &error),
			(QList<QColor> { QColor(255, 0, 0), QColor(0, 255, 0) }));
		QCOMPARE(PixelDoc::parsePalette("JASC-PAL\n0100\n2\n0 0 255\n10 20 30\n", &error), (QList<QColor> { QColor(0, 0, 255), QColor(10, 20, 30) }));
		QCOMPARE(PixelDoc::parsePalette("ff0000\n#00FF00\n", &error), (QList<QColor> { QColor(255, 0, 0), QColor(0, 255, 0) }));
		QVERIFY(PixelDoc::parsePalette("hello", &error).isEmpty());

		// GIF in: frames and speed come back.
		PixelDoc::Document anim = PixelDoc::make(6, 5);
		anim.frames[0][0].setPixel(1, 1, qRgb(255, 0, 0));
		QVERIFY(PixelDoc::addFrame(anim, 0, false));
		anim.frames[1][0].setPixel(2, 2, qRgb(0, 0, 255));
		anim.fps = 10;
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("a.gif"));
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(PixelDoc::toGif(anim));
		f.close();
		PixelDoc::Document back;
		QVERIFY2(PixelDoc::fromAnimation(path, &back, &error), qPrintable(error));
		QCOMPARE(back.frames.size(), 2);
		QCOMPARE(back.fps, 10);
		QCOMPARE(back.frames.at(1).at(0).pixel(2, 2), qRgb(0, 0, 255));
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
		PixelOps::rotate90(img, img.rect());
		QCOMPARE(img.pixel(3, 3), qRgb(255, 0, 0)); // top-right turns to bottom-right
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
		QVERIFY(PixelDoc::resizeCanvas(c, 5000, 5, false)); // photo sizes fit
		QVERIFY(!PixelDoc::resizeCanvas(c, PixelDoc::kMaxSide + 1, 5, false));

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

	void uiContainersAndScreens()
	{
		UiDocument::Document d;
		UiDocument::Element a = UiDocument::make(UiDocument::Kind::Button, { 50, 50 }, 1);
		UiDocument::Element b = UiDocument::make(UiDocument::Kind::Button, { 300, 200 }, 2);
		UiDocument::Element c = UiDocument::make(UiDocument::Kind::Text, { 10, 400 }, 3);
		a.geometry.setSize({ 100, 40 });
		b.geometry.setSize({ 100, 40 });
		c.geometry.setSize({ 100, 40 });
		d.elements << a << b << c;
		const QString box = UiDocument::groupIntoContainer(d, { a.id, b.id }, QStringLiteral("row"));
		QVERIFY(!box.isEmpty());
		QCOMPARE(d.elements.first().id, box); // behind its children
		const UiDocument::Element container = d.elements.first();
		// Row: padding 12 from the box's corner, gap 8.
		QCOMPARE(d.elements.at(1).geometry.topLeft(), container.geometry.topLeft() + QPointF(12, 12));
		QCOMPARE(d.elements.at(2).geometry.topLeft(), container.geometry.topLeft() + QPointF(12 + 100 + 8, 12));

		// Moving the container carries its children; the outside element stays.
		UiDocument::moveBy(d, { box }, QPointF(100, 0));
		UiDocument::layoutContainers(d);
		QCOMPARE(d.elements.at(1).geometry.left(), container.geometry.left() + 112);
		QCOMPARE(d.elements.at(3).geometry.topLeft(), QPointF(10, 400));

		// Column and wrap.
		d.elements[0].layout = QStringLiteral("column");
		UiDocument::layoutContainers(d);
		QCOMPARE(d.elements.at(2).geometry.top(), d.elements.at(1).geometry.bottom() + 8);
		d.elements[0].layout = QStringLiteral("wrap");
		d.elements[0].geometry.setWidth(150); // room for one per line
		UiDocument::layoutContainers(d);
		QCOMPARE(d.elements.at(2).geometry.left(), d.elements.at(1).geometry.left());
		QCOMPARE(d.elements.at(2).geometry.top(), d.elements.at(1).geometry.bottom() + 8);

		// Nested: a container inside a container moves its own children too.
		const QString outer = UiDocument::groupIntoContainer(d, { box, c.id }, QStringLiteral("column"));
		QCOMPARE(UiDocument::descendants(d, outer).size(), 4);
		// A loop or a missing parent is dropped instead of hanging.
		d.elements[0].parentId = d.elements.at(1).id;
		UiDocument::layoutContainers(d);
		for (const UiDocument::Element &e : std::as_const(d.elements)) {
			QVERIFY(e.parentId != e.id);
		}

		// Links: JSON keeps only a screen name; HTML, React and QML navigate.
		UiDocument::Document s;
		UiDocument::Element go = UiDocument::make(UiDocument::Kind::Button, { 10, 10 }, 1);
		go.link = QStringLiteral("settings");
		go.text = QStringLiteral("Open <settings>");
		s.elements << go;
		UiDocument::Document back;
		QString error;
		QVERIFY(UiDocument::fromJson(UiDocument::toJson(s), &back, &error));
		QCOMPARE(back.elements.first().link, QStringLiteral("settings"));
		QJsonObject evil = UiDocument::elementToJson(go);
		evil[QStringLiteral("link")] = QStringLiteral("../../etc/passwd");
		UiDocument::Element parsed;
		QVERIFY(UiDocument::elementFromJson(evil, &parsed));
		QVERIFY(parsed.link.isEmpty());
		QVERIFY(UiDocument::toHtml(s).contains(QStringLiteral("location.href='settings.html'")));
		const QString jsx = UiDocument::toReact(s, QStringLiteral("main screen"));
		QVERIFY(jsx.contains(QStringLiteral("export default function Mainscreen(")));
		QVERIFY(jsx.contains(QStringLiteral("onClick: () => onNavigate(\"settings\")")));
		QVERIFY(jsx.contains(QStringLiteral("\\u003csettings>"))); // text never becomes markup
		// Run it for real: Node with a stand-in "react" module that records createElement calls.
		const QString node = QStandardPaths::findExecutable(QStringLiteral("node"), { QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin"), QStringLiteral("/usr/bin") });
		if (!node.isEmpty()) {
			QTemporaryDir dir;
			QDir().mkpath(dir.filePath(QStringLiteral("node_modules/react")));
			const auto put = [&](const QString &name, const QByteArray &data) {
				QFile f(dir.filePath(name));
				QVERIFY(f.open(QIODevice::WriteOnly));
				f.write(data);
			};
			put(QStringLiteral("node_modules/react/package.json"), "{\"name\":\"react\",\"type\":\"module\",\"main\":\"index.js\"}");
			put(QStringLiteral("node_modules/react/index.js"), "export default { createElement: (type, props, ...children) => ({ type, props, children }) };\n");
			put(QStringLiteral("package.json"), "{\"type\":\"module\"}");
			put(QStringLiteral("Screen.js"), jsx.toUtf8());
			put(QStringLiteral("run.js"), "import Screen from './Screen.js';\n"
										  "let went = null;\n"
										  "const tree = Screen({ onNavigate: (s) => { went = s; } });\n"
										  "const button = tree.children[0];\n"
										  "button.props.onClick();\n"
										  "console.log(JSON.stringify({ root: tree.type, kind: button.type, text: button.children[0], left: button.props.style.left, went }));\n");
			QProcess p;
			p.setWorkingDirectory(dir.path());
			p.start(node, { QStringLiteral("run.js") });
			QVERIFY(p.waitForFinished(30000));
			QVERIFY2(p.exitCode() == 0, p.readAllStandardError().constData());
			const QJsonObject out = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
			QCOMPARE(out.value(QStringLiteral("root")).toString(), QStringLiteral("div"));
			QCOMPARE(out.value(QStringLiteral("kind")).toString(), QStringLiteral("button"));
			QCOMPARE(out.value(QStringLiteral("text")).toString(), QStringLiteral("Open <settings>"));
			QCOMPARE(out.value(QStringLiteral("left")).toString(), QStringLiteral("10px"));
			QCOMPARE(out.value(QStringLiteral("went")).toString(), QStringLiteral("settings"));
		}
		QVERIFY(UiDocument::toQml(s).contains(QStringLiteral("onClicked: root.navigate(\"settings\")")));
	}

	void flowExpressions()
	{
		QString e;
		const QVariantMap vars { { QStringLiteral("x"), QVariant(qlonglong(7)) }, { QStringLiteral("name"), QStringLiteral("Ana") } };
		const auto ev = [&](const char *src) { return Flow::display(Flow::evaluate(QString::fromUtf8(src), vars, &e)); };
		QCOMPARE(ev("1 + 2 * 3"), QStringLiteral("7"));
		QCOMPARE(ev("7 / 2"), QStringLiteral("3.5"));
		QCOMPARE(ev("6 / 2"), QStringLiteral("3.0"));
		QCOMPARE(ev("-7 // 2"), QStringLiteral("-4"));
		QCOMPARE(ev("-7 % 2"), QStringLiteral("1"));
		QCOMPARE(ev("0.1 + 0.2"), QStringLiteral("0.30000000000000004"));
		QCOMPARE(ev("'hi ' + name"), QStringLiteral("hi Ana"));
		QCOMPARE(ev("str(x) + '!'"), QStringLiteral("7!"));
		QCOMPARE(ev("x > 5 and x < 10"), QStringLiteral("True"));
		QCOMPARE(ev("not x == 7 or len(name)"), QStringLiteral("3"));
		QCOMPARE(ev("round(2.5)"), QStringLiteral("2"));
		QCOMPARE(ev("max(1, x, 3)"), QStringLiteral("7"));
		QCOMPARE(ev("int('42') + float('0.5')"), QStringLiteral("42.5"));
		QVERIFY(e.isEmpty());
		for (const char *bad : { "1 +", "'a' + 1", "1 / 0", "missing", "(1", "len(5)", "nope(1)", "\"open" }) {
			Flow::evaluate(QString::fromUtf8(bad), vars, &e);
			QVERIFY2(!e.isEmpty(), bad);
		}
		QVERIFY(Flow::isValidName(QStringLiteral("total_2")));
		QVERIFY(!Flow::isValidName(QStringLiteral("2x")));
		QVERIFY(!Flow::isValidName(QStringLiteral("while")));
	}

	void flowProgram()
	{
		// x = 0; while x < 5: if x % 2 == 0: print(str(x) + ' even') else: print(x); x = x + 1; print(x / 2)
		Flow::Graph g = Flow::makeNew();
		const QString start = g.startId();
		const auto add = [&](const char *type, std::initializer_list<std::pair<const char *, const char *>> props) {
			const QString id = Flow::addNode(g, QString::fromLatin1(type), {});
			for (const auto &[k, v] : props) {
				g.nodes[g.indexOf(id)].props[QString::fromLatin1(k)] = QString::fromUtf8(v);
			}
			return id;
		};
		const QString init = add("set", { { "variable", "x" }, { "value", "0" } });
		const QString loop = add("while", { { "condition", "x < 5" } });
		const QString test = add("if", { { "condition", "x % 2 == 0" } });
		const QString even = add("print", { { "text", "str(x) + ' even'" } });
		const QString odd = add("print", { { "text", "x" } });
		const QString inc = add("set", { { "variable", "x" }, { "value", "x + 1" } });
		const QString after = add("print", { { "text", "x / 2" } });
		const QString end = add("end", {});
		Flow::connect(g, start, QStringLiteral("next"), init);
		Flow::connect(g, init, QStringLiteral("next"), loop);
		Flow::connect(g, loop, QStringLiteral("loop"), test);
		Flow::connect(g, test, QStringLiteral("then"), even);
		Flow::connect(g, test, QStringLiteral("else"), odd);
		Flow::connect(g, even, QStringLiteral("next"), inc);
		Flow::connect(g, odd, QStringLiteral("next"), inc);
		Flow::connect(g, inc, QStringLiteral("next"), loop);
		Flow::connect(g, loop, QStringLiteral("done"), after);
		Flow::connect(g, after, QStringLiteral("next"), end);

		Flow::Runner r(g);
		r.run({});
		QVERIFY2(r.error().isEmpty(), qPrintable(r.error()));
		const QStringList expected { QStringLiteral("0 even"), QStringLiteral("1"), QStringLiteral("2 even"), QStringLiteral("3"), QStringLiteral("4 even"), QStringLiteral("2.5") };
		QCOMPARE(r.output(), expected);
		QCOMPARE(r.variables().value(QStringLiteral("x")).toLongLong(), 5);

		// Breakpoints stop before the step; stepping goes on from there.
		Flow::Runner d(g);
		d.run({ inc });
		QCOMPARE(d.current(), inc);
		QCOMPARE(d.output(), QStringList { QStringLiteral("0 even") });
		QVERIFY(d.step());
		QCOMPARE(d.variables().value(QStringLiteral("x")).toLongLong(), 1);

		// Blocks: while { if { then, else }, set }, print, end.
		QList<Flow::Block> blocks;
		QString error;
		QVERIFY2(Flow::blocks(g, &blocks, &error), qPrintable(error));
		QCOMPARE(blocks.size(), 4);
		QCOMPARE(blocks.at(1).children.size(), 2);
		QCOMPARE(blocks.at(1).children.at(0).children.size(), 2); // then and else
		QCOMPARE(blocks.at(1).children.at(1).nodeId, inc);

		// The exported Python prints the same lines.
		QString code;
		QVERIFY2(Flow::toPython(g, &code, &error), qPrintable(error));
		QVERIFY(code.contains(QStringLiteral("    while x < 5:\n        if x % 2 == 0:")));
		const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
		if (!python.isEmpty()) {
			QTemporaryDir dir;
			QFile f(dir.filePath(QStringLiteral("flow.py")));
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(code.toUtf8());
			f.close();
			QProcess p;
			p.start(python, { QStringLiteral("-I"), f.fileName() });
			QVERIFY(p.waitForFinished(20000));
			QCOMPARE(QString::fromUtf8(p.readAllStandardOutput()).trimmed().split(QLatin1Char('\n')), expected);
		}

		// JSON round trip; a hostile file loses only what is wrong.
		Flow::Graph back;
		QVERIFY(Flow::fromJson(Flow::toJson(g), &back, &error));
		QCOMPARE(back.nodes.size(), g.nodes.size());
		QCOMPARE(back.edges.size(), g.edges.size());
		QVERIFY(Flow::fromJson("{\"formatVersion\":1,\"nodes\":[{\"id\":\"a\",\"type\":\"rm -rf\"}],\"edges\":[{\"from\":\"start\",\"port\":\"next\",\"to\":\"zz\"}]}", &back, &error));
		QCOMPARE(back.nodes.size(), 1); // only the start that every program gets
		QVERIFY(back.edges.isEmpty());
		QVERIFY(!Flow::fromJson("{\"formatVersion\":9}", &back, &error));

		// An endless loop is stopped; a jump into the middle of a branch has no block shape.
		Flow::Graph endless = Flow::makeNew();
		const QString w = Flow::addNode(endless, QStringLiteral("while"), {});
		endless.nodes[endless.indexOf(w)].props[QStringLiteral("condition")] = QStringLiteral("True");
		Flow::connect(endless, endless.startId(), QStringLiteral("next"), w);
		Flow::connect(endless, w, QStringLiteral("loop"), w);
		Flow::Runner f(endless);
		f.run({}, 500);
		QVERIFY(f.error().contains(QStringLiteral("500")));
		Flow::connect(g, loop, QStringLiteral("done"), inc); // jumps into the middle of the loop's body
		QVERIFY(!Flow::blocks(g, &blocks, &error));
		QVERIFY(!Flow::toPython(g, &code, &error));
	}

	void zipAndOfficeFiles()
	{
		// DEFLATE: dynamic Huffman (zlib, varied text), then the size and data guards.
		QByteArray text;
		for (int i = 0; i < 2000; ++i) {
			text += QByteArray::number(i * 7919 % 1000) + (i % 3 ? " lorem " : " ipsum\n");
		}
		const QByteArray z = qCompress(text, 9);
		bool ok = false;
		QCOMPARE(Zip::inflate(z.mid(6, z.size() - 10), 10 * 1024 * 1024, &ok), text);
		QVERIFY(ok);
		Zip::inflate(z.mid(6, z.size() - 10), 100, &ok); // more than allowed
		QVERIFY(!ok);
		Zip::inflate(QByteArray("\xff\xff\xff", 3), 1000, &ok);
		QVERIFY(!ok);
		QCOMPARE(Zip::crc32("123456789"), 0xcbf43926u);

		QTemporaryDir dir;
		Zip::Archive zip;
		QString error;
		QVERIFY(zip.openData(makeZip({ { QStringLiteral("a.txt"), text }, { QStringLiteral("b.txt"), "plain" } }), &error));
		QCOMPARE(zip.read(QStringLiteral("a.txt"), &error), text);
		QVERIFY(zip.read(QStringLiteral("a.txt"), &error, 100).isEmpty()); // over the entry limit
		QByteArray damaged = makeZip({ { QStringLiteral("a.txt"), text } }, false);
		damaged[40] = char(damaged.at(40) ^ 1); // a byte of the stored contents
		QVERIFY(zip.openData(damaged, &error));
		QVERIFY(zip.read(QStringLiteral("a.txt"), &error).isEmpty());
		QVERIFY(error.contains(QStringLiteral("checksum")));
		QVERIFY(!zip.openData("not a zip", &error));

		// DOCX: heading, bold and italic, a list item, a table.
		const QByteArray w = "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
		const QByteArray document = "<w:document " + w + "><w:body>"
			"<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr><w:r><w:t>Plan &amp; Notes</w:t></w:r></w:p>"
			"<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>Bold</w:t></w:r><w:r><w:t xml:space=\"preserve\"> and </w:t></w:r><w:r><w:rPr><w:i/></w:rPr><w:t>italic</w:t></w:r></w:p>"
			"<w:p><w:pPr><w:numPr><w:ilvl w:val=\"0\"/></w:numPr></w:pPr><w:r><w:t>\xec\xb2\xab\xec\xa7\xb8 \xed\x95\xad\xeb\xaa\xa9</w:t></w:r></w:p>"
			"<w:tbl><w:tr><w:tc><w:p><w:r><w:t>A1</w:t></w:r></w:p></w:tc><w:tc><w:p><w:r><w:t>B1</w:t></w:r></w:p></w:tc></w:tr>"
			"<w:tr><w:tc><w:p><w:r><w:t>A2</w:t></w:r></w:p></w:tc><w:tc><w:p><w:r><w:t>B|2</w:t></w:r></w:p></w:tc></w:tr></w:tbl>"
			"</w:body></w:document>";
		const QString docx = dir.filePath(QStringLiteral("a.docx"));
		writeFile(docx, makeZip({ { QStringLiteral("word/document.xml"), document },
			{ QStringLiteral("docProps/core.xml"), "<cp:coreProperties xmlns:cp=\"x\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>Title</dc:title></cp:coreProperties>" } }));
		Office::TextDocument d;
		QVERIFY2(Office::readDocx(docx, &d, &error), qPrintable(error));
		QCOMPARE(d.title, QStringLiteral("Title"));
		QCOMPARE(d.blocks.size(), 4);
		QCOMPARE(d.blocks.at(0).paragraph.heading, 1);
		QVERIFY(d.blocks.at(1).paragraph.runs.at(0).bold);
		QVERIFY(d.blocks.at(1).paragraph.runs.at(2).italic);
		QVERIFY(d.blocks.at(2).paragraph.listItem);
		QCOMPARE(d.blocks.at(3).rows, (QList<QStringList> { { QStringLiteral("A1"), QStringLiteral("B1") }, { QStringLiteral("A2"), QStringLiteral("B|2") } }));
		const QString md = Office::toMarkdown(d);
		QVERIFY(md.startsWith(QStringLiteral("# Plan & Notes")));
		QVERIFY(md.contains(QStringLiteral("**Bold** and *italic*")));
		QVERIFY(md.contains(QString::fromUtf8("- \xec\xb2\xab\xec\xa7\xb8 \xed\x95\xad\xeb\xaa\xa9")));
		QVERIFY(md.contains(QStringLiteral("| A2 | B\\|2 |")));
		QVERIFY(Office::toHtml(d).contains(QStringLiteral("<h1>Plan &amp; Notes</h1>")));

		// HWPX
		const QByteArray section = "<hs:sec xmlns:hs=\"s\" xmlns:hp=\"p\"><hp:p><hp:run><hp:t>Hello</hp:t></hp:run></hp:p>"
			"<hp:p><hp:run><hp:tbl><hp:tr><hp:tc><hp:subList><hp:p><hp:run><hp:t>Cell</hp:t></hp:run></hp:p></hp:subList></hp:tc></hp:tr></hp:tbl></hp:run></hp:p>"
			"<hp:p><hp:run><hp:t>End</hp:t></hp:run></hp:p></hs:sec>";
		const QString hwpx = dir.filePath(QStringLiteral("a.hwpx"));
		writeFile(hwpx, makeZip({ { QStringLiteral("Contents/section0.xml"), section }, { QStringLiteral("mimetype"), "application/hwp+zip" } }));
		QVERIFY2(Office::readHwpx(hwpx, &d, &error), qPrintable(error));
		QCOMPARE(d.blocks.size(), 3);
		QCOMPARE(d.blocks.at(0).paragraph.plain(), QStringLiteral("Hello"));
		QCOMPARE(d.blocks.at(1).rows, (QList<QStringList> { { QStringLiteral("Cell") } }));
		QCOMPARE(d.blocks.at(2).paragraph.plain(), QStringLiteral("End"));

		// HWP 5: compressed BodyText records inside an OLE file; controls are skipped.
		const auto record = [](int tag, const QByteArray &payload) {
			QByteArray r;
			const quint32 h = quint32(tag) | (quint32(payload.size()) << 20);
			for (int i = 0; i < 4; ++i) {
				r.append(char((h >> (8 * i)) & 0xff));
			}
			return r + payload;
		};
		const auto utf16 = [](const QString &s) { return QByteArray(reinterpret_cast<const char *>(s.utf16()), s.size() * 2); };
		QByteArray control(16, '\0'); // an eight-character control (11: a table or picture anchor)
		control[0] = 11;
		const QString first = QString::fromUtf8("\xed\x95\x9c\xea\xb8\x80 "); // "한글 "
		const QString second = QString::fromUtf8("\xeb\xac\xb8\xec\x84\x9c"); // "문서"
		const QByteArray body = record(66, QByteArray(22, '\0')) + record(67, utf16(first) + control + utf16(second) + QByteArray("\x0d\x00", 2))
			+ record(66, QByteArray(22, '\0')) + record(67, utf16(QStringLiteral("Line two")));
		const QByteArray zb = qCompress(body, 9);
		QByteArray fileHeader("HWP Document File");
		fileHeader.resize(256, '\0');
		fileHeader[36] = 1; // compressed
		const QString hwp = dir.filePath(QStringLiteral("a.hwp"));
		writeFile(hwp, makeCompoundFile({ { QStringLiteral("FileHeader"), fileHeader }, { QStringLiteral("BodyText/Section0"), zb.mid(6, zb.size() - 10) } }));
		QVERIFY2(Office::readHwp(hwp, &d, &error), qPrintable(error));
		QCOMPARE(d.blocks.size(), 2);
		QCOMPARE(d.blocks.at(0).paragraph.plain(), first + second);
		QCOMPARE(d.blocks.at(1).paragraph.plain(), QStringLiteral("Line two"));
		fileHeader[36] = 1 | 2; // password
		writeFile(hwp, makeCompoundFile({ { QStringLiteral("FileHeader"), fileHeader }, { QStringLiteral("BodyText/Section0"), zb.mid(6, zb.size() - 10) } }));
		QVERIFY(!Office::readHwp(hwp, &d, &error));
		QVERIFY(error.contains(QStringLiteral("password")));

		// XLSX: shared strings, numbers, booleans, a gap; CSV quoting.
		const QString xlsx = dir.filePath(QStringLiteral("a.xlsx"));
		writeFile(xlsx, makeZip({ { QStringLiteral("xl/workbook.xml"), "<workbook xmlns:r=\"r\"><sheets><sheet name=\"Data\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>" },
			{ QStringLiteral("xl/_rels/workbook.xml.rels"), "<Relationships><Relationship Id=\"rId1\" Target=\"worksheets/sheet1.xml\"/></Relationships>" },
			{ QStringLiteral("xl/sharedStrings.xml"), "<sst><si><t>Name</t></si><si><r><t>Kim, </t></r><r><t>\"J\"</t></r></si></sst>" },
			{ QStringLiteral("xl/worksheets/sheet1.xml"), "<worksheet><sheetData><row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"C1\"><v>3.5</v></c></row>"
															"<row r=\"3\"><c r=\"A3\" t=\"s\"><v>1</v></c><c r=\"B3\" t=\"b\"><v>1</v></c></row></sheetData></worksheet>" } }));
		QList<Office::Sheet> sheets;
		QVERIFY2(Office::readXlsx(xlsx, &sheets, &error), qPrintable(error));
		QCOMPARE(sheets.size(), 1);
		QCOMPARE(sheets.at(0).name, QStringLiteral("Data"));
		QCOMPARE(sheets.at(0).rows.at(0), (QStringList { QStringLiteral("Name"), QString(), QStringLiteral("3.5") }));
		QCOMPARE(sheets.at(0).rows.at(2), (QStringList { QStringLiteral("Kim, \"J\""), QStringLiteral("TRUE") }));
		QCOMPARE(Office::toCsv(sheets.at(0)), QStringLiteral("Name,,3.5\r\n\r\n\"Kim, \"\"J\"\"\",TRUE\r\n"));

		// PPTX: slides in presentation order.
		const QString pptx = dir.filePath(QStringLiteral("a.pptx"));
		const QByteArray a = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\"";
		writeFile(pptx, makeZip({ { QStringLiteral("ppt/presentation.xml"),
									  "<p:presentation xmlns:p=\"p\" xmlns:r=\"r\"><p:sldIdLst><p:sldId r:id=\"rId3\"/><p:sldId r:id=\"rId2\"/></p:sldIdLst></p:presentation>" },
			{ QStringLiteral("ppt/_rels/presentation.xml.rels"), "<Relationships><Relationship Id=\"rId2\" Target=\"slides/slide1.xml\"/><Relationship Id=\"rId3\" Target=\"slides/slide2.xml\"/></Relationships>" },
			{ QStringLiteral("ppt/slides/slide1.xml"), "<p:sld xmlns:p=\"p\" " + a + "><a:p><a:r><a:t>Second</a:t></a:r></a:p></p:sld>" },
			{ QStringLiteral("ppt/slides/slide2.xml"), "<p:sld xmlns:p=\"p\" " + a + "><a:p><a:r><a:t>Intro</a:t></a:r></a:p><a:p><a:r><a:t>Point </a:t></a:r><a:r><a:t>one</a:t></a:r></a:p></p:sld>" } }));
		QList<Office::Slide> slides;
		QVERIFY2(Office::readPptx(pptx, &slides, &error), qPrintable(error));
		QCOMPARE(slides.size(), 2);
		QCOMPARE(slides.at(0).paragraphs, (QStringList { QStringLiteral("Intro"), QStringLiteral("Point one") }));
		QVERIFY(Office::slidesToMarkdown(slides).startsWith(QStringLiteral("## 1. Intro\n- Point one")));

		// A real workbook written by Apple's apps, when this Mac has one.
		const QString apple = QStringLiteral("/Applications/Numbers Creator Studio.app/Contents/Resources/FontTemplate.xlsx");
		if (QFileInfo::exists(apple)) {
			QVERIFY2(Office::readXlsx(apple, &sheets, &error), qPrintable(error));
			QVERIFY(!sheets.isEmpty());
		}
	}

	void meshesAndDrawings()
	{
		QString error;
		// OBJ: a quad (two triangles), 1-based and negative indices, texture/normal parts ignored.
		Mesh::Model m;
		QVERIFY2(Mesh::parseObj("# square\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1/1/1 2/2/2 3/3/3 -1\n", &m, &error), qPrintable(error));
		QCOMPARE(m.vertices.size(), 4);
		QCOMPARE(m.triangles.size(), 2);
		QCOMPARE(m.max, QVector3D(1, 1, 0));
		QVERIFY(!Mesh::parseObj("v 0 0 0\nf 1 2 3\n", &m, &error)); // a face past the vertices

		// Binary STL (one triangle) and ASCII STL.
		QByteArray stl(80, ' ');
		stl.append(QByteArray("\x01\x00\x00\x00", 4));
		const float tri[12] = { 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0 };
		stl.append(reinterpret_cast<const char *>(tri), 48);
		stl.append(QByteArray(2, '\0'));
		QVERIFY2(Mesh::parseStl(stl, &m, &error), qPrintable(error));
		QCOMPARE(m.vertices.at(2), QVector3D(0, 3, 0));
		QVERIFY(Mesh::parseStl("solid s\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid\n", &m, &error));
		QCOMPARE(m.triangles.size(), 1);

		// PLY: ASCII with an extra property, and binary little-endian.
		QVERIFY2(Mesh::parsePly("ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\n"
								 "element face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0 255\n1 0 0 0\n0 1 0 9\n3 0 1 2\n",
					 &m, &error),
			qPrintable(error));
		QCOMPARE(m.vertices.at(1), QVector3D(1, 0, 0));
		QByteArray ply("ply\nformat binary_little_endian 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
					   "element face 1\nproperty list uchar int vertex_indices\nend_header\n");
		const float verts[9] = { 0, 0, 0, 2, 0, 0, 0, 2, 0 };
		ply.append(reinterpret_cast<const char *>(verts), 36);
		ply.append(char(3));
		const qint32 idx[3] = { 0, 1, 2 };
		ply.append(reinterpret_cast<const char *>(idx), 12);
		QVERIFY2(Mesh::parsePly(ply, &m, &error), qPrintable(error));
		QCOMPARE(m.vertices.at(2), QVector3D(0, 2, 0));
		QVERIFY(!Mesh::parsePly(ply.left(ply.size() - 4), &m, &error)); // cut short

		// Rendering: the depth buffer keeps the nearer of two overlapping squares.
		Mesh::Model scene;
		QVERIFY(Mesh::parseObj("v -1 -1 0\nv 1 -1 0\nv 1 1 0\nv -1 1 0\nv -1 -1 0.5\nv 1 -1 0.5\nv 1 1 0.5\nv -1 1 0.5\nf 1 2 3 4\nf 5 6 7 8\n", &scene, &error));
		Mesh::View front;
		front.yaw = 0;
		front.pitch = 0;
		const QImage img = Mesh::render(scene, QSize(100, 100), front, QColor(200, 200, 200), Qt::black);
		QVERIFY(qGray(img.pixel(50, 50)) > 100); // the square facing the viewer, lit
		QCOMPARE(img.pixel(1, 1), QColor(Qt::black).rgb());

		// DXF: layer colours, lines, circles, closed polylines, MTEXT codes; a hatch is skipped.
		const QByteArray dxf = "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nLAYER\n0\nLAYER\n2\nWalls\n62\n1\n0\nENDTAB\n0\nENDSEC\n"
							   "0\nSECTION\n2\nENTITIES\n"
							   "0\nLINE\n8\nWalls\n10\n0\n20\n0\n11\n100\n21\n0\n"
							   "0\nCIRCLE\n8\n0\n10\n50\n20\n50\n40\n10\n"
							   "0\nLWPOLYLINE\n8\nWalls\n90\n3\n70\n1\n10\n0\n20\n0\n10\n100\n20\n0\n10\n100\n20\n100\n"
							   "0\nMTEXT\n8\n0\n10\n5\n20\n90\n40\n4\n1\n{\\fArial;Room}\\P%%c20\n"
							   "0\nHATCH\n8\n0\n"
							   "0\nENDSEC\n0\nEOF\n";
		Dxf::Drawing d;
		QVERIFY2(Dxf::parse(dxf, &d, &error), qPrintable(error));
		QCOMPARE(d.entities.size(), 4);
		QCOMPARE(d.layerColors.value(QStringLiteral("Walls")), 1);
		QCOMPARE(d.entities.at(2).points.size(), 3);
		QVERIFY(d.entities.at(2).closed);
		QCOMPARE(d.entities.at(3).text, QStringLiteral("Room\n⌀20"));
		QCOMPARE(d.skipped.value(QStringLiteral("HATCH")), 1);
		QCOMPARE(d.bounds.toRect(), QRect(0, 0, 100, 100));
		QCOMPARE(Dxf::aciColor(1, Qt::white), QColor(255, 0, 0));
		QVERIFY(!Dxf::parse("hello\nworld\n", &d, &error));
	}

	void audioEditing()
	{
		// One second of a 16-bit stereo tone at half volume, then a silent right channel.
		Audio::Wav w;
		w.channels = 2;
		w.sampleRate = 8000;
		w.bitsPerSample = 16;
		for (int i = 0; i < 8000; ++i) {
			const qint16 left = qint16(16384 * std::sin(i * 2 * M_PI * 440 / 8000));
			const qint16 right = 0;
			w.frames.append(reinterpret_cast<const char *>(&left), 2).append(reinterpret_cast<const char *>(&right), 2);
		}
		QString error;
		Audio::Wav back;
		QVERIFY2(Audio::readWav(Audio::writeWav(w), &back, &error), qPrintable(error));
		QCOMPARE(back.frames, w.frames);
		QCOMPARE(back.seconds(), 1.0);
		const Audio::Wav part = Audio::cut(back, 0.25, 0.75);
		QCOMPARE(part.frameCount(), 4000);
		QCOMPARE(part.frames, w.frames.mid(2000 * 4, 4000 * 4));
		const QList<float> p = Audio::peaks(back, 10);
		QCOMPARE(p.size(), 10);
		QVERIFY(p.at(5) > 0.45f && p.at(5) <= 0.51f);

		// 24-bit and float samples.
		Audio::Wav deep;
		deep.channels = 1;
		deep.sampleRate = 100;
		deep.bitsPerSample = 24;
		deep.frames = QByteArray("\x00\x00\xc0", 3); // -0.5
		QVERIFY(Audio::readWav(Audio::writeWav(deep), &back, &error));
		QCOMPARE(Audio::peaks(back, 1).first(), 0.5f);
		Audio::Wav real = deep;
		real.bitsPerSample = 32;
		real.isFloat = true;
		const float quarter = -0.25f;
		real.frames = QByteArray(reinterpret_cast<const char *>(&quarter), 4);
		QVERIFY(Audio::readWav(Audio::writeWav(real), &back, &error));
		QCOMPARE(Audio::peaks(back, 1).first(), 0.25f);
		QVERIFY(!Audio::readWav("RIFF\x04\x00\x00\x00WAVE", &back, &error));

		// Times.
		double t = 0;
		QVERIFY(Audio::parseTime(QStringLiteral("1:02.5"), &t));
		QCOMPARE(t, 62.5);
		QVERIFY(Audio::parseTime(QStringLiteral("0:01:02"), &t));
		QCOMPARE(t, 62.0);
		QVERIFY(!Audio::parseTime(QStringLiteral("abc"), &t));
		QCOMPARE(Audio::timeText(62.5), QStringLiteral("1:02.500"));
	}

	void androidAdb()
	{
		const QList<Adb::Device> devices = Adb::parseDevices(QStringLiteral(
			"* daemon started successfully\nList of devices attached\n"
			"emulator-5554          device product:sdk_gphone64_arm64 model:sdk_gphone64_arm64 device:emu64a transport_id:1\n"
			"R58M12ABC              unauthorized usb:1-1 transport_id:2\n\n"));
		QCOMPARE(devices.size(), 2);
		QCOMPARE(devices.at(0).serial, QStringLiteral("emulator-5554"));
		QCOMPARE(devices.at(0).model, QStringLiteral("sdk gphone64 arm64"));
		QCOMPARE(devices.at(1).state, QStringLiteral("unauthorized"));

		Adb::LogLine line;
		QVERIFY(Adb::parseLogLine(QStringLiteral("11-21 10:12:01.234  1234  1250 E AndroidRuntime: FATAL EXCEPTION: main"), &line));
		QCOMPARE(line.pid, 1234);
		QCOMPARE(line.tid, 1250);
		QCOMPARE(line.level, QLatin1Char('E'));
		QCOMPARE(line.tag, QStringLiteral("AndroidRuntime"));
		QCOMPARE(line.message, QStringLiteral("FATAL EXCEPTION: main"));
		QVERIFY(Adb::parseLogLine(QStringLiteral("11-21 10:12:01.300  1234  1250 D OkHttp  : --> GET https://x/a:b"), &line));
		QCOMPARE(line.tag, QStringLiteral("OkHttp"));
		QCOMPARE(line.message, QStringLiteral("--> GET https://x/a:b"));
		QVERIFY(!Adb::parseLogLine(QStringLiteral("--------- beginning of main"), &line));

		QVERIFY(Adb::matches(line, QLatin1Char('D'), QStringLiteral("okhttp")));
		QVERIFY(!Adb::matches(line, QLatin1Char('W'), QString()));
		QVERIFY(!Adb::matches(line, QLatin1Char('V'), QStringLiteral("nothing like this")));
		QVERIFY(Adb::levelRank(QLatin1Char('F')) > Adb::levelRank(QLatin1Char('E')));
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
