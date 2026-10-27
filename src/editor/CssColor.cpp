#include "editor/CssColor.h"

#include <QList>

#include <cmath>

namespace CssColor {

namespace {

QList<double> numbers(const QString &code)
{
	static const QRegularExpression number(QStringLiteral("(-?[\\d.]+)(%?)"));
	QList<double> values;
	auto it = number.globalMatch(code.mid(code.indexOf(QLatin1Char('('))));
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		double v = m.captured(1).toDouble();
		if (!m.captured(2).isEmpty()) {
			v = -v - 1000; // marks a percentage (decoded by the caller)
		}
		values << v;
	}
	return values;
}

double percentOr(double v, double scale)
{
	return v <= -1000 ? (-v - 1000) / 100.0 * scale : v;
}

QString number(double v)
{
	return QString::number(v, 'g', 3);
}

} // namespace

const QRegularExpression &pattern()
{
	static const QRegularExpression re(QStringLiteral(
		"#(?:[0-9a-fA-F]{8}|[0-9a-fA-F]{6}|[0-9a-fA-F]{3,4})\\b"
		"|\\b(?:rgba?|hsla?)\\(\\s*-?[\\d.]+%?\\s*[, ]\\s*-?[\\d.]+%?\\s*[, ]\\s*-?[\\d.]+%?\\s*(?:[,/]\\s*[\\d.]+%?\\s*)?\\)"));
	return re;
}

QColor parse(const QString &code)
{
	if (code.startsWith(QLatin1Char('#'))) {
		QString hex = code.mid(1);
		if (hex.size() == 3 || hex.size() == 4) {
			QString expanded;
			for (const QChar c : hex) {
				expanded += QString(2, c);
			}
			hex = expanded;
		}
		bool ok = false;
		const uint value = hex.toUInt(&ok, 16);
		if (!ok) {
			return {};
		}
		if (hex.size() == 6) {
			return QColor((value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff);
		}
		if (hex.size() == 8) {
			return QColor((value >> 24) & 0xff, (value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff);
		}
		return {};
	}
	const QList<double> v = numbers(code);
	if (v.size() < 3) {
		return {};
	}
	const double alpha = v.size() > 3 ? qBound(0.0, percentOr(v[3], 1.0), 1.0) : 1.0;
	QColor c;
	if (code.startsWith(QLatin1String("rgb"))) {
		c = QColor::fromRgbF(qBound(0.0, percentOr(v[0], 255) / 255.0, 1.0), qBound(0.0, percentOr(v[1], 255) / 255.0, 1.0),
			qBound(0.0, percentOr(v[2], 255) / 255.0, 1.0));
	} else {
		double hue = std::fmod(percentOr(v[0], 360), 360.0);
		if (hue < 0) {
			hue += 360;
		}
		c = QColor::fromHslF(hue / 360.0, qBound(0.0, percentOr(v[1], 1.0), 1.0), qBound(0.0, percentOr(v[2], 1.0), 1.0));
	}
	c.setAlphaF(alpha);
	return c;
}

QString format(const QColor &color, const QString &original)
{
	const bool hasAlpha = color.alpha() < 255;
	if (original.startsWith(QLatin1Char('#'))) {
		const bool upper = original.mid(1) == original.mid(1).toUpper() && original.mid(1) != original.mid(1).toLower();
		QString hex = QStringLiteral("#%1%2%3").arg(color.red(), 2, 16, QLatin1Char('0')).arg(color.green(), 2, 16, QLatin1Char('0')).arg(color.blue(), 2, 16, QLatin1Char('0'));
		if (hasAlpha || original.size() == 9 || original.size() == 5) {
			hex += QStringLiteral("%1").arg(color.alpha(), 2, 16, QLatin1Char('0'));
		}
		// #abc stays short when the new color can be written short too.
		if ((original.size() == 4 || original.size() == 5) && hex.size() >= 7) {
			bool shortable = true;
			for (int i = 1; i + 1 < hex.size(); i += 2) {
				shortable = shortable && hex[i] == hex[i + 1];
			}
			if (shortable) {
				QString s = QStringLiteral("#");
				for (int i = 1; i < hex.size(); i += 2) {
					s += hex[i];
				}
				hex = s;
			}
		}
		return upper ? hex.toUpper() : hex;
	}
	const bool spaces = !original.contains(QLatin1Char(',')); // CSS 4 syntax: rgb(1 2 3 / 50%)
	const QString sep = spaces ? QStringLiteral(" ") : QStringLiteral(", ");
	const QString alphaPart = hasAlpha ? (spaces ? QStringLiteral(" / ") : QStringLiteral(", ")) + number(color.alphaF()) : QString();
	if (original.startsWith(QLatin1String("hsl"))) {
		const double hue = qMax(0.0, color.hslHueF()) * 360.0;
		const QString name = hasAlpha && !spaces ? QStringLiteral("hsla") : QStringLiteral("hsl");
		return name + QLatin1Char('(') + QString::number(qRound(hue)) + sep + QString::number(qRound(color.hslSaturationF() * 100)) + QLatin1Char('%') + sep
			+ QString::number(qRound(color.lightnessF() * 100)) + QLatin1Char('%') + alphaPart + QLatin1Char(')');
	}
	const QString name = hasAlpha && !spaces ? QStringLiteral("rgba") : QStringLiteral("rgb");
	return name + QLatin1Char('(') + QString::number(color.red()) + sep + QString::number(color.green()) + sep + QString::number(color.blue()) + alphaPart
		+ QLatin1Char(')');
}

} // namespace CssColor
