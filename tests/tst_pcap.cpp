// Packet captures built byte by byte: pcap and pcapng, each layer's summary, the display filter, following
// a TCP stream, and damaged files.
#include "pcap/Pcap.h"

#include <QRandomGenerator>
#include <QTest>

namespace {

QByteArray be16(int v)
{
	QByteArray out(2, '\0');
	out[0] = char(v >> 8);
	out[1] = char(v);
	return out;
}

QByteArray be32(quint32 v)
{
	return be16(int(v >> 16)) + be16(int(v & 0xffff));
}

QByteArray le32(quint32 v)
{
	QByteArray out(4, '\0');
	for (int i = 0; i < 4; ++i) {
		out[i] = char(v >> (8 * i));
	}
	return out;
}

QByteArray ip4(const char *a)
{
	QByteArray out;
	for (const QString &part : QString::fromLatin1(a).split('.')) {
		out += char(part.toInt());
	}
	return out;
}

const QByteArray kMacA = QByteArray::fromHex("aabbccddeeff"), kMacB = QByteArray::fromHex("112233445566");

QByteArray ether(int type, const QByteArray &payload, bool fromB = false)
{
	return (fromB ? kMacA : kMacB) + (fromB ? kMacB : kMacA) + be16(type) + payload;
}

QByteArray ipv4(const char *src, const char *dst, int proto, const QByteArray &payload)
{
	return QByteArray::fromHex("4500") + be16(20 + int(payload.size())) + QByteArray::fromHex("12340000") + char(64) + char(proto) + be16(0) + ip4(src) + ip4(dst) + payload;
}

QByteArray tcp(int sport, int dport, quint32 seq, int flags, const QByteArray &payload)
{
	return be16(sport) + be16(dport) + be32(seq) + be32(1) + char(0x50) + char(flags) + be16(65535) + be16(0) + be16(0) + payload;
}

QByteArray udp(int sport, int dport, const QByteArray &payload)
{
	return be16(sport) + be16(dport) + be16(8 + int(payload.size())) + be16(0) + payload;
}

QByteArray dnsName(const char *name)
{
	QByteArray out;
	for (const QByteArray &label : QByteArray(name).split('.')) {
		out += char(label.size()) + label;
	}
	return out + '\0';
}

QList<QByteArray> frames()
{
	const QByteArray get = "GET /index.html HTTP/1.1\r\nHost: example.com\r\n\r\n";
	const QByteArray reply = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";
	const QByteArray query = be16(0x1234) + be16(0x0100) + be16(1) + be16(0) + be16(0) + be16(0) + dnsName("example.com") + be16(1) + be16(1);
	const QByteArray answer = be16(0x1234) + be16(0x8180) + be16(1) + be16(1) + be16(0) + be16(0) + dnsName("example.com") + be16(1) + be16(1)
		+ be16(0xc00c) + be16(1) + be16(1) + be32(300) + be16(4) + ip4("93.184.216.34");
	// TLS ClientHello with server_name ryte.dev
	const QByteArray sni = be16(0) + be16(13) + be16(11) + char(0) + be16(8) + QByteArray("ryte.dev");
	const QByteArray hello = be16(0x0303) + QByteArray(32, 'r') + char(0) + be16(2) + be16(0x1301) + char(1) + char(0) + be16(int(sni.size())) + sni;
	const QByteArray handshake = char(1) + QByteArray(1, '\0') + be16(int(hello.size())) + hello;
	const QByteArray record = char(22) + be16(0x0301) + be16(int(handshake.size())) + handshake;
	QByteArray v6 = QByteArray::fromHex("60000000") + be16(8) + char(58) + char(64) + QByteArray::fromHex("fe800000000000000000000000000001")
		+ QByteArray::fromHex("fe800000000000000000000000000002") + QByteArray::fromHex("8000000000070001");
	const QByteArray arp = QByteArray::fromHex("0001080006040001") + kMacA + ip4("10.0.0.1") + QByteArray(6, '\0') + ip4("10.0.0.2");
	return {
		ether(0x0800, ipv4("10.0.0.1", "93.184.216.34", 6, tcp(50000, 80, 1000, 0x02, {}))),
		ether(0x0800, ipv4("10.0.0.1", "93.184.216.34", 6, tcp(50000, 80, 1001, 0x18, get))),
		ether(0x0800, ipv4("10.0.0.1", "93.184.216.34", 6, tcp(50000, 80, 1001, 0x18, get))), // retransmitted
		ether(0x0800, ipv4("93.184.216.34", "10.0.0.1", 6, tcp(80, 50000, 7000, 0x18, reply)), true),
		ether(0x0800, ipv4("10.0.0.1", "8.8.8.8", 17, udp(53000, 53, query))),
		ether(0x0800, ipv4("8.8.8.8", "10.0.0.1", 17, udp(53, 53000, answer)), true),
		ether(0x86dd, v6),
		ether(0x0806, arp),
		ether(0x8100, be16(42) + be16(0x0800) + ipv4("10.0.0.1", "1.1.1.1", 6, tcp(50001, 443, 1, 0x18, record))),
	};
}

QByteArray pcapFile(const QList<QByteArray> &packets)
{
	QByteArray f = le32(0xa1b2c3d4) + QByteArray::fromHex("02000400") + le32(0) + le32(0) + le32(65535) + le32(1);
	quint32 t = 1700000000;
	for (const QByteArray &p : packets) {
		f += le32(t++) + le32(250000) + le32(quint32(p.size())) + le32(quint32(p.size())) + p;
	}
	return f;
}

QByteArray pcapngFile(const QList<QByteArray> &packets)
{
	const auto block = [](quint32 type, const QByteArray &body) {
		QByteArray b = body;
		while (b.size() % 4) {
			b += '\0';
		}
		const quint32 length = quint32(b.size()) + 12;
		return be32(type) + be32(length) + b + be32(length);
	};
	QByteArray f = block(0x0a0d0d0a, be32(0x1a2b3c4d) + be16(1) + be16(0) + QByteArray::fromHex("ffffffffffffffff"));
	// interface: Ethernet, if_tsresol = 9 (nanoseconds)
	f += block(1, be16(1) + be16(0) + be32(0) + be16(9) + be16(1) + QByteArray(1, char(9)) + QByteArray(3, '\0') + be32(0));
	quint64 ns = 1700000000ULL * 1000000000ULL + 5;
	for (const QByteArray &p : packets) {
		f += block(6, be32(0) + be32(quint32(ns >> 32)) + be32(quint32(ns)) + be32(quint32(p.size())) + be32(quint32(p.size())) + p);
		ns += 1000000000ULL;
	}
	return f;
}

} // namespace

