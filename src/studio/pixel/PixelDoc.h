#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

// Pixel Studio's document: layers (shared by every frame) × animation frames, all ARGB32 images of
// one size. QImage is implicitly shared, so copying a whole document for an undo step only copies
// the one image that a stroke changed.
//
// .rypix (JSON): { "formatVersion": 1, "width", "height", "fps",
//                  "layers": [{ "name", "visible", "opacity", "blend" }], "frames": [[base64 PNG per layer]] }
namespace PixelDoc {

constexpr int kMaxSide = 12000; // photos from cameras fit
constexpr int kMaxLayers = 64;
constexpr int kMaxFrames = 256;
constexpr qint64 kMaxPixels = 128LL * 1024 * 1024; // width × height × layers × frames (512 MB)

struct Layer {
	QString name;
	bool visible = true;
	int opacity = 100;							// percent
	QString blend = QStringLiteral("normal"); // normal, multiply, screen, overlay, add, darken, lighten
};
QStringList blendModes();

struct Document {
	int width = 32;
	int height = 32;
	int fps = 8;
	QList<Layer> layers;		 // bottom to top
	QList<QList<QImage>> frames; // frames[f][layer]
	bool operator==(const Document &o) const;
};

Document make(int width, int height); // one layer, one frame
Document fromImage(const QImage &image);
// The visible layers of a frame, bottom to top.
QImage composite(const Document &doc, int frame);
// Every frame side by side, left to right.
QImage spriteSheet(const Document &doc);
bool fitsBudget(int width, int height, int layers, int frames);

QByteArray toJson(const Document &doc);
// Validates the size, counts, pixel budget and every image; false with `error` set otherwise.
bool fromJson(const QByteArray &json, Document *doc, QString *error);

// Edits; each keeps every frame's layer list in step. False when a limit or index forbids it.
bool addLayer(Document &doc, int above, const QString &name);
bool removeLayer(Document &doc, int layer); // never the last one
bool moveLayer(Document &doc, int layer, int to);
bool addFrame(Document &doc, int after, bool copy); // a copy of `after`, or empty
bool removeFrame(Document &doc, int frame);			// never the last one
// A new canvas size for every layer and frame; the pictures stay at the top-left or the centre.
bool resizeCanvas(Document &doc, int width, int height, bool centre);

// An animated GIF of every frame (looping, transparency kept). A frame with more than 255 colours
// is reduced by dropping low colour bits; `reduced` says whether that happened.
QByteArray toGif(const Document &doc, bool *reduced = nullptr);

// An animated GIF (or any image file Qt reads frame by frame) as one layer per frame; the frame
// delay becomes the fps. Checked against the same limits as .rypix before decoding everything.
bool fromAnimation(const QString &path, Document *doc, QString *error);

// A palette file: GIMP (.gpl), JASC/Paint Shop Pro (.pal), or one colour per line (.hex / .txt,
// "RRGGBB" or "#RRGGBB"). At most 256 colours; empty with `error` set when nothing is read.
QList<QColor> parsePalette(const QByteArray &data, QString *error);

} // namespace PixelDoc
