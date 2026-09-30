#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

struct FontFileInfo {
	QString format;            // TrueType, OpenType (CFF), WOFF, WOFF2, Collection
	QByteArray sfnt;           // decoded TrueType/OpenType data usable by Qt
	QMap<int, QString> names;  // OpenType 'name' table by nameID
	QStringList tables;
	int glyphCount = 0;
	int unitsPerEm = 0;
	bool isVariable = false;
	QString error;

	QString name(int id) const { return names.value(id); }
	QString family() const;
	QString style() const;
};

namespace FontDecoder {

// Decodes TTF/OTF/TTC as-is and converts WOFF/WOFF2 to plain sfnt data.
bool decode(const QByteArray &raw, FontFileInfo *out);
bool woff2Supported();

}
