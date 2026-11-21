// Flows › expressions in Python's syntax and Python's way of printing values.
#include "studio/flow/Flow.h"

#include "studio/flow/FlowInternal.h"

#include <QLocale>
#include <QRegularExpression>

#include <cmath>

using namespace Flow::Internal;

namespace Flow {

QVariant evaluate(const QString &expression, const QVariantMap &variables, QString *error)
{
	if (expression.trimmed().isEmpty()) {
		*error = QStringLiteral("empty expression");
		return {};
	}
	Parser p(expression, variables);
	const QVariant v = p.parse();
	*error = p.error();
	return v;
}

QString display(const QVariant &v)
{
	switch (v.typeId()) {
	case QMetaType::Bool: return v.toBool() ? QStringLiteral("True") : QStringLiteral("False");
	case QMetaType::Double: {
		const double d = v.toDouble();
		if (std::isnan(d)) {
			return QStringLiteral("nan");
		}
		if (std::isinf(d)) {
			return d > 0 ? QStringLiteral("inf") : QStringLiteral("-inf");
		}
		QString s = QString::number(d, 'g', QLocale::FloatingPointShortest);
		// Python writes 1e+16 and 3.0 where Qt writes 1e+16 and 3.
		if (!s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e'))) {
			s += QStringLiteral(".0");
		}
		return s;
	}
	case QMetaType::QString: return v.toString();
	default: return QString::number(v.toLongLong());
	}
}

bool isValidName(const QString &name)
{
	static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]{0,63}$"));
	static const QStringList keywords { QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("not"), QStringLiteral("if"), QStringLiteral("else"),
		QStringLiteral("while"), QStringLiteral("for"), QStringLiteral("def"), QStringLiteral("return"), QStringLiteral("True"), QStringLiteral("False"),
		QStringLiteral("None"), QStringLiteral("import"), QStringLiteral("class"), QStringLiteral("in"), QStringLiteral("is"), QStringLiteral("pass"),
		QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("lambda"), QStringLiteral("print"), QStringLiteral("main") };
	return re.match(name).hasMatch() && !keywords.contains(name);
}

} // namespace Flow
