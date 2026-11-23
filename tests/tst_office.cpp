// Office editing: the formula engine, number formats, XLSX / DOCX writing and reading back, 3D
// formats (glTF, GLB, FBX ASCII and binary), DXF writing and editing helpers.
#include "core/Aes.h"
#include "core/Archives.h"
#include "core/Packager.h"
#include "core/Zip.h"
#include "office/document/DocxIO.h"
#include "office/cad/Dxf.h"
#include "office/viewers/OfficeDoc.h"
#include "office/slides/Presentation.h"
#include "office/model3d/Scene3D.h"
#include "office/sheet/Workbook.h"
#include "studio/pixel/PhotoOps.h"
#include "studio/vector/VectorPath.h"

#include <QBuffer>
#include <QDomDocument>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>
#include <QtEndian>

#include <cmath>
#include <cstdio>

using namespace Sheets;

namespace {

Workbook book(const QList<QPair<QString, QString>> &cells)
{
	Workbook wb = makeNew();
	for (const auto &c : cells) {
		int r = 0, col = 0;
		const bool ok = parseCell(c.first, &r, &col);
		Q_ASSERT(ok);
		Q_UNUSED(ok);
		Cell cell;
		cell.input = c.second;
		cell.value = cell.isFormula() ? Value() : parseInput(c.second);
		wb.sheets[0].cells.insert(key(r, col), cell);
	}
	recalculate(wb);
	return wb;
}

QString shown(const Workbook &wb, const QString &ref)
{
	int r, c;
	parseCell(ref, &r, &c);
	const Cell *cell = wb.sheets[0].cell(r, c);
	return cell ? format(cell->value, wb.styles.value(cell->style).numberFormat) : QString();
}

QString calc(const QString &formula, const QList<QPair<QString, QString>> &cells = {})
{
	QList<QPair<QString, QString>> all = cells;
	all << qMakePair(QStringLiteral("Z99"), formula);
	return shown(book(all), QStringLiteral("Z99"));
}


// With RYTE_KEEP_SAMPLES set, generated files are also copied there (to look at them in RYTE).
void keep(const QString &path)
{
	const QString dir = qEnvironmentVariable("RYTE_KEEP_SAMPLES");
	if (!dir.isEmpty()) {
		const QString target = QDir(dir).filePath(QFileInfo(path).fileName());
		QFile::remove(target);
		QFile::copy(path, target);
	}
}

} // namespace

class TestOffice : public QObject
{
	Q_OBJECT

private slots:

	void vectorPaths()
	{
		using namespace VectorPath;
		bool ok = false;
		// Relative commands, implicit lines after M, packed numbers, H/V and S reflection.
		Path p = parse(QStringLiteral("m10 10 20 0h5v5l-1-2c0,1 1,1 2,0s3-1 4,0z"), &ok);
		QVERIFY(ok);
		QCOMPARE(write(p), QStringLiteral("M10,10 L30,10 L35,10 L35,15 L34,13 C34,14 35,14 36,13 C37,12 39,12 40,13 Z"));
		QCOMPARE(p.last().p, QPointF(10, 10));
		QVERIFY(parse(QStringLiteral("10 10"), &ok).isEmpty() && !ok);
		// A half circle arc becomes curves that end where the arc ends and pass through its top.
		p = parse(QStringLiteral("M0,0 A10,10 0 0 1 20,0"), &ok);
		QVERIFY(ok);
		QCOMPARE(p.size(), 3);
		QCOMPARE(p.last().p, QPointF(20, 0));
		QVERIFY(std::abs(painterPath(p).boundingRect().top() + 10) < 0.05);
		p = parse(QStringLiteral("M0 0a5 5 0 1010 0"), &ok); // packed flags
		QVERIFY(ok && p.last().p == QPointF(10, 0));
		// Transforms: "A B" applies B first.
		QCOMPARE(parseTransform(QStringLiteral("translate(10,0) scale(2)")).map(QPointF(1, 1)), QPointF(12, 2));
		QCOMPARE(parseTransform(QStringLiteral("rotate(90 10 10)")).map(QPointF(20, 10)).toPoint(), QPoint(10, 20));
		// Shapes as paths.
		QDomDocument doc;
		doc.setContent(QStringLiteral("<svg><rect x='1' y='2' width='10' height='5'/><polygon points='0,0 4,0 4,4'/><circle cx='5' cy='5' r='5'/></svg>"));
		const QDomElement rect = doc.documentElement().firstChildElement();
		QVERIFY(fromShape(rect, &p));
		QCOMPARE(painterPath(p).boundingRect(), QRectF(1, 2, 10, 5));
		QVERIFY(fromShape(rect.nextSiblingElement(), &p));
		QCOMPARE(write(p), QStringLiteral("M0,0 L4,0 L4,4 Z"));
		QVERIFY(fromShape(rect.nextSiblingElement().nextSiblingElement(), &p));
		QVERIFY(std::abs(painterPath(p).boundingRect().width() - 10) < 0.05);
		// Editing: moving the start carries Z, deleting the start promotes the next node.
		p = parse(QStringLiteral("M0,0 L10,0 C10,5 5,10 0,10 Z"));
		moveNode(p, 0, QPointF(1, 1));
		QCOMPARE(p.last().p, QPointF(1, 1));
		moveNode(p, 1, QPointF(0, 2));
		QCOMPARE(p[2].c1, QPointF(10, 7)); // the next curve's first handle follows
		deleteNode(p, 0);
		QCOMPARE(write(p), QStringLiteral("M10,2 C10,7 5,10 0,10 Z"));
		translate(p, QPointF(-10, 0));
		QCOMPARE(p.first().p, QPointF(0, 2));
		p = parse(QStringLiteral("M0,0 L10,0 L0,0 Z"));
		moveNode(p, 0, QPointF(1, 0));
		QCOMPARE(write(p), QStringLiteral("M1,0 L10,0 L1,0 Z")); // the node drawn back onto the start follows it
		// A nested <svg> viewport (meet, centred) and a group transform inside it.
		QDomDocument nested;
		nested.setContent(QStringLiteral("<svg viewBox='0 0 400 400'><svg x='100' y='50' width='200' height='100' viewBox='0 0 10 10'><g transform='translate(1,0)'><rect x='0' y='0' width='1' height='1'/></g></svg></svg>"));
		const QDomElement inner = nested.documentElement().firstChildElement().firstChildElement().firstChildElement();
		// Scale min(200/10, 100/10) = 10, centred horizontally: x offset 100 + (200 - 100) / 2 = 150.
		QCOMPARE(elementTransform(inner).map(QPointF(0, 0)), QPointF(160, 50));
		QCOMPARE(elementTransform(inner).map(QPointF(1, 1)), QPointF(170, 60));
		// Text lines: styled runs survive edits of other lines; new lines copy the one above.
		QDomDocument tdoc;
		tdoc.setContent(QStringLiteral("<svg><text x='10' y='20'><tspan x='10' dy='0' font-weight='bold'>Title</tspan><tspan x='10' dy='1.2em'>plain <tspan fill='red'>red</tspan></tspan></text></svg>"));
		QDomElement text = tdoc.documentElement().firstChildElement();
		QCOMPARE(textLines(text), QStringLiteral("Title\nplain red"));
		setTextLines(text, QStringLiteral("Title\nplain red\nthird"));
		QDomElement first = text.firstChildElement();
		QCOMPARE(first.attribute(QStringLiteral("font-weight")), QStringLiteral("bold"));
		QCOMPARE(first.nextSiblingElement().firstChildElement().attribute(QStringLiteral("fill")), QStringLiteral("red")); // untouched line keeps its red run
		QDomElement third = first.nextSiblingElement().nextSiblingElement();
		QCOMPARE(third.text(), QStringLiteral("third"));
		QCOMPARE(third.attribute(QStringLiteral("dy")), QStringLiteral("1.2em"));
		setTextLines(text, QStringLiteral("Big title"));
		QCOMPARE(textLines(text), QStringLiteral("Big title"));
		QCOMPARE(text.firstChildElement().attribute(QStringLiteral("font-weight")), QStringLiteral("bold")); // changed line keeps its style
		QDomDocument plain;
		plain.setContent(QStringLiteral("<svg><text x='1' y='2'>one</text></svg>"));
		QDomElement p1 = plain.documentElement().firstChildElement();
		setTextLines(p1, QStringLiteral("uno\ndos"));
		QCOMPARE(textLines(p1), QStringLiteral("uno\ndos"));
		// Boolean results come back as closed subpaths.
		QPainterPath a, b;
		a.addRect(0, 0, 10, 10);
		b.addRect(5, 0, 10, 10);
		const Path united = fromPainterPath(a.united(b).simplified());
		QCOMPARE(united.last().op, 'Z');
		QCOMPARE(painterPath(united).boundingRect(), QRectF(0, 0, 15, 10));
	}

