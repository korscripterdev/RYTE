#include "forensic/LogScan.h"

#include <QHash>
#include <QRegularExpression>

namespace LogScan {

Entry parse(const QString &line)
{
	// IP - - [date] "request" status size "referer" "user-agent"
	static const QRegularExpression re(
		QStringLiteral("^(\\S+) \\S+ \\S+ \\[[^\\]]*\\] \"([^\"]*)\" (\\d{3}) \\S+(?: \"[^\"]*\" \"([^\"]*)\")?"));
	const QRegularExpressionMatch m = re.match(line);
	Entry e;
	if (!m.hasMatch()) {
		return e;
	}
	e.ip = m.captured(1);
	e.request = m.captured(2);
	e.status = m.captured(3).toInt();
	e.agent = m.captured(4);
	e.ok = true;
	return e;
}

bool urlHasAttack(const QString &request)
{
	static const QRegularExpression sig(
		QStringLiteral("(?i)(\\.\\./|/etc/passwd|<script|union\\s+select|'\\s*or\\s*'1'='1|\\bor\\b\\s+1=1|;\\s*id\\b|\\|\\s*id\\b|\\$\\(|%3Cscript|information_schema|sqlmap)"));
	return sig.match(request).hasMatch();
}

bool isScannerAgent(const QString &agent)
{
	static const QRegularExpression sig(
		QStringLiteral("(?i)(sqlmap|nikto|nmap|dirbuster|gobuster|masscan|wpscan|acunetix|nessus|zgrab|httpx|feroxbuster|hydra)"));
	return !agent.isEmpty() && sig.match(agent).hasMatch();
}

QList<Finding> detect(const QStringList &lines, int enumThreshold, int bruteThreshold)
{
	QList<Finding> findings;
	QHash<QString, int> notFound;  // per-IP 404s
	QHash<QString, int> denied;    // per-IP 401/403s
	QHash<QString, bool> flaggedScanner;
	for (const QString &line : lines) {
		const Entry e = parse(line);
		if (!e.ok) {
			continue;
		}
		if (urlHasAttack(e.request)) {
			findings.append({ Kind::Payload, e.ip + QStringLiteral("  ") + e.request.left(120), 0 });
		}
		if (isScannerAgent(e.agent) && !flaggedScanner.value(e.ip)) {
			flaggedScanner.insert(e.ip, true);
			findings.append({ Kind::Scanner, e.ip + QStringLiteral("  ") + e.agent.left(80), 0 });
		}
		if (e.status == 404) {
			++notFound[e.ip];
		} else if (e.status == 401 || e.status == 403) {
			++denied[e.ip];
		}
	}
	for (auto it = notFound.cbegin(); it != notFound.cend(); ++it) {
		if (it.value() >= enumThreshold) {
			findings.append({ Kind::Enumeration, it.key(), it.value() });
		}
	}
	for (auto it = denied.cbegin(); it != denied.cend(); ++it) {
		if (it.value() >= bruteThreshold) {
			findings.append({ Kind::BruteForce, it.key(), it.value() });
		}
	}
	return findings;
}

} // namespace LogScan
