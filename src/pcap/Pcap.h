#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Packet captures (tcpdump's .pcap and Wireshark's .pcapng): reading the file, decoding each packet's
// layers (Ethernet, VLAN, loopback, Linux cooked; IPv4, IPv6, ARP; TCP, UDP, ICMP; DNS, HTTP, TLS's
// server name) and putting a TCP conversation back together. Every read is bounds-checked: a truncated
// or hostile capture gives fewer packets or a "malformed" note, never a crash.
namespace Pcap {

struct Field {
	QString name;
	QString value;
	int offset = -1; // in the packet's bytes, -1 when the field has no bytes of its own
	int length = 0;
	QList<Field> children;
};

struct Packet {
	int number = 0;	   // 1-based, in the file
	double time = 0;   // seconds since 1970
	int linkType = 1;  // LINKTYPE_* (1 Ethernet)
	int originalLength = 0;
	QByteArray data;   // the captured bytes (may be shorter than originalLength)
	// Filled by decode():
	QString source, destination;
	QString protocol;	// the top layer: TCP, DNS, TLS, …
	QString info;
	QStringList layers; // lower case, bottom up: eth, ip, tcp, http
	QString stream;		// "TCP a:p ↔ b:q" with the ends sorted, for following; empty for other packets
	int ports[2] = { -1, -1 };
	quint32 seq = 0;
	int payloadOffset = 0, payloadLength = 0;
};

struct Capture {
	QString format; // "pcap", "pcapng"
	QList<Packet> packets;
	QString error; // empty when the whole file was read
};

bool sniff(const QByteArray &head);
// Reads and decodes every packet; stops at maxPackets and says so in error.
Capture read(const QByteArray &file, int maxPackets = 2000000);
// Fills the packet's summary; with tree, also the layers with their fields.
void decode(Packet &packet, QList<Field> *tree = nullptr);
// The display filter: words that must all match, each one of
//   tcp udp dns http tls icmp arp ipv6 …   a protocol in the packet
//   ip.addr==1.2.3.4 ip.src== ip.dst== tcp.port==443 udp.port== port==
//   anything else                           text in the addresses, protocol or info
// and "!" in front negates a word. *error: the word that was not understood.
bool matches(const Packet &packet, const QString &filter, QString *error = nullptr);
// A TCP conversation's payloads in capture order with each direction's repeats left out, as text
// with the non-printable bytes as dots.
QString followStream(const Capture &capture, const QString &stream);

} // namespace Pcap
