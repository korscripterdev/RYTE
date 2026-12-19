// Memory scanner core: typed encode/decode, aligned first-scan, rescan keep rules.
#include "reverse/MemoryScan.h"
#include "reverse/PointerScan.h"
#include "debug/MemoryResponse.h"

#include <QTest>

using namespace MemoryScan;

class TestMemoryScan : public QObject
{
	Q_OBJECT
private slots:
	void preciseInt64AndValidation()
	{
		const auto large = parse(Type::I64, "9007199254740993");
		QCOMPARE(format(Type::I64, large), QStringLiteral("9007199254740993"));
		QCOMPARE(format(Type::I64, parse(Type::I64,"9223372036854775807")), QStringLiteral("9223372036854775807"));
		QCOMPARE(format(Type::I64, parse(Type::I64,"-9223372036854775808")), QStringLiteral("-9223372036854775808"));
		QVERIFY(parse(Type::I64,"9223372036854775808").isEmpty());
		QVERIFY(parse(Type::I32,"2147483648").isEmpty());
		QVERIFY(parse(Type::I32,"1.5").isEmpty());
		QVERIFY(parse(Type::F32,"1e100").isEmpty());
		QVERIFY(parse(Type::F64,"nan").isEmpty());
		const auto previous = parse(Type::I64,"9007199254740992");
		QVERIFY(keep(Compare::Increased,Type::I64,previous,large));
		QVERIFY(!keep(Compare::Exact,Type::I64,previous,previous,large));
		QCOMPARE(first(0x1000,previous+large,Type::I64,large), QList<quint64>{0x1008});
		QCOMPARE(first(0x1001,QByteArray(3,'\0')+encode(Type::I32,42),Type::I32,42), QList<quint64>{0x1004});
	}
	void floatRescanAndUnreadableData()
	{
		const auto value = parse(Type::F32,"0.1");
		QVERIFY(keep(Compare::Exact,Type::F32,value,value,parse(Type::F32,"0.1")));
		QVERIFY(!keep(Compare::Exact,Type::I32,encode(Type::I32,0),{},encode(Type::I32,0)));
		QByteArray bytes;
		QJsonObject body{{"address","0x1000"},{"data",QString::fromLatin1(value.toBase64())},{"unreadableBytes",4}};
		QVERIFY(DebugMemory::read(body,0x1000,8,&bytes)); QCOMPARE(bytes,value);
		QVERIFY(!DebugMemory::read(body,0x1004,8,&bytes));
		body["data"] = "%%%"; QVERIFY(!DebugMemory::read(body,0x1000,8,&bytes));
		QVERIFY(!DebugMemory::wrote({{"bytesWritten",2}},4));
		QVERIFY(!DebugMemory::wrote({{"offset",1},{"bytesWritten",4}},4));
		QVERIFY(DebugMemory::wrote({},4)); // DAP allows an empty response when allowPartial=false
	}
	void encodeDecodeRoundTrips()
	{
		QCOMPARE(valueAt(encode(Type::I32, 1234), 0, Type::I32), 1234.0);
		QCOMPARE(valueAt(encode(Type::I64, 5000000000.0), 0, Type::I64), 5000000000.0);
		QCOMPARE(valueAt(encode(Type::F32, 1.5), 0, Type::F32), 1.5);
		QCOMPARE(valueAt(encode(Type::F64, 3.25), 0, Type::F64), 3.25);
		QCOMPARE(size(Type::I32), 4);
		QCOMPARE(size(Type::F64), 8);
	}

	void firstScanFindsAlignedHits()
	{
		// three int32s: 100, 42, 42 at offsets 0,4,8
		QByteArray buf = encode(Type::I32, 100) + encode(Type::I32, 42) + encode(Type::I32, 42);
		const auto hits = first(0x1000, buf, Type::I32, 42);
		QCOMPARE(hits.size(), 2);
		QCOMPARE(hits[0], quint64(0x1004));
		QCOMPARE(hits[1], quint64(0x1008));
	}

	void firstScanIgnoresUnalignedBytes()
	{
		// 42 placed one byte in — not on a 4-byte boundary, so an aligned scan must miss it.
		QByteArray buf(16, '\0');
		buf.replace(1, 4, encode(Type::I32, 42));
		QVERIFY(first(0, buf, Type::I32, 42).isEmpty());
	}

	void rescanRules()
	{
		QVERIFY(keep(Compare::Exact, 10, 42, 42));
		QVERIFY(!keep(Compare::Exact, 10, 41, 42));
		QVERIFY(keep(Compare::Increased, 10, 11, 0));
		QVERIFY(!keep(Compare::Increased, 10, 10, 0));
		QVERIFY(keep(Compare::Decreased, 10, 9, 0));
		QVERIFY(keep(Compare::Changed, 10, 11, 0));
		QVERIFY(!keep(Compare::Changed, 10, 10, 0));
		QVERIFY(keep(Compare::Unchanged, 10, 10, 0));
	}

	void outOfRangeIsSafe()
	{
		QByteArray buf = encode(Type::I32, 7);
		QCOMPARE(valueAt(buf, 2, Type::I32), 0.0); // would read past the end
	}

	void pointerScanFindsPointerAndOffset()
	{
		// base 0x1000; slot at +0x10 holds 0x2000; target 0x2008 -> hit at 0x1010 with offset 8.
		QByteArray buf(0x20, '\0');
		const quint64 ptr = 0x2000;
		for (int i = 0; i < 8; ++i) {
			buf[0x10 + i] = char((ptr >> (8 * i)) & 0xFF);
		}
		const auto hits = PointerScan::pointersInto(0x1000, buf, 0x2008, 0x100, 8);
		QCOMPARE(hits.size(), 1);
		QCOMPARE(hits.first().address, quint64(0x1010));
		QCOMPARE(hits.first().offset, qint64(8));

		// Out of the offset window -> nothing.
		QVERIFY(PointerScan::pointersInto(0x1000, buf, 0x3000, 0x100, 8).isEmpty());
	}
};

QTEST_MAIN(TestMemoryScan)
#include "tst_memoryscan.moc"
