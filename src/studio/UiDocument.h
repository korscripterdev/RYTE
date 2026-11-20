#pragma once

#include <QColor>
#include <QList>
#include <QRectF>
#include <QString>

// A screen made in Dev Studio's UI Designer (.ryui, JSON): elements with position, size and style,
// plus the window they sit in. It can be exported as a standalone HTML page.
namespace UiDocument {

constexpr int kFormatVersion = 1;
constexpr qint64 kMaxBytes = 8 * 1024 * 1024;

enum class Kind { Text, Button, Box, Input, Image };
QString kindName(Kind kind);
bool kindFromName(const QString &name, Kind *kind);

struct Element {
	QString id;
	Kind kind = Kind::Box;
	QString name;
	QRectF geometry { 40, 40, 160, 48 };
	QString text;
	QString imagePath; // relative to the .ryui file
	QColor foreground = QColor(0x22, 0x22, 0x22);
	QColor background = QColor(0xff, 0xff, 0xff);
	QColor border = QColor(0xcc, 0xcc, 0xcc);
	double borderWidth = 0;
	double radius = 0;
	double fontSize = 16;
	int fontWeight = 400;
	QString fontFamily;
	double opacity = 1.0;
	double rotation = 0;
	QString align = QStringLiteral("left"); // left, center, right
};

struct Document {
	QString title = QStringLiteral("Untitled");
	int width = 800;
	int height = 600;
	QColor background = QColor(0xf5, 0xf5, 0xf7);
	QList<Element> elements; // back to front
};

Element make(Kind kind, const QPointF &at, int serial);
QByteArray toJson(const Document &doc);
// Validates the size, the JSON and every value (sizes and colours are clamped, unknown kinds skipped).
bool fromJson(const QByteArray &json, Document *doc, QString *error);
QString toHtml(const Document &doc);

} // namespace UiDocument
