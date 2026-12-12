#include "logview/LogFilter.h"

#include <QRegularExpression>

namespace LogFilter {

Level level(const QString &line)
{
	static const QRegularExpression error(QStringLiteral("\\b(error|err|fatal|critical|crit|panic|exception|traceback|failed|failure|severe)\\b"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression warning(QStringLiteral("\\b(warn|warning|deprecated)\\b"), QRegularExpression::CaseInsensitiveOption);
	if (error.match(line).hasMatch()) return Level::Error;
	if (warning.match(line).hasMatch()) return Level::Warning;
	return Level::None;
}

QStringList terms(const QString &text)
{
	QStringList out;
	for (const QString &t : text.split(QLatin1Char(','))) {
		if (!t.trimmed().isEmpty()) out << t.trimmed();
	}
	return out;
}

QList<int> filter(const QStringList &lines, const QString &show, const QString &hide, bool problems)
{
	const QStringList in = terms(show), out = terms(hide);
	QList<int> keep;
	keep.reserve(lines.size());
	for (int i = 0; i < lines.size(); ++i) {
		const QString &l = lines.at(i);
		if (problems && level(l) == Level::None) continue;
		bool ok = in.isEmpty();
		for (const QString &t : in) {
			if (l.contains(t, Qt::CaseInsensitive)) {
				ok = true;
				break;
			}
		}
		for (const QString &t : out) {
			if (ok && l.contains(t, Qt::CaseInsensitive)) ok = false;
		}
		if (ok) keep << i;
	}
	return keep;
}

} // namespace LogFilter