	void packager()
	{
		QCOMPARE(Packager::packageName(QStringLiteral("My App!")), QStringLiteral("my-app"));
		QCOMPARE(Packager::packageName(QStringLiteral("!!!")), QStringLiteral("app"));
		const QByteArray ar = Packager::arArchive({ { QStringLiteral("debian-binary"), QByteArrayLiteral("2.0\n") }, { QStringLiteral("odd"), QByteArrayLiteral("abc") } });
		QVERIFY(ar.startsWith("!<arch>\n"));
		QCOMPARE(ar.size(), 8 + 60 + 4 + 60 + 4); // the odd member is padded
		QCOMPARE(ar.mid(8 + 48, 10).trimmed(), QByteArray("4"));

		QTemporaryDir tmp;
		const QString dir = tmp.filePath(QStringLiteral("build"));
		QDir().mkpath(dir + QStringLiteral("/bin"));
		QFile exe(dir + QStringLiteral("/bin/hello"));
		QVERIFY(exe.open(QIODevice::WriteOnly));
		exe.write("#!/bin/sh\necho packaged\n");
		exe.close();
		exe.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
		Packager::Spec spec;
		spec.input = dir;
		spec.executable = QStringLiteral("bin/hello");
		spec.name = QStringLiteral("Hello World");
		spec.version = QStringLiteral("2.1");
		spec.description = QStringLiteral("Says\nhello");
		spec.arch = QStringLiteral("amd64");
		QVERIFY(Packager::debControl(spec, QStringLiteral("amd64"), 3).contains(QStringLiteral("Package: hello-world\nVersion: 2.1\nArchitecture: amd64\n")));
		QVERIFY(Packager::debControl(spec, QStringLiteral("amd64"), 3).contains(QStringLiteral("Description: Says hello\n")));
		QVERIFY(Packager::nsisScript(spec, QStringLiteral("C:\\src"), QStringLiteral("C:\\out.exe")).contains(QStringLiteral("\"$INSTDIR\\bin\\hello\"")));

		QString path, error;
		spec.executable = QStringLiteral("../escape");
		QVERIFY(!Packager::build(spec, Packager::Kind::Deb, tmp.filePath(QStringLiteral("out")), &path, &error));
		spec.executable = QStringLiteral("bin/hello");

		const QString tar = Archives::bsdtar();
		if (tar.isEmpty()) {
			QSKIP("no bsdtar");
		}
		const auto output = [](const QString &program, const QStringList &args, const QByteArray &input = {}) {
			QProcess p;
			p.start(program, args);
			p.write(input);
			p.closeWriteChannel();
			p.waitForFinished(60000);
			return QString::fromUtf8(p.readAllStandardOutput());
		};
		QVERIFY2(Packager::build(spec, Packager::Kind::Deb, tmp.filePath(QStringLiteral("out")), &path, &error), qPrintable(error));
		QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("hello-world_2.1_amd64.deb"));
		QCOMPARE(output(tar, { QStringLiteral("-tf"), path }).split(QLatin1Char('\n'), Qt::SkipEmptyParts),
			(QStringList { QStringLiteral("debian-binary"), QStringLiteral("control.tar.gz"), QStringLiteral("data.tar.gz") }));
		const QString parts = tmp.filePath(QStringLiteral("parts"));
		QDir().mkpath(parts);
		QProcess::execute(tar, { QStringLiteral("-xf"), path, QStringLiteral("-C"), parts });
		const QString data = output(tar, { QStringLiteral("-tvf"), parts + QStringLiteral("/data.tar.gz") });
		QVERIFY2(data.contains(QStringLiteral("./opt/hello-world/bin/hello")), qPrintable(data));
		QVERIFY2(data.contains(QStringLiteral("./usr/bin/hello-world -> /opt/hello-world/bin/hello")), qPrintable(data));
		QVERIFY2(data.contains(QStringLiteral("root")), qPrintable(data));
		QVERIFY(data.contains(QStringLiteral("./usr/share/applications/hello-world.desktop")));
		QVERIFY(output(tar, { QStringLiteral("-xOf"), parts + QStringLiteral("/control.tar.gz"), QStringLiteral("./control") }).startsWith(QStringLiteral("Package: hello-world\n")));

		if (!Packager::missingTool(Packager::Kind::ArchPkg).isEmpty()) {
			QSKIP("no zstd");
		}
		QVERIFY2(Packager::build(spec, Packager::Kind::ArchPkg, tmp.filePath(QStringLiteral("out")), &path, &error), qPrintable(error));
		QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("hello-world-2.1-1-x86_64.pkg.tar.zst"));
		QFile zst(path);
		QVERIFY(zst.open(QIODevice::ReadOnly));
		const QByteArray plain = QByteArray::fromStdString(output(QStandardPaths::findExecutable(QStringLiteral("zstd")), { QStringLiteral("-dc") }, zst.readAll()).toStdString());
		QFile plainTar(tmp.filePath(QStringLiteral("p.tar")));
		QVERIFY(plainTar.open(QIODevice::WriteOnly));
		plainTar.write(plain);
		plainTar.close();
		const QStringList entries = output(tar, { QStringLiteral("-tf"), plainTar.fileName() }).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		QCOMPARE(entries.value(0), QStringLiteral(".PKGINFO"));
		QVERIFY(entries.contains(QStringLiteral("opt/hello-world/bin/hello")));
		QVERIFY(output(tar, { QStringLiteral("-xOf"), plainTar.fileName(), QStringLiteral(".PKGINFO") }).contains(QStringLiteral("pkgver = 2.1-1\n")));

#ifdef Q_OS_MACOS
		QVERIFY2(Packager::build(spec, Packager::Kind::MacApp, tmp.filePath(QStringLiteral("out")), &path, &error), qPrintable(error));
		QVERIFY(QFileInfo(path + QStringLiteral("/Contents/MacOS/hello-world")).isExecutable());
		QVERIFY(QFileInfo::exists(path + QStringLiteral("/Contents/Resources/app/bin/hello")));
		QCOMPARE(output(path + QStringLiteral("/Contents/MacOS/hello-world"), {}).trimmed(), QStringLiteral("packaged"));
