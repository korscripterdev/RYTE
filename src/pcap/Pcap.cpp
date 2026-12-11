#include "pcap/Pcap.h"

#include <QHash>
#include <QHostAddress>
#include <QRegularExpression>
#include <QSet>

#include <cmath>

namespace Pcap {

namespace {

// Bounds-checked reads: past the end gives 0 and clears ok.
struct In {
	const QByteArray &d;
	bool little = false;
	bool ok = true;

	int size() const { return int(d.size()); }
	bool has(int offset, int length) const { return offset >= 0 && length >= 0 && qint64(offset) + length <= d.size(); }
	quint8 u8(int o)
	{
		if (!has(o, 1)) {
			ok = false;
			return 0;
		}
		return quint8(d.at(o));
	}
	quint16 be16(int o) { return quint16(u8(o) << 8 | u8(o + 1)); }
	quint32 be32(int o) { return quint32(be16(o)) << 16 | be16(o + 2); }
	quint16 u16(int o) { return little ? quint16(u8(o) | u8(o + 1) << 8) : be16(o); }
	quint32 u32(int o) { return little ? quint32(u16(o)) | quint32(u16(o + 2)) << 16 : be32(o); }
};

QString mac(const QByteArray &d, int o)
{
	return d.mid(o, 6).toHex(':');
}

QString ipv4(In &in, int o)
{
	return QStringLiteral("%1.%2.%3.%4").arg(in.u8(o)).arg(in.u8(o + 1)).arg(in.u8(o + 2)).arg(in.u8(o + 3));
}

QString ipv6(const QByteArray &d, int o)
{
	if (o + 16 > d.size()) {
		return QStringLiteral("?");
	}
	Q_IPV6ADDR a;
	for (int i = 0; i < 16; ++i) {
		a[i] = quint8(d.at(o + i));
	}
	return QHostAddress(a).toString();
}

Field field(const QString &name, const QString &value, int offset = -1, int length = 0)
{
	Field f;
	f.name = name;
	f.value = value;
	f.offset = offset;
	f.length = length;
	return f;
}

QString tcpFlags(int f)
{
	static const char *const names[] = { "FIN", "SYN", "RST", "PSH", "ACK", "URG", "ECE", "CWR" };
	QStringList out;
	for (int i = 0; i < 8; ++i) {
		if (f & (1 << i)) {
			out << QString::fromLatin1(names[i]);
		}
	}
	return out.join(QStringLiteral(", "));
}

QString dnsType(int t)
{
	static const QHash<int, QString> names { { 1, "A" }, { 2, "NS" }, { 5, "CNAME" }, { 6, "SOA" }, { 12, "PTR" }, { 15, "MX" }, { 16, "TXT" }, { 28, "AAAA" },
		{ 33, "SRV" }, { 64, "SVCB" }, { 65, "HTTPS" }, { 255, "ANY" } };
	return names.value(t, QString::number(t));
}

// A DNS name at offset o (with compression pointers); *end: just past it where it was written.
QString dnsName(In &in, int base, int o, int *end)
{
	QStringList labels;
	int jumps = 0;
	*end = -1;
	while (in.ok && jumps < 32) {
		const int len = in.u8(o);
		if (len == 0) {
			if (*end < 0) {
				*end = o + 1;
			}
			break;
		}
		if ((len & 0xc0) == 0xc0) {
			if (*end < 0) {
				*end = o + 2;
			}
			o = base + (((len & 0x3f) << 8) | in.u8(o + 1));
			++jumps;
			continue;
		}
		if (!in.has(o + 1, len)) {
			in.ok = false;
			break;
		}
		labels << QString::fromLatin1(in.d.mid(o + 1, len));
		o += 1 + len;
	}
	return labels.isEmpty() ? QStringLiteral("<root>") : labels.join(QLatin1Char('.'));
}

void decodeDns(Packet &p, In &in, int o, int length, QList<Field> *tree)
{
	if (length < 12) {
		return;
	}
	const int id = in.be16(o), flags = in.be16(o + 2), qd = in.be16(o + 4), an = in.be16(o + 6);
	const bool response = flags & 0x8000;
	const int rcode = flags & 0xf;
	QStringList parts { response ? QStringLiteral("Standard query response 0x%1").arg(id, 4, 16, QLatin1Char('0'))
								 : QStringLiteral("Standard query 0x%1").arg(id, 4, 16, QLatin1Char('0')) };
	if (rcode) {
		static const char *const codes[] = { "", "Format error", "Server failure", "No such name", "Not implemented", "Refused" };
		parts << (rcode < 6 ? QString::fromLatin1(codes[rcode]) : QStringLiteral("rcode %1").arg(rcode));
	}
	Field dns = field(QStringLiteral("Domain Name System"), response ? QStringLiteral("response") : QStringLiteral("query"), o, length);
	dns.children << field(QStringLiteral("Transaction ID"), QStringLiteral("0x%1").arg(id, 4, 16, QLatin1Char('0')), o, 2)
				 << field(QStringLiteral("Flags"), QStringLiteral("0x%1").arg(flags, 4, 16, QLatin1Char('0')), o + 2, 2)
				 << field(QStringLiteral("Questions"), QString::number(qd), o + 4, 2) << field(QStringLiteral("Answers"), QString::number(an), o + 6, 2);
	int at = o + 12;
	for (int i = 0; i < qd && i < 16 && in.ok; ++i) {
		int end = 0;
		const QString name = dnsName(in, o, at, &end);
		if (end < 0) {
			break;
		}
		const int type = in.be16(end);
		dns.children << field(QStringLiteral("Query"), QStringLiteral("%1 %2").arg(dnsType(type), name), at, end + 4 - at);
		parts << QStringLiteral("%1 %2").arg(dnsType(type), name);
		at = end + 4;
	}
	for (int i = 0; i < an && i < 64 && in.ok; ++i) {
		int end = 0;
		const QString name = dnsName(in, o, at, &end);
		if (end < 0) {
			break;
		}
		const int type = in.be16(end), rdlength = in.be16(end + 8), rdata = end + 10;
		if (!in.ok || !in.has(rdata, rdlength)) {
			break;
		}
		QString value;
		if (type == 1 && rdlength == 4) {
			value = ipv4(in, rdata);
		} else if (type == 28 && rdlength == 16) {
			value = ipv6(in.d, rdata);
		} else if (type == 5 || type == 2 || type == 12) {
			int e = 0;
			value = dnsName(in, o, rdata, &e);
		} else {
			value = QStringLiteral("%1 bytes").arg(rdlength);
		}
		dns.children << field(QStringLiteral("Answer"), QStringLiteral("%1 %2 %3").arg(name, dnsType(type), value), at, rdata + rdlength - at);
		parts << QStringLiteral("%1 %2").arg(dnsType(type), value);
		at = rdata + rdlength;
	}
	p.protocol = QStringLiteral("DNS");
	p.layers << QStringLiteral("dns");
	p.info = parts.join(QLatin1Char(' '));
	if (tree) {
		tree->append(dns);
	}
}

// TLS: the record and, for a ClientHello, the server name.
bool decodeTls(Packet &p, In &in, int o, int length, QList<Field> *tree)
{
	if (length < 5 || in.u8(o + 1) != 3 || in.u8(o) < 20 || in.u8(o) > 23) {
		return false;
	}
	const int type = in.u8(o), version = in.be16(o + 1), recordLength = in.be16(o + 3);
	static const QHash<int, QString> types { { 20, "Change Cipher Spec" }, { 21, "Alert" }, { 22, "Handshake" }, { 23, "Application Data" } };
	QString info = types.value(type);
	Field tls = field(QStringLiteral("Transport Layer Security"), info, o, qMin(length, recordLength + 5));
	tls.children << field(QStringLiteral("Content type"), info, o, 1) << field(QStringLiteral("Version"), QStringLiteral("0x%1").arg(version, 4, 16, QLatin1Char('0')), o + 1, 2)
				 << field(QStringLiteral("Length"), QString::number(recordLength), o + 3, 2);
	if (type == 22 && length >= 9) {
		static const QHash<int, QString> hs { { 1, "Client Hello" }, { 2, "Server Hello" }, { 11, "Certificate" }, { 16, "Client Key Exchange" }, { 20, "Finished" } };
		const int h = in.u8(o + 5);
		info = hs.value(h, QStringLiteral("Handshake %1").arg(h));
		tls.children << field(QStringLiteral("Handshake type"), info, o + 5, 1);
		if (h == 1) {
			// ClientHello: version(2) random(32) session id, cipher suites, compression, extensions
			int at = o + 9 + 2 + 32;
			at += 1 + in.u8(at);
			at += 2 + in.be16(at);
			at += 1 + in.u8(at);
			const int extEnd = at + 2 + in.be16(at);
			at += 2;
			while (in.ok && at + 4 <= extEnd && at + 4 <= o + length) {
				const int ext = in.be16(at), extLength = in.be16(at + 2);
				if (ext == 0 && extLength >= 5) { // server_name: list length, type, name length, name
					const int nameLength = in.be16(at + 7);
					if (in.has(at + 9, nameLength)) {
						const QString sni = QString::fromLatin1(in.d.mid(at + 9, nameLength));
						tls.children << field(QStringLiteral("Server name"), sni, at + 9, nameLength);
						info += QStringLiteral(" (SNI=%1)").arg(sni);
					}
				}
				at += 4 + extLength;
			}
		}
	}
	p.protocol = QStringLiteral("TLS");
	p.layers << QStringLiteral("tls");
	p.info = info;
	if (tree) {
		tree->append(tls);
	}
	return true;
}

void decodePayload(Packet &p, In &in, int o, int length, QList<Field> *tree, bool tcp)
{
	if (length <= 0) {
		return;
	}
	const auto port = [&](int n) { return p.ports[0] == n || p.ports[1] == n; };
	if (port(53) || port(5353)) {
		decodeDns(p, in, tcp ? o + 2 : o, tcp ? length - 2 : length, tree);
		return;
	}
	if (tcp && decodeTls(p, in, o, length, tree)) {
		return;
	}
	if (tcp) {
		static const QRegularExpression http(QStringLiteral("^(GET|POST|PUT|DELETE|HEAD|OPTIONS|PATCH|CONNECT|TRACE) \\S+ HTTP/\\d|^HTTP/\\d(\\.\\d)? \\d{3}"));
		const QByteArray head = in.d.mid(o, qMin(length, 2048));
		const int eol = int(head.indexOf("\r\n"));
		const QString first = QString::fromLatin1(eol > 0 ? head.left(eol) : head.left(200));
		if (http.match(first).hasMatch()) {
			p.protocol = QStringLiteral("HTTP");
			p.layers << QStringLiteral("http");
			p.info = first;
			if (tree) {
				Field h = field(QStringLiteral("Hypertext Transfer Protocol"), first, o, length);
				const int headerEnd = int(head.indexOf("\r\n\r\n"));
				for (const QByteArray &line : head.left(headerEnd > 0 ? headerEnd : head.size()).split('\n')) {
					if (!line.trimmed().isEmpty()) {
						h.children << field(QString(), QString::fromLatin1(line.trimmed()));
					}
				}
				tree->append(h);
			}
		}
	}
}

void decodeTransport(Packet &p, In &in, int proto, int o, int end, QList<Field> *tree, bool v6)
{
	const int length = end - o;
	if (proto == 6 && length >= 20) {
		const int sport = in.be16(o), dport = in.be16(o + 2), headerLength = (in.u8(o + 12) >> 4) * 4, flags = in.u8(o + 13);
		const quint32 seq = in.be32(o + 4), ack = in.be32(o + 8);
		p.ports[0] = sport;
		p.ports[1] = dport;
		p.seq = seq;
		p.payloadOffset = o + headerLength;
		p.payloadLength = qMax(0, qMin(end, in.size()) - p.payloadOffset);
		p.protocol = QStringLiteral("TCP");
		p.layers << QStringLiteral("tcp");
		p.info = QStringLiteral("%1 → %2 [%3] Seq=%4 Ack=%5 Win=%6 Len=%7").arg(sport).arg(dport).arg(tcpFlags(flags)).arg(seq).arg(ack).arg(in.be16(o + 14)).arg(p.payloadLength);
		const QString a = QStringLiteral("%1:%2").arg(p.source).arg(sport), b = QStringLiteral("%1:%2").arg(p.destination).arg(dport);
		p.stream = QStringLiteral("TCP %1 ↔ %2").arg(qMin(a, b), qMax(a, b));
		if (tree) {
			Field t = field(QStringLiteral("Transmission Control Protocol"), QStringLiteral("%1 → %2").arg(sport).arg(dport), o, headerLength);
			t.children << field(QStringLiteral("Source port"), QString::number(sport), o, 2) << field(QStringLiteral("Destination port"), QString::number(dport), o + 2, 2)
					   << field(QStringLiteral("Sequence number"), QString::number(seq), o + 4, 4) << field(QStringLiteral("Acknowledgment number"), QString::number(ack), o + 8, 4)
					   << field(QStringLiteral("Header length"), QString::number(headerLength), o + 12, 1)
					   << field(QStringLiteral("Flags"), tcpFlags(flags), o + 13, 1) << field(QStringLiteral("Window"), QString::number(in.be16(o + 14)), o + 14, 2)
					   << field(QStringLiteral("Payload"), QStringLiteral("%1 bytes").arg(p.payloadLength), p.payloadOffset, p.payloadLength);
			tree->append(t);
		}
		decodePayload(p, in, p.payloadOffset, p.payloadLength, tree, true);
	} else if (proto == 17 && length >= 8) {
		const int sport = in.be16(o), dport = in.be16(o + 2);
		p.ports[0] = sport;
		p.ports[1] = dport;
		p.payloadOffset = o + 8;
		p.payloadLength = qMax(0, qMin(end, in.size()) - p.payloadOffset);
		p.protocol = QStringLiteral("UDP");
		p.layers << QStringLiteral("udp");
		p.info = QStringLiteral("%1 → %2 Len=%3").arg(sport).arg(dport).arg(p.payloadLength);
		if (tree) {
			Field u = field(QStringLiteral("User Datagram Protocol"), QStringLiteral("%1 → %2").arg(sport).arg(dport), o, 8);
			u.children << field(QStringLiteral("Source port"), QString::number(sport), o, 2) << field(QStringLiteral("Destination port"), QString::number(dport), o + 2, 2)
					   << field(QStringLiteral("Length"), QString::number(in.be16(o + 4)), o + 4, 2);
			tree->append(u);
		}
		decodePayload(p, in, p.payloadOffset, p.payloadLength, tree, false);
	} else if ((proto == 1 || proto == 58) && length >= 4) {
		const int type = in.u8(o), code = in.u8(o + 1);
		static const QHash<int, QString> v4 { { 0, "Echo reply" }, { 3, "Destination unreachable" }, { 5, "Redirect" }, { 8, "Echo request" }, { 11, "Time exceeded" } };
		static const QHash<int, QString> v6names { { 1, "Destination unreachable" }, { 3, "Time exceeded" }, { 128, "Echo request" }, { 129, "Echo reply" },
			{ 133, "Router solicitation" }, { 134, "Router advertisement" }, { 135, "Neighbor solicitation" }, { 136, "Neighbor advertisement" } };
		p.protocol = proto == 1 ? QStringLiteral("ICMP") : QStringLiteral("ICMPv6");
		p.layers << p.protocol.toLower();
		p.info = (proto == 1 ? v4 : v6names).value(type, QStringLiteral("Type %1").arg(type)) + (code ? QStringLiteral(" (code %1)").arg(code) : QString());
		if ((proto == 1 && (type == 0 || type == 8)) || (proto == 58 && (type == 128 || type == 129))) {
			p.info += QStringLiteral(" id=0x%1, seq=%2").arg(in.be16(o + 4), 4, 16, QLatin1Char('0')).arg(in.be16(o + 6));
		}
		if (tree) {
			Field i = field(proto == 1 ? QStringLiteral("Internet Control Message Protocol") : QStringLiteral("Internet Control Message Protocol v6"), p.info, o, length);
			i.children << field(QStringLiteral("Type"), QString::number(type), o, 1) << field(QStringLiteral("Code"), QString::number(code), o + 1, 1);
			tree->append(i);
		}
	} else {
		static const QHash<int, QString> names { { 2, "IGMP" }, { 47, "GRE" }, { 50, "ESP" }, { 51, "AH" }, { 89, "OSPF" }, { 132, "SCTP" } };
		p.protocol = names.value(proto, v6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4"));
		p.info = QStringLiteral("Protocol %1").arg(proto);
	}
}

void decodeNetwork(Packet &p, In &in, int etherType, int o, QList<Field> *tree)
{
	if (etherType == 0x0800 && in.has(o, 20)) {
		const int ihl = (in.u8(o) & 0xf) * 4, total = in.be16(o + 2), proto = in.u8(o + 9), fragment = in.be16(o + 6);
		p.source = ipv4(in, o + 12);
		p.destination = ipv4(in, o + 16);
		p.protocol = QStringLiteral("IPv4");
		p.layers << QStringLiteral("ip");
		if (tree) {
			Field ip = field(QStringLiteral("Internet Protocol Version 4"), QStringLiteral("%1 → %2").arg(p.source, p.destination), o, ihl);
			ip.children << field(QStringLiteral("Header length"), QString::number(ihl), o, 1) << field(QStringLiteral("Total length"), QString::number(total), o + 2, 2)
						<< field(QStringLiteral("Identification"), QStringLiteral("0x%1").arg(in.be16(o + 4), 4, 16, QLatin1Char('0')), o + 4, 2)
						<< field(QStringLiteral("Time to live"), QString::number(in.u8(o + 8)), o + 8, 1) << field(QStringLiteral("Protocol"), QString::number(proto), o + 9, 1)
						<< field(QStringLiteral("Source"), p.source, o + 12, 4) << field(QStringLiteral("Destination"), p.destination, o + 16, 4);
			tree->append(ip);
		}
		if (fragment & 0x1fff) {
			p.info = QStringLiteral("Fragment of an IP packet (offset %1)").arg((fragment & 0x1fff) * 8);
			return; // the transport header is in the first fragment
		}
		decodeTransport(p, in, proto, o + ihl, total >= ihl ? o + total : in.size(), tree, false);
	} else if (etherType == 0x86dd && in.has(o, 40)) {
		int next = in.u8(o + 6);
		const int payload = in.be16(o + 4);
		p.source = ipv6(in.d, o + 8);
		p.destination = ipv6(in.d, o + 24);
		p.protocol = QStringLiteral("IPv6");
		p.layers << QStringLiteral("ipv6");
		if (tree) {
			Field ip = field(QStringLiteral("Internet Protocol Version 6"), QStringLiteral("%1 → %2").arg(p.source, p.destination), o, 40);
			ip.children << field(QStringLiteral("Payload length"), QString::number(payload), o + 4, 2) << field(QStringLiteral("Next header"), QString::number(next), o + 6, 1)
						<< field(QStringLiteral("Hop limit"), QString::number(in.u8(o + 7)), o + 7, 1) << field(QStringLiteral("Source"), p.source, o + 8, 16)
						<< field(QStringLiteral("Destination"), p.destination, o + 24, 16);
			tree->append(ip);
		}
		int at = o + 40;
		for (int i = 0; i < 8 && (next == 0 || next == 43 || next == 60 || next == 44) && in.has(at, 8); ++i) { // extension headers
			const int len = next == 44 ? 8 : (in.u8(at + 1) + 1) * 8;
			next = in.u8(at);
			at += len;
		}
		decodeTransport(p, in, next, at, qMin(in.size(), o + 40 + payload), tree, true);
	} else if (etherType == 0x0806 && in.has(o, 28)) {
		const int op = in.be16(o + 6);
		const QString senderIp = ipv4(in, o + 14), targetIp = ipv4(in, o + 24);
		p.source = mac(in.d, o + 8);
		p.destination = op == 1 ? QStringLiteral("Broadcast") : mac(in.d, o + 18);
		p.protocol = QStringLiteral("ARP");
		p.layers << QStringLiteral("arp");
		p.info = op == 1 ? QStringLiteral("Who has %1? Tell %2").arg(targetIp, senderIp) : QStringLiteral("%1 is at %2").arg(senderIp, mac(in.d, o + 8));
		if (tree) {
			Field arp = field(QStringLiteral("Address Resolution Protocol"), op == 1 ? QStringLiteral("request") : QStringLiteral("reply"), o, 28);
			arp.children << field(QStringLiteral("Sender MAC"), mac(in.d, o + 8), o + 8, 6) << field(QStringLiteral("Sender IP"), senderIp, o + 14, 4)
						 << field(QStringLiteral("Target MAC"), mac(in.d, o + 18), o + 18, 6) << field(QStringLiteral("Target IP"), targetIp, o + 24, 4);
			tree->append(arp);
		}
	} else {
		p.protocol = QStringLiteral("0x%1").arg(etherType, 4, 16, QLatin1Char('0'));
		p.info = QStringLiteral("Ethertype 0x%1").arg(etherType, 4, 16, QLatin1Char('0'));
	}
}

} // namespace

bool sniff(const QByteArray &head)
{
	if (head.size() < 4) {
		return false;
	}
	const quint32 be = quint32(quint8(head[0])) << 24 | quint32(quint8(head[1])) << 16 | quint32(quint8(head[2])) << 8 | quint8(head[3]);
	return be == 0xa1b2c3d4 || be == 0xd4c3b2a1 || be == 0xa1b23c4d || be == 0x4d3cb2a1 || be == 0x0a0d0d0a;
}

void decode(Packet &p, QList<Field> *tree)
{
	p.layers.clear();
	p.source.clear();
	p.destination.clear();
	p.stream.clear();
	p.ports[0] = p.ports[1] = -1;
	p.payloadOffset = p.payloadLength = 0;
	p.protocol = QStringLiteral("?");
	p.info.clear();
	In in { p.data };
	if (tree) {
		tree->append(field(QStringLiteral("Frame %1").arg(p.number), QStringLiteral("%1 bytes on the wire, %2 captured").arg(p.originalLength).arg(p.data.size()), 0, int(p.data.size())));
	}
	int etherType = -1, o = 0;
	switch (p.linkType) {
	case 1: // Ethernet
		if (!in.has(0, 14)) {
			break;
		}
		p.source = mac(p.data, 6);
		p.destination = mac(p.data, 0);
		etherType = in.be16(12);
		o = 14;
		p.layers << QStringLiteral("eth");
		if (tree) {
			Field eth = field(QStringLiteral("Ethernet II"), QStringLiteral("%1 → %2").arg(p.source, p.destination), 0, 14);
			eth.children << field(QStringLiteral("Destination"), p.destination, 0, 6) << field(QStringLiteral("Source"), p.source, 6, 6)
						 << field(QStringLiteral("Type"), QStringLiteral("0x%1").arg(etherType, 4, 16, QLatin1Char('0')), 12, 2);
			tree->append(eth);
		}
		while ((etherType == 0x8100 || etherType == 0x88a8) && in.has(o, 4)) {
			if (tree) {
				tree->append(field(QStringLiteral("802.1Q VLAN"), QStringLiteral("ID %1").arg(in.be16(o) & 0xfff), o, 4));
			}
			p.layers << QStringLiteral("vlan");
			etherType = in.be16(o + 2);
			o += 4;
		}
		break;
	case 0: // BSD loopback: the address family in the capturing machine's order
	case 108: {
		if (!in.has(0, 4)) {
			break;
		}
		quint32 family = in.be32(0);
		if (family > 0xffff) {
			family = quint32(in.u8(0) | in.u8(1) << 8);
		}
		etherType = family == 2 ? 0x0800 : (family == 24 || family == 28 || family == 30) ? 0x86dd : -1;
		o = 4;
		p.layers << QStringLiteral("loopback");
		break;
	}
	case 12:
	case 14:
	case 101:
	case 228:
	case 229: // raw IP
		etherType = in.has(0, 1) && (in.u8(0) >> 4) == 6 ? 0x86dd : 0x0800;
		break;
	case 113: // Linux cooked
		etherType = in.be16(14);
		o = 16;
		p.layers << QStringLiteral("sll");
		break;
	case 276: // Linux cooked v2
		etherType = in.be16(0);
		o = 20;
		p.layers << QStringLiteral("sll");
		break;
	default:
		p.protocol = QStringLiteral("Link %1").arg(p.linkType);
		p.info = QStringLiteral("Link type %1 isn't decoded").arg(p.linkType);
		return;
	}
	if (etherType < 0 || !in.ok) {
		p.info = QStringLiteral("Malformed or unknown frame");
		return;
	}
	decodeNetwork(p, in, etherType, o, tree);
	if (!in.ok && !p.info.contains(QLatin1String("[malformed]"))) {
		p.info += QStringLiteral(" [malformed]");
	}
}

Capture read(const QByteArray &file, int maxPackets)
{
	Capture c;
	In in { file };
	if (file.size() < 24 || !sniff(file)) {
		c.error = QStringLiteral("not a pcap or pcapng file");
		return c;
	}
	const auto add = [&](int linkType, double time, int offset, int captured, int original) {
		if (captured < 0 || !in.has(offset, captured)) {
			c.error = QStringLiteral("the file ends in the middle of packet %1").arg(c.packets.size() + 1);
			return false;
		}
		Packet p;
		p.number = int(c.packets.size()) + 1;
		p.linkType = linkType;
		p.time = time;
		p.data = file.mid(offset, captured);
		p.originalLength = original;
		decode(p);
		c.packets.append(std::move(p));
		if (c.packets.size() >= maxPackets) {
			c.error = QStringLiteral("only the first %1 packets were read").arg(maxPackets);
			return false;
		}
		return true;
	};
	const quint32 magic = in.be32(0);
	if (magic != 0x0a0d0d0a) {
		c.format = QStringLiteral("pcap");
		in.little = magic == 0xd4c3b2a1 || magic == 0x4d3cb2a1;
		const bool nano = magic == 0xa1b23c4d || magic == 0x4d3cb2a1;
		const int linkType = int(in.u32(20) & 0xffff);
		for (int at = 24; at + 16 <= file.size();) {
			const int captured = int(qMin<quint32>(in.u32(at + 8), 0x7fffffff)), original = int(qMin<quint32>(in.u32(at + 12), 0x7fffffff));
			if (!add(linkType, in.u32(at) + in.u32(at + 4) / (nano ? 1e9 : 1e6), at + 16, captured, original)) {
				break;
			}
			at += 16 + captured;
		}
		return c;
	}
	c.format = QStringLiteral("pcapng");
	struct Interface {
		int linkType = 1;
		double resolution = 1e-6;
	};
	QList<Interface> interfaces;
	for (int at = 0; at + 12 <= file.size();) {
		if (in.be32(at) == 0x0a0d0d0a) { // a section starts: its own byte order and interfaces
			in.little = in.be32(at + 8) == 0x4d3c2b1a;
			interfaces.clear();
		}
		const quint32 type = in.u32(at), length = in.u32(at + 4);
		if (length < 12 || length % 4 || qint64(at) + length > file.size()) {
			c.error = QStringLiteral("a damaged block at byte %1").arg(at);
			break;
		}
		const int body = at + 8;
		if (type == 1) { // interface description: link type, then options (if_tsresol)
			Interface i;
			i.linkType = in.u16(body);
			for (int o = body + 8; o + 4 <= at + int(length) - 4;) {
				const int code = in.u16(o), len = in.u16(o + 2);
				if (code == 0) {
					break;
				}
				if (code == 9 && len >= 1) {
					const int v = in.u8(o + 4);
					i.resolution = (v & 0x80) ? std::pow(2.0, -(v & 0x7f)) : std::pow(10.0, -v);
				}
				o += 4 + ((len + 3) & ~3);
			}
			interfaces << i;
		} else if (type == 6 || type == 2) { // enhanced (and the old) packet block
			const int index = type == 6 ? int(in.u32(body)) : in.u16(body);
			const Interface i = interfaces.value(index);
			const quint64 ts = quint64(in.u32(body + 4)) << 32 | in.u32(body + 8);
			const int captured = int(qMin<quint32>(in.u32(body + 12), length));
			if (!add(i.linkType, double(ts) * i.resolution, body + 20, captured, int(qMin<quint32>(in.u32(body + 16), 0x7fffffff)))) {
				break;
			}
		} else if (type == 3) { // simple packet block: no time
			const int original = int(qMin<quint32>(in.u32(body), 0x7fffffff));
			if (!add(interfaces.value(0).linkType, 0, body + 4, qMin(original, int(length) - 16), original)) {
				break;
			}
		}
		at += int(length);
	}
	return c;
}

bool matches(const Packet &p, const QString &filter, QString *error)
{
	static const QSet<QString> protocols { "eth", "vlan", "ip", "ipv4", "ipv6", "arp", "tcp", "udp", "icmp", "icmpv6", "dns", "http", "tls", "loopback", "sll" };
	for (QString word : filter.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		bool negate = false;
		if (word.startsWith(QLatin1Char('!'))) {
			negate = true;
			word = word.mid(1);
		}
		word = word.toLower();
		bool hit = false;
		if (word.contains(QLatin1String("=="))) {
			const QString name = word.section(QLatin1String("=="), 0, 0), value = word.section(QLatin1String("=="), 1);
			const auto port = [&](bool needTcp, bool needUdp) {
				return (!needTcp || p.layers.contains(QLatin1String("tcp"))) && (!needUdp || p.layers.contains(QLatin1String("udp")))
					&& (QString::number(p.ports[0]) == value || QString::number(p.ports[1]) == value);
			};
			if (name == QLatin1String("ip.addr")) {
				hit = p.source == value || p.destination == value;
			} else if (name == QLatin1String("ip.src")) {
				hit = p.source == value;
			} else if (name == QLatin1String("ip.dst")) {
				hit = p.destination == value;
			} else if (name == QLatin1String("tcp.port")) {
				hit = port(true, false);
			} else if (name == QLatin1String("udp.port")) {
				hit = port(false, true);
			} else if (name == QLatin1String("port")) {
				hit = port(false, false);
			} else {
				if (error) {
					*error = word;
				}
				return false;
			}
		} else if (protocols.contains(word)) {
			hit = p.layers.contains(word) || (word == QLatin1String("ipv4") && p.layers.contains(QLatin1String("ip")));
		} else {
			hit = p.source.contains(word, Qt::CaseInsensitive) || p.destination.contains(word, Qt::CaseInsensitive)
				|| p.protocol.contains(word, Qt::CaseInsensitive) || p.info.contains(word, Qt::CaseInsensitive);
		}
		if (hit == negate) {
			return false;
		}
	}
	return true;
}

QString followStream(const Capture &capture, const QString &stream)
{
	// shortcut: payloads in capture order, repeats (retransmissions) dropped by sequence number; no reordering of out-of-order segments.
	QString out;
	QHash<QString, QSet<quint32>> seen; // per direction
	QString lastDirection;
	for (const Packet &p : capture.packets) {
		if (p.stream != stream || p.payloadLength <= 0) {
			continue;
		}
		const QString direction = QStringLiteral("%1:%2 → %3:%4").arg(p.source).arg(p.ports[0]).arg(p.destination).arg(p.ports[1]);
		if (seen[direction].contains(p.seq)) {
			continue;
		}
		seen[direction].insert(p.seq);
		if (direction != lastDirection) {
			out += (out.isEmpty() ? QString() : QStringLiteral("\n\n")) + QStringLiteral("── ") + direction + QStringLiteral(" ──\n");
			lastDirection = direction;
		}
		const QByteArray payload = p.data.mid(p.payloadOffset, p.payloadLength);
		for (const char ch : payload) {
			const uchar c = uchar(ch);
			if ((c >= 32 && c < 127) || c == '\n' || c == '\t') {
				out += QChar(c);
			} else if (c != '\r') {
				out += QLatin1Char('.');
			}
		}
	}
	return out;
}

} // namespace Pcap
