#pragma once

// The read-only Office readers' helpers shared by their files (XML text and tables).
#include "office/viewers/OfficeDoc.h"

#include "core/Zip.h"

#include <QCollator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <QtEndian>

namespace Office::Internal {

inline QString docTitle(const Zip::Archive &zip)
{
	QString error;
	QXmlStreamReader xml(zip.read(QStringLiteral("docProps/core.xml"), &error));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("title")) {
			return xml.readElementText().trimmed();
		}
	}
	return QString();
}

inline bool on(const QXmlStreamAttributes &a)
{
	const QString v = a.value(QStringLiteral("w:val")).toString();
	return v.isEmpty() || (v != QLatin1String("0") && v != QLatin1String("false") && v != QLatin1String("none"));
}

// Relationship id → target, resolved against the folder of the part that owns them.
inline QHash<QString, QString> relationships(const Zip::Archive &zip, const QString &relsPath, const QString &baseFolder)
{
	QHash<QString, QString> out;
	QString error;
	QXmlStreamReader xml(zip.read(relsPath, &error));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship")) {
			QString target = xml.attributes().value(QStringLiteral("Target")).toString();
			target = target.startsWith(QLatin1Char('/')) ? target.mid(1) : baseFolder + target;
			// "../" inside a package: resolve it, never leave the package.
			QStringList parts;
			for (const QString &p : target.split(QLatin1Char('/'))) {
				if (p == QLatin1String("..")) {
					if (!parts.isEmpty()) {
						parts.removeLast();
					}
				} else if (!p.isEmpty() && p != QLatin1String(".")) {
					parts << p;
				}
			}
			out.insert(xml.attributes().value(QStringLiteral("Id")).toString(), parts.join(QLatin1Char('/')));
		}
	}
	return out;
}

inline QStringList sortedNumbered(const Zip::Archive &zip, const QRegularExpression &re)
{
	QStringList out;
	for (const Zip::Entry &e : zip.entries()) {
		if (re.match(e.name).hasMatch()) {
			out << e.name;
		}
	}
	QCollator c;
	c.setNumericMode(true);
	std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
	return out;
}

inline QString escape(const QString &s)
{
	return s.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

} // namespace Office::Internal
