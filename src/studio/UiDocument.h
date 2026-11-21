#pragma once

#include <QColor>
#include <QJsonObject>
#include <QStringList>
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
	QColor gradientTo;		  // invalid: a plain background; else a linear gradient background → gradientTo
	double gradientAngle = 180; // CSS degrees: 180 is top to bottom
	double shadowBlur = 0;		  // 0: no shadow
	QColor shadowColor = QColor(0, 0, 0, 90);
	double shadowY = 4;
	// What the element keeps when the screen size changes: its distance to the left / right edge, its
	// offset from the centre, or both edges (stretch). Same for top / bottom.
	QString anchorX = QStringLiteral("left");  // left, right, center, stretch
	QString anchorY = QStringLiteral("top");   // top, bottom, center, stretch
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
// A Qt Quick (QML) file of the same screen; anchors become QML anchors.
QString toQml(const Document &doc);

// A new screen size: each element moves or stretches as its anchors say.
void resizeScreen(Document &doc, int width, int height);

enum class Align { Left, HCenter, Right, Top, VCenter, Bottom };
// One element lines up with the screen; several with the box around them.
void align(Document &doc, const QStringList &ids, Align how);
// Equal gaps between three or more elements, keeping the outer two in place.
bool distribute(Document &doc, const QStringList &ids, bool horizontal);
enum class Arrange { Row, Column, Grid };
// Lays the elements out in their current order from the top-left one, `gap` apart; Grid uses `columns`.
void arrange(Document &doc, const QStringList &ids, Arrange how, double gap, int columns = 3);

QJsonObject elementToJson(const Element &e);
// Validates and clamps like fromJson; false for an unknown kind.
bool elementFromJson(const QJsonObject &j, Element *e);
// A change set (from the AI or a plugin): { "add": [element…], "update": [{ "id", properties… }],
// "remove": [id…], "screen": { "width", "height", "background" } }. Applies everything or nothing;
// `summary` lists what happened, one line each.
bool applyChanges(Document &doc, const QJsonObject &changes, QStringList *summary, QString *error);

} // namespace UiDocument
