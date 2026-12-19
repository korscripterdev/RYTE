#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Spot attacks in a web access log (Common/Combined Log Format): injection payloads in the URL,
// known scanner user-agents, and per-IP bursts of 404s (enumeration) or 401/403s (brute force).
// Pure logic — a defensive, after-the-fact detector.
namespace LogScan {

enum class Kind { Payload, Scanner, Enumeration, BruteForce };

struct Finding
{
	Kind kind = Kind::Payload;
	QString subject; // IP, or IP + request line
	int count = 0;   // for the per-IP bursts
};

struct Entry
{
	QString ip;
	QString request; // "GET /path?x=1 HTTP/1.1"
	int status = 0;
	QString agent;
	bool ok = false;
};

Entry parse(const QString &line);
bool urlHasAttack(const QString &request); // SQLi / XSS / traversal / command markers
bool isScannerAgent(const QString &agent); // sqlmap, nikto, nmap, dirbuster, …

// Aggregate findings. enumThreshold/bruteThreshold: per-IP counts that trip a burst finding.
QList<Finding> detect(const QStringList &lines, int enumThreshold = 20, int bruteThreshold = 10);

} // namespace LogScan