class TestPcap : public QObject {
	Q_OBJECT

private slots:
	void bothFormats()
	{
		for (const QByteArray &file : { pcapFile(frames()), pcapngFile(frames()) }) {
			QVERIFY(Pcap::sniff(file));
			const Pcap::Capture c = Pcap::read(file);
			QVERIFY2(c.error.isEmpty(), qPrintable(c.error));
			QCOMPARE(c.packets.size(), 9);
			QCOMPARE(c.packets.at(1).time - c.packets.at(0).time, 1.0);
			const auto &p = c.packets;
			QCOMPARE(p[0].protocol, QStringLiteral("TCP"));
			QVERIFY2(p[0].info.contains(QLatin1String("[SYN]")), qPrintable(p[0].info));
			QCOMPARE(p[1].protocol, QStringLiteral("HTTP"));
			QCOMPARE(p[1].info, QStringLiteral("GET /index.html HTTP/1.1"));
			QCOMPARE(p[3].info, QStringLiteral("HTTP/1.1 200 OK"));
			QCOMPARE(p[4].protocol, QStringLiteral("DNS"));
			QCOMPARE(p[4].info, QStringLiteral("Standard query 0x1234 A example.com"));
			QCOMPARE(p[5].info, QStringLiteral("Standard query response 0x1234 A example.com A 93.184.216.34"));
			QCOMPARE(p[6].protocol, QStringLiteral("ICMPv6"));
			QCOMPARE(p[6].source, QStringLiteral("fe80::1"));
			QVERIFY2(p[6].info.startsWith(QLatin1String("Echo request")), qPrintable(p[6].info));
			QCOMPARE(p[7].info, QStringLiteral("Who has 10.0.0.2? Tell 10.0.0.1"));
			QCOMPARE(p[8].protocol, QStringLiteral("TLS"));
			QCOMPARE(p[8].info, QStringLiteral("Client Hello (SNI=ryte.dev)"));
			QVERIFY(p[8].layers.contains(QStringLiteral("vlan")));
		}
	}

