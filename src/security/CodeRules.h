#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Built-in security checks: risky code that is easy to recognize on one line, each with why it
// is risky and what to write instead. They need nothing installed; Semgrep (when present) goes
// further. A line with "ryte:ignore-security" is skipped.
namespace CodeRules {

struct Finding
{
	int line = 0; // 0-based
	int column = 0;
	int length = 0;
	QString rule;    // id, for security.disabledRules
	QString title;   // e.g. "SQL built from strings"
	QString why;     // the risk
	QString fix;     // what to write instead
};

QList<Finding> scan(const QString &text, const QString &languageId, const QStringList &disabledRules = {});
QStringList ruleIds();

} // namespace CodeRules