#endif
	}

	void archives()
	{
		QCOMPARE(Archives::safeRelative(QStringLiteral("./a/b.txt")), QStringLiteral("a/b.txt"));
		QVERIFY(Archives::safeRelative(QStringLiteral("../x")).isEmpty());
		QVERIFY(Archives::safeRelative(QStringLiteral("a/../../x")).isEmpty());
		QVERIFY(Archives::safeRelative(QStringLiteral("/etc/passwd")).isEmpty());
		QVERIFY(Archives::safeRelative(QStringLiteral("C:\\Windows\\x")).isEmpty());
		QCOMPARE(Archives::baseName(QStringLiteral("/t/My Files.tar.gz")), QStringLiteral("My Files"));
		QVERIFY(Archives::isArchive(QStringLiteral("x.7z")) && Archives::isArchive(QStringLiteral("X.TAR.XZ")) && !Archives::isArchive(QStringLiteral("x.docx")));

		QTemporaryDir dir;
		QDir().mkpath(dir.filePath(QStringLiteral("in/sub")));
		const auto write = [](const QString &path, const QByteArray &data) {
			QFile f(path);
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(data);
		};
		write(dir.filePath(QStringLiteral("in/a.txt")), "alpha\n");
		write(dir.filePath(QStringLiteral("in/sub/b.txt")), "beta\n");
		write(dir.filePath(QStringLiteral("one.txt")), "one\n");
		const QStringList inputs { dir.filePath(QStringLiteral("in")), dir.filePath(QStringLiteral("one.txt")) };

		// ZIP with a password: RYTE's own writer and reader.
		QString error;
		const QString zip = dir.filePath(QStringLiteral("p.zip"));
		QVERIFY2(Archives::create(inputs, zip, Archives::Format::Zip, QStringLiteral("비밀 pw"), Zip::Encryption::Aes256, &error), qPrintable(error));
		QList<Archives::Entry> entries;
		QVERIFY2(Archives::list(zip, &entries, &error), qPrintable(error));
		QStringList names;
		for (const Archives::Entry &e : entries) {
			names << e.path;
		}
		QVERIFY2(names.contains(QStringLiteral("in/sub/b.txt")) && names.contains(QStringLiteral("one.txt")), qPrintable(names.join(QLatin1Char(','))));
		Archives::ExtractResult r = Archives::extract(zip, dir.filePath(QStringLiteral("out1")));
		QVERIFY(!r.ok && r.needsPassword);
		r = Archives::extract(zip, dir.filePath(QStringLiteral("out1")), {}, QStringLiteral("wrong"));
		QVERIFY(!r.ok && r.needsPassword);
		r = Archives::extract(zip, dir.filePath(QStringLiteral("out1")), { QStringLiteral("in/sub/") }, QStringLiteral("비밀 pw"));
		QVERIFY2(r.ok, qPrintable(r.error));
		QVERIFY(QFile::exists(dir.filePath(QStringLiteral("out1/in/sub/b.txt"))));
		QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out1/one.txt")))); // only what was chosen

		// A ZIP that tries to write outside the folder ("zip slip").
		Zip::Writer evil;
		evil.add(QStringLiteral("../escaped.txt"), "no");
		evil.add(QStringLiteral("/abs.txt"), "no");
		evil.add(QStringLiteral("ok.txt"), "yes");
		QVERIFY(evil.save(dir.filePath(QStringLiteral("evil.zip")), &error));
		r = Archives::extract(dir.filePath(QStringLiteral("evil.zip")), dir.filePath(QStringLiteral("out2")));
		QVERIFY(r.ok);
		QVERIFY(QFile::exists(dir.filePath(QStringLiteral("out2/ok.txt"))));
		QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("escaped.txt"))));
		QCOMPARE(r.written.size(), 1);

		// 7z and tar.gz through bsdtar, when it is there.
		if (Archives::bsdtar().isEmpty()) {
			qInfo("bsdtar not found: 7z and TAR not checked");
			return;
		}
		for (const Archives::Format f : { Archives::Format::SevenZip, Archives::Format::TarGz, Archives::Format::Zip }) {
			const QString path = dir.filePath(QStringLiteral("t") + Archives::extensionOf(f));
			QVERIFY2(Archives::create(inputs, path, f, QString(), Zip::Encryption::None, &error), qPrintable(error));
			QVERIFY2(Archives::list(path, &entries, &error), qPrintable(error));
			bool found = false;
			for (const Archives::Entry &e : entries) {
				found = found || (e.path == QLatin1String("in/a.txt") && e.size == 6);
			}
			QVERIFY2(found, qPrintable(path));
			const QString out = dir.filePath(QStringLiteral("x") + Archives::extensionOf(f));
			r = Archives::extract(path, out, { QStringLiteral("in/a.txt") });
			QVERIFY2(r.ok, qPrintable(r.error));
			QFile a(out + QStringLiteral("/in/a.txt"));
			QVERIFY2(a.open(QIODevice::ReadOnly), qPrintable(out + QLatin1Char(' ') + QDir(out).entryList().join(QLatin1Char(','))));
			QCOMPARE(a.readAll(), QByteArray("alpha\n"));
			QVERIFY(!QFile::exists(out + QStringLiteral("/one.txt")));
		}
		QVERIFY(!Archives::create(inputs, dir.filePath(QStringLiteral("p.7z")), Archives::Format::SevenZip, QStringLiteral("pw"), Zip::Encryption::Aes256, &error));
	}

	void aesBlockCipher()
	{
		// FIPS-197 appendix C.3: AES-256.
		const QByteArray key = QByteArray::fromHex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
		const QByteArray plain = QByteArray::fromHex("00112233445566778899aabbccddeeff");
		uint8_t out[16];
		Aes256(key).encryptBlock(reinterpret_cast<const uint8_t *>(plain.constData()), out);
		QCOMPARE(QByteArray(reinterpret_cast<const char *>(out), 16).toHex(), QByteArray("8ea2b7ca516745bfeafc49904b496089"));
		// ZIP AES keys: PBKDF2-HMAC-SHA1, 1000 rounds, 66 bytes (expected from Python's hashlib).
		const ZipAes::Keys k = ZipAes::derive("password", "salt");
		QCOMPARE((k.aes + k.mac + k.verifier).toHex(),
			QByteArray("6e88be8bad7eae9d9e10aa061224034fed48d03fcbad968b56006784539d5214ce970d912ec2049b04231d47c2eb88506945b26b2325e6adfeeba08895ff9587a30b"));
		// CTR mode undoes itself.
		const QByteArray data("The quick brown fox jumps over the lazy dog, 43 bytes");
		QCOMPARE(ZipAes::ctr(key, ZipAes::ctr(key, data)), data);
	}

	void zipPasswords()
	{
		QTemporaryDir dir;
		QByteArray big;
		for (int i = 0; i < 2000; ++i) {
			big += "line " + QByteArray::number(i) + " of a file that compresses well\n";
		}
		for (const Zip::Encryption enc : { Zip::Encryption::Aes256, Zip::Encryption::ZipCrypto }) {
			Zip::Writer w;
			w.setPassword("pässword 123", enc);
			w.add(QStringLiteral("folder/"), QByteArray());
			w.add(QStringLiteral("folder/a.txt"), "hello\n", true, QDateTime(QDate(2025, 3, 4), QTime(5, 6, 8)), 0644);
			w.add(QStringLiteral("big.txt"), big);
			const QString path = dir.filePath(enc == Zip::Encryption::Aes256 ? QStringLiteral("aes.zip") : QStringLiteral("crypto.zip"));
			QString error;
			QVERIFY2(w.save(path, &error), qPrintable(error));
			Zip::Archive a;
			QVERIFY2(a.open(path, &error), qPrintable(error));
			QCOMPARE(a.entries().size(), 3);
			QVERIFY(a.entries().at(1).encrypted);
			QCOMPARE(a.entries().at(1).aesStrength, enc == Zip::Encryption::Aes256 ? 3 : 0);
			bool needs = false;
			QVERIFY(a.read(QStringLiteral("folder/a.txt"), &error, 1 << 20, QByteArray(), &needs).isEmpty());
			QVERIFY(needs);
			QVERIFY(a.read(QStringLiteral("folder/a.txt"), &error, 1 << 20, "wrong", &needs).isEmpty());
			QVERIFY(needs);
			QCOMPARE(a.read(QStringLiteral("folder/a.txt"), &error, 1 << 20, "pässword 123", &needs), QByteArray("hello\n"));
			QCOMPARE(a.read(QStringLiteral("big.txt"), &error, 1 << 24, "pässword 123", &needs), big);
			QCOMPARE(a.entries().at(1).dosDate, quint16(((2025 - 1980) << 9) | (3 << 5) | 4));
			QCOMPARE(a.entries().at(1).externalAttributes >> 16, quint32(0644));
		}
		// Other tools read what RYTE writes: bsdtar (libarchive) for AES, unzip for ZipCrypto.
		const QString bsdtar = QStandardPaths::findExecutable(QStringLiteral("bsdtar"));
		if (!bsdtar.isEmpty()) {
			// ASCII here: on macOS QProcess passes arguments decomposed (NFD), so "ä" would not be the same bytes.
			Zip::Writer w;
			w.setPassword("ascii pw 123", Zip::Encryption::Aes256);
			w.add(QStringLiteral("folder/"), QByteArray());
			w.add(QStringLiteral("folder/a.txt"), "hello\n", true, QDateTime(QDate(2025, 3, 4), QTime(5, 6, 8)), 0644);
			w.add(QStringLiteral("big.txt"), big);
			QString werror;
			QVERIFY(w.save(dir.filePath(QStringLiteral("aes-ascii.zip")), &werror));
			const QString out = dir.filePath(QStringLiteral("x-aes"));
			QDir().mkpath(out);
			QProcess p;
			p.start(bsdtar, { QStringLiteral("-x"), QStringLiteral("--passphrase"), QStringLiteral("ascii pw 123"), QStringLiteral("-f"), dir.filePath(QStringLiteral("aes-ascii.zip")), QStringLiteral("-C"), out });
			QVERIFY(p.waitForFinished(30000));
			QVERIFY2(p.exitCode() == 0, p.readAllStandardError().constData());
			QFile f(out + QStringLiteral("/big.txt"));
			QVERIFY(f.open(QIODevice::ReadOnly));
			QCOMPARE(f.readAll(), big);
			// And RYTE reads what bsdtar writes with AES-256.
			QFile src(dir.filePath(QStringLiteral("src.txt")));
			QVERIFY(src.open(QIODevice::WriteOnly));
			src.write(big);
			src.close();
			QProcess c;
			c.start(bsdtar, { QStringLiteral("-c"), QStringLiteral("--format"), QStringLiteral("zip"), QStringLiteral("--options"), QStringLiteral("zip:encryption=aes256"),
								QStringLiteral("--passphrase"), QStringLiteral("other pw"), QStringLiteral("-f"), dir.filePath(QStringLiteral("theirs.zip")), QStringLiteral("-C"), dir.path(), QStringLiteral("src.txt") });
			QVERIFY(c.waitForFinished(30000));
			if (c.exitCode() == 0) { // a libarchive built without crypto cannot write AES
				Zip::Archive theirs;
				QString error;
				QVERIFY(theirs.open(dir.filePath(QStringLiteral("theirs.zip")), &error));
				QCOMPARE(theirs.read(QStringLiteral("src.txt"), &error, 1 << 24, "other pw"), big);
			}
		} else {
			qInfo("bsdtar not found: AES interoperability not checked");
		}
		const QString unzip = QStandardPaths::findExecutable(QStringLiteral("unzip"));
		if (!unzip.isEmpty()) {
			QProcess p;
			Zip::Writer w;
			w.setPassword("ascii pw 123", Zip::Encryption::ZipCrypto);
			w.add(QStringLiteral("folder/a.txt"), "hello\n");
			QString werror;
			QVERIFY(w.save(dir.filePath(QStringLiteral("crypto-ascii.zip")), &werror));
			p.start(unzip, { QStringLiteral("-p"), QStringLiteral("-P"), QStringLiteral("ascii pw 123"), dir.filePath(QStringLiteral("crypto-ascii.zip")), QStringLiteral("folder/a.txt") });
			QVERIFY(p.waitForFinished(30000));
			QCOMPARE(p.readAllStandardOutput(), QByteArray("hello\n"));
		}
		const QString zip = QStandardPaths::findExecutable(QStringLiteral("zip"));
		if (!zip.isEmpty()) {
			QFile src(dir.filePath(QStringLiteral("z.txt")));
			QVERIFY(src.open(QIODevice::WriteOnly));
			src.write(big);
			src.close();
			QProcess p;
			p.setWorkingDirectory(dir.path());
			p.start(zip, { QStringLiteral("-q"), QStringLiteral("-P"), QStringLiteral("zpw"), QStringLiteral("z.zip"), QStringLiteral("z.txt") });
			QVERIFY(p.waitForFinished(30000));
			Zip::Archive theirs;
			QString error;
			QVERIFY(theirs.open(dir.filePath(QStringLiteral("z.zip")), &error));
			QCOMPARE(theirs.read(QStringLiteral("z.txt"), &error, 1 << 24, "zpw"), big);
		}
	}
	void references()
	{
		QCOMPARE(columnName(0), QStringLiteral("A"));
		QCOMPARE(columnName(25), QStringLiteral("Z"));
		QCOMPARE(columnName(26), QStringLiteral("AA"));
		QCOMPARE(columnName(16383), QStringLiteral("XFD"));
		QCOMPARE(columnIndex(QStringLiteral("AA")), 26);
		int r, c;
		QVERIFY(parseCell(QStringLiteral("$B$7"), &r, &c));
		QCOMPARE(r, 6);
		QCOMPARE(c, 1);
		QRect range;
		QVERIFY(parseRange(QStringLiteral("C3:A1"), &range));
		QCOMPARE(rangeName(range), QStringLiteral("A1:C3"));
		QVERIFY(parseRange(QStringLiteral("B:B"), &range));
		QCOMPARE(range.left(), 1);
		QCOMPARE(range.height(), kMaxRows);
	}

	void inputs()
	{
		QString fmt;
		QCOMPARE(parseInput(QStringLiteral("1,234.5")).number, 1234.5);
		QCOMPARE(parseInput(QStringLiteral("12%"), &fmt).number, 0.12);
		QCOMPARE(fmt, QStringLiteral("0%"));
		QCOMPARE(parseInput(QStringLiteral("(50)")).number, -50.0);
		QCOMPARE(parseInput(QStringLiteral("TRUE")).type, Value::Bool);
		QCOMPARE(parseInput(QStringLiteral("'123")).type, Value::Text);
		QCOMPARE(parseInput(QStringLiteral("hello")).type, Value::Text);
		QCOMPARE(parseInput(QStringLiteral("2024-03-01")).number, 45352.0); // Excel's serial for that day
		QCOMPARE(parseInput(QStringLiteral("1e3")).number, 1000.0);
	}

	void formats()
	{
		QCOMPARE(format(Value::num(1234.567), QStringLiteral("#,##0.00")), QStringLiteral("1,234.57"));
		QCOMPARE(format(Value::num(-1234.5), QStringLiteral("#,##0")), QStringLiteral("-1,235"));
		QCOMPARE(format(Value::num(0.256), QStringLiteral("0.0%")), QStringLiteral("25.6%"));
		QCOMPARE(format(Value::num(45352), QStringLiteral("yyyy-mm-dd")), QStringLiteral("2024-03-01"));
		QCOMPARE(format(Value::num(45352.75), QStringLiteral("yyyy-mm-dd hh:mm")), QStringLiteral("2024-03-01 18:00"));
		QCOMPARE(format(Value::num(5), QStringLiteral("0.00\"kg\"")), QStringLiteral("5.00kg"));
		QCOMPARE(format(Value::num(1500), QStringLiteral("$#,##0.00")), QStringLiteral("$1,500.00"));
		QCOMPARE(format(Value::num(12345.678), QStringLiteral("0.00E+00")), QStringLiteral("1.23E+04"));
		QCOMPARE(format(Value::num(-3), QStringLiteral("0;(0)")), QStringLiteral("(3)"));
		QCOMPARE(format(Value::num(0.1 + 0.2), QStringLiteral("General")), QStringLiteral("0.3"));
		QCOMPARE(format(Value::num(1.0 / 3), QStringLiteral("General")), QStringLiteral("0.3333333333"));
	}

	void arithmetic()
	{
		QCOMPARE(calc(QStringLiteral("=1+2*3")), QStringLiteral("7"));
		QCOMPARE(calc(QStringLiteral("=(1+2)*3")), QStringLiteral("9"));
		QCOMPARE(calc(QStringLiteral("=2^3^2")), QStringLiteral("64")); // left to right, as Excel
		QCOMPARE(calc(QStringLiteral("=-2^2")), QStringLiteral("4"));	 // unary minus binds first, as Excel
		QCOMPARE(calc(QStringLiteral("=50%*10")), QStringLiteral("5"));
		QCOMPARE(calc(QStringLiteral("=1/0")), QStringLiteral("#DIV/0!"));
		QCOMPARE(calc(QStringLiteral("=\"a\"&1&TRUE")), QStringLiteral("a1TRUE"));
		QCOMPARE(calc(QStringLiteral("=\"10\"+5")), QStringLiteral("15"));
		QCOMPARE(calc(QStringLiteral("=\"x\"+5")), QStringLiteral("#VALUE!"));
		QCOMPARE(calc(QStringLiteral("=1<2")), QStringLiteral("TRUE"));
		QCOMPARE(calc(QStringLiteral("=\"B\">\"a\"")), QStringLiteral("TRUE"));
		QCOMPARE(calc(QStringLiteral("=A1"), { { QStringLiteral("A2"), QStringLiteral("1") } }), QStringLiteral("0"));
		QCOMPARE(calc(QStringLiteral("=NOSUCH(1)")), QStringLiteral("#NAME?"));
	}

	void functions()
	{
		const QList<QPair<QString, QString>> data { { QStringLiteral("A1"), QStringLiteral("3") }, { QStringLiteral("A2"), QStringLiteral("5") },
			{ QStringLiteral("A3"), QStringLiteral("text") }, { QStringLiteral("A4"), QStringLiteral("10") }, { QStringLiteral("B1"), QStringLiteral("apple") },
			{ QStringLiteral("B2"), QStringLiteral("banana") }, { QStringLiteral("B3"), QStringLiteral("cherry") }, { QStringLiteral("B4"), QStringLiteral("apple") },
			{ QStringLiteral("C1"), QStringLiteral("1") }, { QStringLiteral("C2"), QStringLiteral("2") }, { QStringLiteral("C3"), QStringLiteral("3") },
			{ QStringLiteral("C4"), QStringLiteral("4") } };
		const auto t = [&](const char *f) { return calc(QString::fromUtf8(f), data); };
		QCOMPARE(t("=SUM(A1:A4)"), QStringLiteral("18"));
		QCOMPARE(t("=AVERAGE(A1:A4)"), QStringLiteral("6"));
		QCOMPARE(t("=COUNT(A1:A4)"), QStringLiteral("3"));
		QCOMPARE(t("=COUNTA(A1:A4)"), QStringLiteral("4"));
		QCOMPARE(t("=MAX(A1:A4)-MIN(A1:A4)"), QStringLiteral("7"));
		QCOMPARE(t("=SUMIF(B1:B4,\"apple\",C1:C4)"), QStringLiteral("5"));
		QCOMPARE(t("=COUNTIF(A1:A4,\">4\")"), QStringLiteral("2"));
		QCOMPARE(t("=COUNTIF(B1:B4,\"b*\")"), QStringLiteral("1"));
		QCOMPARE(t("=SUMIFS(C1:C4,B1:B4,\"apple\",A1:A4,\">5\")"), QStringLiteral("4"));
		QCOMPARE(t("=AVERAGEIF(B1:B4,\"<>apple\",C1:C4)"), QStringLiteral("2.5"));
		QCOMPARE(t("=VLOOKUP(\"cherry\",B1:C4,2,FALSE)"), QStringLiteral("3"));
		QCOMPARE(t("=VLOOKUP(\"grape\",B1:C4,2,FALSE)"), QStringLiteral("#N/A"));
		QCOMPARE(t("=IFERROR(VLOOKUP(\"grape\",B1:C4,2,FALSE),\"none\")"), QStringLiteral("none"));
		QCOMPARE(t("=INDEX(B1:C4,2,1)"), QStringLiteral("banana"));
		QCOMPARE(t("=MATCH(\"cherry\",B1:B4,0)"), QStringLiteral("3"));
		QCOMPARE(t("=XLOOKUP(\"banana\",B1:B4,C1:C4)"), QStringLiteral("2"));
		QCOMPARE(t("=SUMPRODUCT((C1:C4>1)*(C1:C4))"), QStringLiteral("9"));
		QCOMPARE(t("=IF(A1>2,\"big\",\"small\")"), QStringLiteral("big"));
		QCOMPARE(t("=IFS(A1>5,\"a\",A1>2,\"b\")"), QStringLiteral("b"));
		QCOMPARE(t("=AND(TRUE,A1>1)"), QStringLiteral("TRUE"));
		QCOMPARE(t("=TEXTJOIN(\"-\",TRUE,B1:B3)"), QStringLiteral("apple-banana-cherry"));
		QCOMPARE(t("=UPPER(LEFT(B2,3))&LEN(B3)"), QStringLiteral("BAN6"));
		QCOMPARE(t("=SUBSTITUTE(\"a-b-c\",\"-\",\"+\",2)"), QStringLiteral("a-b+c"));
		QCOMPARE(t("=FIND(\"n\",\"banana\")"), QStringLiteral("3"));
		QCOMPARE(t("=PROPER(\"hello wORLD\")"), QStringLiteral("Hello World"));
		QCOMPARE(t("=ROUND(2.345,2)"), QStringLiteral("2.35"));
		QCOMPARE(t("=ROUNDDOWN(-2.7,0)"), QStringLiteral("-2"));
		QCOMPARE(t("=MOD(-7,3)"), QStringLiteral("2"));
		QCOMPARE(t("=MEDIAN(C1:C4)"), QStringLiteral("2.5"));
		QCOMPARE(t("=LARGE(C1:C4,2)"), QStringLiteral("3"));
		QCOMPARE(t("=RANK(3,C1:C4)"), QStringLiteral("2"));
		QCOMPARE(t("=TEXT(1234.5,\"#,##0.0\")"), QStringLiteral("1,234.5"));
		QCOMPARE(t("=TEXT(DATE(2024,2,29),\"yyyy-mm-dd\")"), QStringLiteral("2024-02-29"));
		QCOMPARE(t("=DATEDIF(DATE(2020,1,15),DATE(2024,3,1),\"Y\")"), QStringLiteral("4"));
		QCOMPARE(t("=TEXT(EOMONTH(DATE(2024,1,10),1),\"yyyy-mm-dd\")"), QStringLiteral("2024-02-29"));
		QCOMPARE(t("=WEEKDAY(DATE(2024,3,1))"), QStringLiteral("6")); // a Friday
		QCOMPARE(t("=ROUND(PMT(0.05/12,360,200000),2)"), QStringLiteral("-1073.64"));
		QCOMPARE(t("=ROUND(STDEV(C1:C4),4)"), QStringLiteral("1.291"));
		QCOMPARE(t("=ROWS(A1:C4)*COLUMNS(A1:C4)"), QStringLiteral("12"));
		QCOMPARE(t("=CHOOSE(2,\"x\",\"y\",\"z\")"), QStringLiteral("y"));
		QCOMPARE(t("=SUM(INDIRECT(\"C1:C2\"))"), QStringLiteral("3"));
		QCOMPARE(t("=SUM(C:C)"), QStringLiteral("10"));
	}

	void dependenciesAndCycles()
	{
		Workbook wb = book({ { QStringLiteral("A1"), QStringLiteral("=B1*2") }, { QStringLiteral("B1"), QStringLiteral("=C1+1") }, { QStringLiteral("C1"), QStringLiteral("4") },
			{ QStringLiteral("D1"), QStringLiteral("=D2") }, { QStringLiteral("D2"), QStringLiteral("=D1") } });
		QCOMPARE(shown(wb, QStringLiteral("A1")), QStringLiteral("10"));
		QCOMPARE(shown(wb, QStringLiteral("D1")), QStringLiteral("#CIRC!"));
		// A long chain deeper than the evaluator's stack budget still finishes.
		Workbook chain = makeNew();
		for (int r = 0; r < 3000; ++r) {
			Cell c;
			c.input = r == 0 ? QStringLiteral("1") : QStringLiteral("=A%1+1").arg(r);
			c.value = r == 0 ? Value::num(1) : Value();
			chain.sheets[0].cells.insert(key(r, 0), c);
		}
		recalculate(chain);
		QCOMPARE(chain.sheets[0].cell(2999, 0)->value.number, 3000.0);
		// Sheet references.
		Workbook two = makeNew();
		Sheet second;
		second.name = QStringLiteral("My Data");
		Cell v;
		v.input = QStringLiteral("7");
		v.value = Value::num(7);
		second.cells.insert(key(0, 0), v);
		two.sheets << second;
		Cell f;
		f.input = QStringLiteral("='My Data'!A1*3");
		two.sheets[0].cells.insert(key(0, 0), f);
		recalculate(two);
		QCOMPARE(two.sheets[0].cell(0, 0)->value.number, 21.0);
	}

	void rewriting()
	{
		QCOMPARE(shiftFormula(QStringLiteral("=A1+$B$2+B$3+$C4"), 2, 1), QStringLiteral("=B3+$B$2+C$3+$C6"));
		QCOMPARE(shiftFormula(QStringLiteral("=SUM(A1:A3)"), 1, 0), QStringLiteral("=SUM(A2:A4)"));
		QCOMPARE(shiftFormula(QStringLiteral("=A1"), -1, 0), QStringLiteral("=#REF!"));
		QCOMPARE(shiftFormula(QStringLiteral("=\"A1\"&A1"), 1, 0), QStringLiteral("=\"A1\"&A2"));
		Workbook wb = book({ { QStringLiteral("A1"), QStringLiteral("1") }, { QStringLiteral("A2"), QStringLiteral("2") }, { QStringLiteral("A3"), QStringLiteral("3") },
			{ QStringLiteral("B1"), QStringLiteral("=SUM(A1:A3)") }, { QStringLiteral("B2"), QStringLiteral("=A2") } });
		adjustReferences(wb, QStringLiteral("Sheet1"), true, 1, -1); // delete row 2
		QCOMPARE(wb.sheets[0].cell(0, 1)->input, QStringLiteral("=SUM(A1:A2)"));
		QCOMPARE(wb.sheets[0].cell(1, 1)->input, QStringLiteral("=#REF!"));
		adjustReferences(wb, QStringLiteral("Sheet1"), false, 0, 2); // insert two columns before A
		QCOMPARE(wb.sheets[0].cell(0, 1)->input, QStringLiteral("=SUM(C1:C2)"));
	}

	void sorting()
	{
		Workbook wb = book({ { QStringLiteral("A1"), QStringLiteral("Name") }, { QStringLiteral("A2"), QStringLiteral("pear") }, { QStringLiteral("A3"), QStringLiteral("apple") },
			{ QStringLiteral("A4"), QStringLiteral("fig") }, { QStringLiteral("B2"), QStringLiteral("3") }, { QStringLiteral("B3"), QStringLiteral("1") },
			{ QStringLiteral("B4"), QStringLiteral("2") } });
		sortRange(wb.sheets[0], QRect(0, 0, 2, 4), 0, true, true);
		QCOMPARE(shown(wb, QStringLiteral("A1")), QStringLiteral("Name"));
		QCOMPARE(shown(wb, QStringLiteral("A2")), QStringLiteral("apple"));
		QCOMPARE(shown(wb, QStringLiteral("B2")), QStringLiteral("1"));
		QCOMPARE(shown(wb, QStringLiteral("A4")), QStringLiteral("pear"));
	}

	void xlsxRoundTrip()
	{
		Workbook wb = book({ { QStringLiteral("A1"), QStringLiteral("Item") }, { QStringLiteral("B1"), QStringLiteral("Price") }, { QStringLiteral("A2"), QStringLiteral("Tea & cake") },
			{ QStringLiteral("B2"), QStringLiteral("4.5") }, { QStringLiteral("A3"), QStringLiteral("Coffee") }, { QStringLiteral("B3"), QStringLiteral("3") },
			{ QStringLiteral("B4"), QStringLiteral("=SUM(B2:B3)") }, { QStringLiteral("C4"), QStringLiteral("=B4>5") } });
		Style bold;
		bold.bold = true;
		bold.background = QColor(255, 242, 204);
		bold.numberFormat = QStringLiteral("$#,##0.00");
		wb.sheets[0].cells[key(3, 1)].style = wb.styleIndex(bold);
		wb.sheets[0].colWidths.insert(0, 150);
		wb.sheets[0].merges << QRect(0, 5, 3, 1);
		wb.sheets[0].frozenRows = 1;
		Sheet extra;
		extra.name = QStringLiteral("Summary");
		Cell link;
		link.input = QStringLiteral("=Sheet1!B4*2");
		extra.cells.insert(key(0, 0), link);
		wb.sheets << extra;
		recalculate(wb);
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("book.xlsx"));
		QString error;
		QVERIFY2(Sheets::save(path, wb, &error), qPrintable(error));
		keep(path);
		// The package is a valid ZIP with the parts Excel needs.
		Zip::Archive zip;
		QVERIFY(zip.open(path, &error));
		for (const char *part : { "[Content_Types].xml", "xl/workbook.xml", "xl/styles.xml", "xl/sharedStrings.xml", "xl/worksheets/sheet1.xml", "xl/worksheets/sheet2.xml" }) {
			QVERIFY2(zip.contains(QString::fromLatin1(part)), part);
		}
		Workbook back;
		QStringList warnings;
		bool native = false;
		QVERIFY2(Sheets::open(path, &back, &warnings, &native, &error), qPrintable(error));
		QVERIFY(native);
		QCOMPARE(back.sheets.size(), 2);
		QCOMPARE(back.sheets[1].name, QStringLiteral("Summary"));
		QCOMPARE(back.sheets[0].cell(1, 0)->value.text, QStringLiteral("Tea & cake"));
		QCOMPARE(back.sheets[0].cell(3, 1)->input, QStringLiteral("=SUM(B2:B3)"));
		QCOMPARE(back.sheets[0].cell(3, 1)->value.number, 7.5);
		const Style st = back.styles.value(back.sheets[0].cell(3, 1)->style);
		QVERIFY(st.bold);
		QCOMPARE(st.background, QColor(255, 242, 204));
		QCOMPARE(st.numberFormat, QStringLiteral("$#,##0.00"));
		QCOMPARE(back.sheets[0].cell(3, 2)->value.type, Value::Bool);
		QCOMPARE(back.sheets[1].cell(0, 0)->value.number, 15.0);
		QCOMPARE(back.sheets[0].merges.size(), 1);
		QCOMPARE(back.sheets[0].frozenRows, 1);
		QVERIFY(qAbs(back.sheets[0].colWidths.value(0) - 150) <= 1);
	}

	void csv()
	{
		Sheet s;
		QVERIFY(readCsv(QByteArray("name,qty\n\"Smith, J\",3\n\"say \"\"hi\"\"\",=1+1\n"), QLatin1Char(','), &s));
		QCOMPARE(s.cell(1, 0)->value.text, QStringLiteral("Smith, J"));
		QCOMPARE(s.cell(1, 1)->value.number, 3.0);
		QCOMPARE(s.cell(2, 0)->value.text, QStringLiteral("say \"hi\""));
		QVERIFY(!s.cell(2, 1)->isFormula()); // CSV never runs formulas
		const QByteArray out = toCsv(s, QLatin1Char(','));
		QVERIFY(out.contains("\"Smith, J\""));
		QVERIFY(out.contains("\"say \"\"hi\"\"\""));
	}

	void docxRoundTrip()
	{
		QTextDocument doc;
		QTextCursor c(&doc);
		c.insertText(QStringLiteral("Report"));
		DocxIO::applyStyle(&doc, 0, QStringLiteral("title"));
		QTextBlockFormat bf;
		bf.setAlignment(Qt::AlignHCenter);
		QTextCharFormat plain;
		plain.setFontWeight(QFont::Normal);
		plain.setFontPointSize(11);
		c.insertBlock(bf, plain);
		QTextCharFormat bold = plain;
		bold.setFontWeight(QFont::Bold);
		bold.setForeground(QColor(0xc0, 0x00, 0x00));
		c.insertText(QStringLiteral("Bold red"), bold);
		c.insertText(QStringLiteral(" and normal, 한글 & <tags>"), plain);
		c.insertBlock(QTextBlockFormat(), plain);
		QTextListFormat lf;
		lf.setStyle(QTextListFormat::ListDecimal);
		c.createList(lf);
		c.insertText(QStringLiteral("first"));
		c.insertBlock();
		c.insertText(QStringLiteral("second"));
		c.insertBlock(QTextBlockFormat(), plain);
		if (c.currentList()) {
			c.currentList()->remove(c.block());
		}
		QTextCharFormat link = plain;
		link.setAnchor(true);
		link.setAnchorHref(QStringLiteral("https://example.com/?a=1&b=2"));
		c.insertText(QStringLiteral("a link"), link);
		c.insertBlock(QTextBlockFormat(), plain);
		QTextTable *t = c.insertTable(2, 3);
		t->cellAt(0, 0).firstCursorPosition().insertText(QStringLiteral("r1c1"));
		t->cellAt(1, 2).firstCursorPosition().insertText(QStringLiteral("r2c3"));
		t->mergeCells(0, 1, 1, 2);
		QImage img(20, 10, QImage::Format_ARGB32);
		img.fill(Qt::blue);
		doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("docx-media/x.png")), img);
		QTextCursor end(&doc);
		end.movePosition(QTextCursor::End);
		QTextImageFormat imf;
		imf.setName(QStringLiteral("docx-media/x.png"));
		imf.setWidth(40);
		imf.setHeight(20);
		end.insertImage(imf);

		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("doc.docx"));
		QString error;
		QVERIFY2(DocxIO::save(doc, path, &error), qPrintable(error));
		keep(path);
		Zip::Archive zip;
		QVERIFY(zip.open(path, &error));
		QVERIFY(zip.contains(QStringLiteral("word/document.xml")));
		QVERIFY(zip.contains(QStringLiteral("word/media/image1.png")));
		const QByteArray body = zip.read(QStringLiteral("word/document.xml"), &error);
		QVERIFY(body.contains("Heading") || body.contains("Title"));
		QVERIFY(body.contains("&lt;tags&gt;"));
		QVERIFY(body.contains("w:gridSpan w:val=\"2\""));

		QTextDocument back;
		QStringList warnings;
		QVERIFY2(DocxIO::load(path, &back, &warnings, &error), qPrintable(error));
		const QString text = back.toPlainText();
		QVERIFY(text.startsWith(QStringLiteral("Report")));
		QVERIFY(text.contains(QStringLiteral("Bold red and normal, 한글 & <tags>")));
		QCOMPARE(DocxIO::styleOf(&back, 0), QStringLiteral("title"));
		// Formatting came back.
		bool sawBold = false, sawList = false, sawLink = false, sawTable = false, sawImage = false, sawCenter = false;
		for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
			if (b.textList() && b.textList()->format().style() == QTextListFormat::ListDecimal) sawList = true;
			if (b.blockFormat().alignment() & Qt::AlignHCenter) sawCenter = true;
			for (auto it = b.begin(); !it.atEnd(); ++it) {
				const QTextCharFormat f = it.fragment().charFormat();
				if (it.fragment().text().contains(QLatin1String("Bold red")) && f.fontWeight() >= QFont::Bold && f.foreground().color() == QColor(0xc0, 0, 0)) sawBold = true;
				if (f.anchorHref() == QLatin1String("https://example.com/?a=1&b=2")) sawLink = true;
				if (f.isImageFormat()) sawImage = true;
			}
		}
		for (QTextFrame *f : back.rootFrame()->childFrames()) {
			if (auto *table = qobject_cast<QTextTable *>(f)) {
				sawTable = table->rows() == 2 && table->columns() == 3 && table->cellAt(0, 1).columnSpan() == 2;
			}
		}
		QVERIFY(sawBold);
		QVERIFY(sawCenter);
		QVERIFY(sawList);
		QVERIFY(sawLink);
		QVERIFY(sawTable);
		QVERIFY(sawImage);
	}

	void scenes()
	{
		using namespace Scene3D;
		Scene scene;
		Object cube = makePrimitive(Primitive::Cube);
		cube.position = QVector3D(1, 2, 3);
		cube.rotation = QVector3D(0, 90, 0);
		cube.color = QColor(200, 30, 30);
		scene.objects << cube << makePrimitive(Primitive::Sphere, 12);
		QCOMPARE(scene.objects[0].mesh.triangles.size(), 12);
		// GLB out and back: same objects, positions and triangle counts.
		Scene back;
		QString error;
		QVERIFY2(parseGlb(toGlb(scene), &back, &error), qPrintable(error));
		QCOMPARE(back.objects.size(), 2);
		QCOMPARE(back.objects[0].mesh.triangles.size(), 12);
		QVector3D mn, mx;
		QVERIFY(back.bounds(&mn, &mx));
		QVERIFY(std::fabs((mn + mx).x() / 2 - 0.25f) < 0.6f);
		QVERIFY(std::fabs(back.objects[0].position.y() - 2) < 1e-3);
		QVERIFY(qAbs(back.objects[0].color.red() - 200) <= 2);
		// .ryscene3d keeps the transform as it is.
		Scene again;
		QVERIFY(fromJson(toJson(scene), &again, &error));
		QCOMPARE(again.objects[0].rotation, QVector3D(0, 90, 0));
		// glTF with an embedded buffer, written by save().
		QTemporaryDir dir;
		QVERIFY2(save(dir.filePath(QStringLiteral("s.gltf")), scene, &error), qPrintable(error));
		QVERIFY(save(dir.filePath(QStringLiteral("scene.glb")), scene, &error));
		keep(dir.filePath(QStringLiteral("scene.glb")));
		Scene fromGltf;
		QVERIFY2(load(dir.filePath(QStringLiteral("s.gltf")), &fromGltf, &error), qPrintable(error));
		QCOMPARE(fromGltf.objects.size(), 2);
		// OBJ with groups → objects.
		QVERIFY(save(dir.filePath(QStringLiteral("s.obj")), scene, &error));
		Scene fromObj;
		QVERIFY2(load(dir.filePath(QStringLiteral("s.obj")), &fromObj, &error), qPrintable(error));
		QCOMPARE(fromObj.objects.size(), 2);
		QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("s.mtl"))));
		// STL and PLY.
		QVERIFY(save(dir.filePath(QStringLiteral("s.stl")), scene, &error));
		QVERIFY(save(dir.filePath(QStringLiteral("s.ply")), scene, &error));
		Scene fromStl;
		QVERIFY(load(dir.filePath(QStringLiteral("s.stl")), &fromStl, &error));
		QCOMPARE(fromStl.objects.first().mesh.triangles.size(), scene.objects[0].mesh.triangles.size() + scene.objects[1].mesh.triangles.size());
		// Rendering picks the object under a pixel.
		Camera cam;
		cam.fit(scene);
		QList<int> ids;
		const QImage img = render(scene, QSize(200, 150), cam, { 0 }, Qt::white, Qt::yellow, &ids);
		QCOMPARE(ids.size(), 200 * 150);
		QVERIFY(ids.contains(0));
		QVERIFY(ids.contains(1));
		QVERIFY(!img.isNull());
	}

	void fbx()
	{
		const QByteArray ascii = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXVersion: 7400
}
Objects:  {
	Geometry: 100, "Geometry::Box", "Mesh" {
		Vertices: *12 {
			a: 0,0,0,1,0,0,1,1,0,0,1,0
		}
		PolygonVertexIndex: *4 {
			a: 0,1,2,-4
		}
	}
	Model: 200, "Model::Box", "Mesh" {
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",10,0,0
		}
	}
	Material: 300, "Material::Red", "" {
		Properties70:  {
			P: "DiffuseColor", "Color", "", "A",1,0,0
		}
	}
}
Connections:  {
	C: "OO",100,200
	C: "OO",300,200
	C: "OO",200,0
}
)";
		Scene3D::Scene s;
		QString error;
		QVERIFY2(Scene3D::parseFbx(ascii, &s, &error), qPrintable(error));
		QCOMPARE(s.objects.size(), 1);
		QCOMPARE(s.objects[0].name, QStringLiteral("Box"));
		QCOMPARE(s.objects[0].mesh.triangles.size(), 2);
		QVERIFY(std::fabs(s.objects[0].position.x() - 10.5f) < 1e-4); // the quad's middle, moved by 10
		QCOMPARE(s.objects[0].color, QColor(255, 0, 0));

		// Binary FBX 7.4: the same quad, the vertices zlib-compressed.
		const auto u32 = [](QByteArray &b, quint32 v) { char c[4]; qToLittleEndian(v, c); b.append(c, 4); };
		const auto longProp = [](qint64 v) { QByteArray b(1, 'L'); char c[8]; qToLittleEndian(v, c); b.append(c, 8); return b; };
		const auto strProp = [&](const QByteArray &str) { QByteArray b(1, 'S'); u32(b, quint32(str.size())); return b + str; };
		const auto doubleArray = [&](const QList<double> &v) {
			QByteArray raw;
			for (double d : v) { char c[8]; qToLittleEndian(d, c); raw.append(c, 8); }
			const QByteArray z = qCompress(raw).mid(4); // zlib stream without Qt's size prefix
			QByteArray b(1, 'd');
			u32(b, quint32(v.size())); u32(b, 1); u32(b, quint32(z.size()));
			return b + z;
		};
		const auto intArray = [&](const QList<int> &v) {
			QByteArray b(1, 'i');
			u32(b, quint32(v.size())); u32(b, 0); u32(b, quint32(v.size() * 4));
			for (int i : v) { char c[4]; qToLittleEndian(qint32(i), c); b.append(c, 4); }
			return b;
		};
		// A node record: end offset, property count, property bytes, name, properties, children,
		// and a null record after children.
		std::function<void(QByteArray &, const QByteArray &, const QList<QByteArray> &, const std::function<void(QByteArray &)> &)> node;
		node = [&](QByteArray &out, const QByteArray &name, const QList<QByteArray> &props, const std::function<void(QByteArray &)> &children) {
			const qsizetype start = out.size();
			out.append(QByteArray(12, 0));
			out.append(char(name.size()));
			out += name;
			qsizetype propBytes = 0;
			for (const QByteArray &p : props) {
				out += p;
				propBytes += p.size();
			}
			if (children) {
				children(out);
				out.append(QByteArray(13, 0));
			}
			qToLittleEndian(quint32(out.size()), out.data() + start);
			qToLittleEndian(quint32(props.size()), out.data() + start + 4);
			qToLittleEndian(quint32(propBytes), out.data() + start + 8);
		};
		QByteArray binary("Kaydara FBX Binary  ", 20);
		binary.append(char(0)).append(char(0x1a)).append(char(0));
		u32(binary, 7400);
		node(binary, "Objects", {}, [&](QByteArray &o) {
			node(o, "Geometry", { longProp(1), strProp(QByteArray("Box\0\1Geometry", 13)), strProp("Mesh") }, [&](QByteArray &g) {
				node(g, "Vertices", { doubleArray({ 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 }) }, nullptr);
				node(g, "PolygonVertexIndex", { intArray({ 0, 1, 2, -4 }) }, nullptr);
			});
		});
		binary.append(QByteArray(13, 0));
		Scene3D::Scene b;
		QVERIFY2(Scene3D::parseFbx(binary, &b, &error), qPrintable(error));
		QCOMPARE(b.objects.size(), 1);
		QCOMPARE(b.objects[0].mesh.triangles.size(), 2);
		QCOMPARE(b.objects[0].name, QStringLiteral("Box"));
	}

	void drawings()
	{
		Dxf::Drawing d;
		d.layers = { QStringLiteral("0"), QStringLiteral("Walls") };
		d.layerColors.insert(QStringLiteral("Walls"), 1);
		Dxf::Entity line;
		line.kind = Dxf::Entity::Line;
		line.points = { QPointF(0, 0), QPointF(10, 0) };
		line.layer = QStringLiteral("Walls");
		Dxf::Entity circle;
		circle.kind = Dxf::Entity::Circle;
		circle.center = QPointF(5, 5);
		circle.radius = 2;
		Dxf::Entity poly;
		poly.kind = Dxf::Entity::Polyline;
		poly.points = { QPointF(0, 0), QPointF(4, 0), QPointF(4, 3) };
		poly.closed = true;
		Dxf::Entity text;
		text.kind = Dxf::Entity::Text;
		text.points = { QPointF(1, 1) };
		text.text = QStringLiteral("Room 1");
		text.height = 0.5;
		Dxf::Entity arc;
		arc.kind = Dxf::Entity::Arc;
		arc.center = QPointF(0, 0);
		arc.radius = 3;
		arc.startAngle = 0;
		arc.endAngle = 90;
		d.entities = { line, circle, poly, text, arc };
		QCOMPARE(Dxf::length(line), 10.0);
		QCOMPARE(Dxf::area(poly), 6.0);
		QVERIFY(std::fabs(Dxf::length(arc) - 3 * M_PI / 2) < 1e-9);
		QVERIFY(Dxf::distance(circle, QPointF(7, 5)) < 1e-9);
		QVERIFY(Dxf::distance(line, QPointF(5, 1)) - 1 < 1e-9);
		Dxf::Entity moved = line;
		Dxf::rotate(moved, QPointF(0, 0), 90);
		QVERIFY(std::fabs(moved.points[1].y() - 10) < 1e-9);
		Dxf::Entity mirrored = arc;
		Dxf::mirror(mirrored, QPointF(0, 0), QPointF(0, 1)); // across the y axis
		QVERIFY(std::fabs(mirrored.startAngle - 90) < 1e-9 && std::fabs(mirrored.endAngle - 180) < 1e-9);
		// Written as R12 and read back by the viewer's parser.
		Dxf::Drawing back;
		QString error;
		QVERIFY2(Dxf::parse(Dxf::write(d), &back, &error), qPrintable(error));
		{
			QTemporaryDir tmp;
			const QString dxf = tmp.filePath(QStringLiteral("plan.dxf"));
			QVERIFY(Dxf::save(dxf, d, &error));
			keep(dxf);
		}
		QCOMPARE(back.entities.size(), 5);
		QCOMPARE(back.entities[0].layer, QStringLiteral("Walls"));
		QCOMPARE(back.layerColors.value(QStringLiteral("Walls")), 1);
		QCOMPARE(back.entities[2].kind, Dxf::Entity::Polyline);
		QVERIFY(back.entities[2].closed);
		QCOMPARE(back.entities[3].text, QStringLiteral("Room 1"));
		QCOMPARE(Dxf::dwgVersion("AC1032xxxx"), QStringLiteral("AutoCAD 2018–2025"));
	}

	void slidesRoundTrip()
	{
		using Slides::Presentation; using Slides::Slide; using Slides::Element;
		Presentation p = Slides::makeNew();
		p.slides[0].elements[0].setPlain(QStringLiteral("Hello & <world>"));
		p.slides[0].elements[0].paragraphs[0].runs[0].bold = true;
		p.slides[0].elements[0].paragraphs[0].runs[0].color = QColor(0xc0, 0, 0);
		p.slides[0].background = QColor(0x10, 0x20, 0x30);
		Slide two = Slides::makeSlide(QStringLiteral("titleContent"), p.size);
		Element shape;
		shape.kind = Element::Shape;
		shape.shape = QStringLiteral("ellipse");
		shape.rect = QRectF(100, 200, 300, 150);
		shape.fill = QColor(0x43, 0x72, 0xc4);
		shape.rotation = 30;
		two.elements << shape;
		Element pic;
		pic.kind = Element::Image;
		QImage img(16, 16, QImage::Format_ARGB32);
		img.fill(Qt::red);
		QBuffer buf(&pic.image);
		buf.open(QIODevice::WriteOnly);
		img.save(&buf, "PNG");
		pic.rect = QRectF(900, 400, 200, 200);
		two.elements << pic;
		two.transition = QStringLiteral("fade");
		p.slides << two;
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("deck.pptx"));
		QString error;
		QVERIFY2(Slides::save(path, p, &error), qPrintable(error));
		keep(path);
		Zip::Archive zip;
		QVERIFY(zip.open(path, &error));
		for (const char *part : { "ppt/presentation.xml", "ppt/slideMasters/slideMaster1.xml", "ppt/slideLayouts/slideLayout1.xml", "ppt/theme/theme1.xml",
				 "ppt/slides/slide1.xml", "ppt/slides/slide2.xml", "ppt/media/image1.png" }) {
			QVERIFY2(zip.contains(QString::fromLatin1(part)), part);
		}
		// Every XML part is well-formed.
		for (const Zip::Entry &e : zip.entries()) {
			if (e.name.endsWith(QLatin1String(".xml")) || e.name.endsWith(QLatin1String(".rels"))) {
				QDomDocument d;
				QVERIFY2(bool(d.setContent(zip.read(e.name, &error))), qPrintable(e.name));
			}
		}
		Presentation back;
		bool native = false;
		QVERIFY2(Slides::open(path, &back, &native, &error), qPrintable(error));
		QCOMPARE(back.slides.size(), 2);
		QCOMPARE(back.size, QSize(1280, 720));
		QCOMPARE(back.slides[0].background, QColor(0x10, 0x20, 0x30));
		QCOMPARE(back.slides[0].elements[0].plain(), QStringLiteral("Hello & <world>"));
		QVERIFY(back.slides[0].elements[0].paragraphs[0].runs[0].bold);
		QCOMPARE(back.slides[0].elements[0].paragraphs[0].runs[0].color, QColor(0xc0, 0, 0));
		const Element &e = back.slides[1].elements[2];
		QCOMPARE(e.kind, Element::Shape);
		QCOMPARE(e.shape, QStringLiteral("ellipse"));
		QVERIFY(std::fabs(e.rect.x() - 100) < 0.5 && std::fabs(e.rect.width() - 300) < 0.5);
		QVERIFY(std::fabs(e.rotation - 30) < 0.01);
		QCOMPARE(back.slides[1].elements[3].kind, Element::Image);
		QImage again;
		QVERIFY(again.loadFromData(back.slides[1].elements[3].image));
		QCOMPARE(again.pixelColor(3, 3), QColor(Qt::red));
		QVERIFY(back.slides[1].elements[1].paragraphs[0].bullet);
		// PDF and Markdown.
		QVERIFY(Slides::save(dir.filePath(QStringLiteral("deck.pdf")), p, &error));
		QVERIFY(QFileInfo(dir.filePath(QStringLiteral("deck.pdf"))).size() > 1000);
		QVERIFY(Slides::toMarkdown(p).contains(QStringLiteral("## 1. Hello & <world>")));
		// Rendering.
		const QImage shot = Slides::render(back.slides[0], back.size, 320);
		QCOMPARE(shot.size(), QSize(320, 180));
		QCOMPARE(shot.pixelColor(2, 2), QColor(0x10, 0x20, 0x30));
	}

	// Real Word / Excel / PowerPoint 97–2003 files from a folder (RYTE_LEGACY_SAMPLES): each must open
	// with text. Skipped when the folder is not given (the files are not ours to ship).
	void legacySamples()
	{
		const QString folder = qEnvironmentVariable("RYTE_LEGACY_SAMPLES");
		if (folder.isEmpty()) {
			QSKIP("Set RYTE_LEGACY_SAMPLES to a folder of .doc / .xls / .ppt files");
		}
		const QFileInfoList files = QDir(folder).entryInfoList({ QStringLiteral("*.doc"), QStringLiteral("*.xls"), QStringLiteral("*.ppt") }, QDir::Files);
		QVERIFY(!files.isEmpty());
		for (const QFileInfo &f : files) {
			QString error, text;
			const QString suffix = f.suffix().toLower();
			if (suffix == QLatin1String("doc")) {
				Office::TextDocument d;
				QVERIFY2(Office::readDoc(f.filePath(), &d, &error), qPrintable(f.fileName() + QStringLiteral(": ") + error));
				text = Office::toMarkdown(d);
			} else if (suffix == QLatin1String("xls")) {
				QList<Office::Sheet> sheets;
				QVERIFY2(Office::readXls(f.filePath(), &sheets, &error), qPrintable(f.fileName() + QStringLiteral(": ") + error));
				for (const Office::Sheet &s : sheets) text += s.name + QLatin1Char('\n') + Office::toCsv(s);
			} else {
				QList<Office::Slide> slides;
				QVERIFY2(Office::readPpt(f.filePath(), &slides, &error), qPrintable(f.fileName() + QStringLiteral(": ") + error));
				for (const Office::Slide &s : slides) text += s.paragraphs.join(QLatin1Char('\n')) + QLatin1Char('\n');
			}
			QVERIFY2(text.trimmed().size() > 20, qPrintable(f.fileName()));
			std::fprintf(stderr, "[legacy] %s: %lld characters\n%s\n", qPrintable(f.fileName()), qint64(text.size()), qPrintable(text.left(600)));
		}
	}

	void photo()
	{
		QImage img(40, 30, QImage::Format_ARGB32);
		img.fill(QColor(100, 150, 200));
		const QRegion all(0, 0, 40, 30);
		QImage lv = img;
		PhotoOps::levels(lv, all, 100, 200, 1.0, 0, 255);
		QCOMPARE(lv.pixelColor(5, 5), QColor(0, 128, 255));
		QImage ex = img;
		PhotoOps::exposure(ex, all, 1);
		QVERIFY(ex.pixelColor(5, 5).red() > 100);
		QImage hs = img;
		PhotoOps::hueSaturation(hs, all, 0, -100, 0);
		QCOMPARE(hs.pixelColor(5, 5).red(), hs.pixelColor(5, 5).blue());
		const QList<int> identity = PhotoOps::curveTable({ QPointF(0, 0), QPointF(128, 128), QPointF(255, 255) });
		for (int i : { 0, 50, 128, 200, 255 }) QCOMPARE(identity[i], i);
		const QList<int> lift = PhotoOps::curveTable({ QPointF(0, 0), QPointF(128, 180), QPointF(255, 255) });
		QVERIFY(lift[128] == 180 && lift[64] > 64);
		for (int i = 1; i < 256; ++i) QVERIFY(lift[i] >= lift[i - 1]);
		QImage part = img;
		PhotoOps::threshold(part, QRegion(0, 0, 10, 10), 128);
		QCOMPARE(part.pixelColor(2, 2), QColor(255, 255, 255));
		QCOMPARE(part.pixelColor(20, 20), QColor(100, 150, 200));
		QImage edge(20, 20, QImage::Format_ARGB32);
		edge.fill(Qt::black);
		for (int y = 0; y < 20; ++y) for (int x = 10; x < 20; ++x) edge.setPixelColor(x, y, Qt::white);
		PhotoOps::gaussianBlur(edge, QRegion(0, 0, 20, 20), 2);
		QVERIFY(edge.pixelColor(9, 10).red() > 40 && edge.pixelColor(9, 10).red() < 215);
		QImage speck(9, 9, QImage::Format_ARGB32);
		speck.fill(Qt::gray);
		speck.setPixelColor(4, 4, Qt::white);
		PhotoOps::median(speck, QRegion(0, 0, 9, 9), 1);
		QCOMPARE(speck.pixelColor(4, 4), QColor(Qt::gray));
		QImage hole(30, 30, QImage::Format_ARGB32);
		hole.fill(QColor(80, 80, 80));
		for (int y = 10; y < 20; ++y) for (int x = 10; x < 20; ++x) hole.setPixelColor(x, y, Qt::red);
		PhotoOps::heal(hole, QRegion(10, 10, 10, 10));
		QVERIFY(std::abs(hole.pixelColor(15, 15).red() - 80) <= 2 && std::abs(hole.pixelColor(15, 15).green() - 80) <= 2);
		QImage g(100, 10, QImage::Format_ARGB32);
		g.fill(Qt::transparent);
		PhotoOps::gradient(g, QRegion(0, 0, 100, 10), Qt::black, Qt::white, 0, false);
		QVERIFY(g.pixelColor(2, 5).red() < 20 && g.pixelColor(97, 5).red() > 235);
		const auto h = PhotoOps::histogram(img, all);
		QCOMPARE(h[0][100], 1200);
		QCOMPARE(PhotoOps::resized(img, 400, 300, true).size(), QSize(400, 300));
		QCOMPARE(PhotoOps::resized(img, 4, 3, true).pixelColor(1, 1), QColor(100, 150, 200));
		QVERIFY(!PhotoOps::renderText(QStringLiteral("Hi \uD55C\uAE00"), QFont(), Qt::red, true).isNull());
	}

	void zipWriter()
	{
		Zip::Writer w;
		const QByteArray big(100000, 'x');
		w.add(QStringLiteral("a.txt"), QByteArray("hello"));
		w.add(QStringLiteral("dir/b.bin"), big);
		const QByteArray data = w.finish();
		QVERIFY(data.size() < 2000); // deflated
		Zip::Archive a;
		QString error;
		QVERIFY(a.openData(data, &error));
		QCOMPARE(a.read(QStringLiteral("a.txt"), &error), QByteArray("hello"));
		QCOMPARE(a.read(QStringLiteral("dir/b.bin"), &error), big);
	}
};

QTEST_MAIN(TestOffice)
#include "tst_office.moc"
