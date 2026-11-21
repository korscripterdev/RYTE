#pragma once

// UiDocument's helpers shared by its files.
#include "studio/ui/UiDocument.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUuid>

#include <algorithm>

namespace UiDocument::Internal {

inline const QList<QPair<Kind, QString>> &kinds()
{
	static const QList<QPair<Kind, QString>> k { { Kind::Text, QStringLiteral("text") }, { Kind::Button, QStringLiteral("button") },
		{ Kind::Box, QStringLiteral("box") }, { Kind::Input, QStringLiteral("input") }, { Kind::Image, QStringLiteral("image") } };
	return k;
}

inline QString colorText(const QColor &c)
{
	return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
}

inline QColor colorFrom(const QJsonValue &v, const QColor &fallback)
{
	const QColor c = QColor::fromString(v.toString());
	return c.isValid() ? c : fallback;
}

inline QString cssColor(const QColor &c)
{
	return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

// The index of the element with `id`, or -1.
inline int indexOfId(const Document &doc, const QString &id)
{
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (doc.elements.at(i).id == id) {
			return i;
		}
	}
	return -1;
}

} // namespace UiDocument::Internal