	void detailTree()
	{
		Pcap::Packet p = Pcap::read(pcapFile(frames())).packets.at(5);
		QList<Pcap::Field> tree;
		Pcap::decode(p, &tree);
		QStringList names;
		for (const Pcap::Field &f : tree) {
			names << f.name;
		}
		QCOMPARE(names, (QStringList { "Frame 6", "Ethernet II", "Internet Protocol Version 4", "User Datagram Protocol", "Domain Name System" }));
		const Pcap::Field &ip = tree.at(2);
		const Pcap::Field &source = ip.children.at(5);
		QCOMPARE(source.name, QStringLiteral("Source"));
		QCOMPARE(p.data.mid(source.offset, source.length), ip4("8.8.8.8"));
	}

	void filter()
	{
		const Pcap::Capture c = Pcap::read(pcapFile(frames()));
		const auto count = [&](const QString &f) {
			int n = 0;
			for (const Pcap::Packet &p : c.packets) {
				n += Pcap::matches(p, f) ? 1 : 0;
			}
			return n;
		};
		QCOMPARE(count(QString()), 9);
		QCOMPARE(count("tcp"), 5);
		QCOMPARE(count("dns"), 2);
		QCOMPARE(count("tcp.port==80"), 4);
		QCOMPARE(count("udp.port==80"), 0);
		QCOMPARE(count("ip.addr==8.8.8.8"), 2);
		QCOMPARE(count("tcp !http"), 2);
		QCOMPARE(count("example.com"), 2); // DNS info; HTTP's Host isn't in the summary
		QString error;
		QVERIFY(!Pcap::matches(c.packets.first(), "frame.len==3", &error));
		QCOMPARE(error, QStringLiteral("frame.len==3"));
	}

	void follow()
	{
		const Pcap::Capture c = Pcap::read(pcapFile(frames()));
		const QString text = Pcap::followStream(c, c.packets.at(1).stream);
		QCOMPARE(c.packets.at(1).stream, c.packets.at(3).stream); // both directions
		QCOMPARE(text.count(QStringLiteral("GET /index.html")), 1); // the retransmission is left out
		QVERIFY(text.contains(QLatin1String("hello")));
		QVERIFY(text.indexOf(QLatin1String("GET")) < text.indexOf(QLatin1String("200 OK")));
	}

	void damaged()
	{
		const QByteArray good = pcapFile(frames());
		const Pcap::Capture cut = Pcap::read(good.left(good.size() - 10));
		QCOMPARE(cut.packets.size(), 8);
		QVERIFY(!cut.error.isEmpty());
		QVERIFY(!Pcap::sniff("hello"));
		// Random damage never crashes and never reads past the data.
		QRandomGenerator rng(7);
		for (const QByteArray &base : { good, pcapngFile(frames()) }) {
			for (int i = 0; i < 3000; ++i) {
				QByteArray f = base;
				for (int k = 0; k < 6; ++k) {
					f[rng.bounded(int(f.size()))] = char(rng.bounded(256));
				}
				f.truncate(rng.bounded(int(f.size())) + 1);
				Pcap::Capture c = Pcap::read(f);
				for (Pcap::Packet &p : c.packets) {
					QList<Pcap::Field> tree;
					Pcap::decode(p, &tree);
				}
				Q_UNUSED(Pcap::followStream(c, c.packets.isEmpty() ? QString() : c.packets.first().stream));
			}
		}
	}
};

QTEST_GUILESS_MAIN(TestPcap)
#include "tst_pcap.moc"
