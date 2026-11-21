#include "studio/pixel/PixelDoc.h"

#include "studio/pixel/PixelOps.h"

#include <QBuffer>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>

namespace PixelDoc {

bool Document::operator==(const Document &o) const
{
	if (width != o.width || height != o.height || fps != o.fps || layers.size() != o.layers.size() || frames != o.frames) {
		return false;
	}
	for (int i = 0; i < layers.size(); ++i) {
		if (layers.at(i).name != o.layers.at(i).name || layers.at(i).visible != o.layers.at(i).visible || layers.at(i).opacity != o.layers.at(i).opacity
			|| layers.at(i).blend != o.layers.at(i).blend) {
			return false;
		}
	}
	return true;
}

QStringList blendModes()
{
	return { QStringLiteral("normal"), QStringLiteral("multiply"), QStringLiteral("screen"), QStringLiteral("overlay"), QStringLiteral("add"),
		QStringLiteral("darken"), QStringLiteral("lighten") };
}

namespace {

QPainter::CompositionMode compositionMode(const QString &blend)
{
	static const QHash<QString, QPainter::CompositionMode> modes { { QStringLiteral("multiply"), QPainter::CompositionMode_Multiply },
		{ QStringLiteral("screen"), QPainter::CompositionMode_Screen }, { QStringLiteral("overlay"), QPainter::CompositionMode_Overlay },
		{ QStringLiteral("add"), QPainter::CompositionMode_Plus }, { QStringLiteral("darken"), QPainter::CompositionMode_Darken },
		{ QStringLiteral("lighten"), QPainter::CompositionMode_Lighten } };
	return modes.value(blend, QPainter::CompositionMode_SourceOver);
}

} // namespace

Document make(int width, int height)
{
	Document d;
	d.width = width;
	d.height = height;
	d.layers << Layer { QStringLiteral("Layer 1"), true };
	d.frames << QList<QImage> { PixelOps::blank(width, height) };
	return d;
}

Document fromImage(const QImage &image)
{
	Document d = make(image.width(), image.height());
	d.frames[0][0] = image.convertToFormat(QImage::Format_ARGB32);
	return d;
}

bool fitsBudget(int width, int height, int layers, int frames)
{
	return width > 0 && height > 0 && width <= kMaxSide && height <= kMaxSide && layers > 0 && layers <= kMaxLayers && frames > 0 && frames <= kMaxFrames
		&& qint64(width) * height * layers * frames <= kMaxPixels;
}

QImage composite(const Document &doc, int frame)
{
	QImage out = PixelOps::blank(doc.width, doc.height);
	if (frame < 0 || frame >= doc.frames.size()) {
		return out;
	}
	QPainter p(&out);
	for (int l = 0; l < doc.layers.size(); ++l) {
		const Layer &layer = doc.layers.at(l);
		if (layer.visible && layer.opacity > 0) {
			p.setOpacity(layer.opacity / 100.0);
			p.setCompositionMode(compositionMode(layer.blend));
			p.drawImage(0, 0, doc.frames.at(frame).at(l));
		}
	}
	return out;
}

QImage spriteSheet(const Document &doc)
{
	QImage out = PixelOps::blank(doc.width * int(doc.frames.size()), doc.height);
	QPainter p(&out);
	for (int f = 0; f < doc.frames.size(); ++f) {
		p.drawImage(f * doc.width, 0, composite(doc, f));
	}
	return out;
}

QByteArray toJson(const Document &doc)
{
	QJsonArray layers;
	for (const Layer &l : doc.layers) {
		layers.append(QJsonObject { { QStringLiteral("name"), l.name }, { QStringLiteral("visible"), l.visible }, { QStringLiteral("opacity"), l.opacity },
			{ QStringLiteral("blend"), l.blend } });
	}
	QJsonArray frames;
	for (const QList<QImage> &frame : doc.frames) {
		QJsonArray images;
		for (const QImage &img : frame) {
			QByteArray png;
			QBuffer buffer(&png);
			buffer.open(QIODevice::WriteOnly);
			img.save(&buffer, "PNG");
			images.append(QString::fromLatin1(png.toBase64()));
		}
		frames.append(images);
	}
	return QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), 1 }, { QStringLiteral("width"), doc.width }, { QStringLiteral("height"), doc.height },
							 { QStringLiteral("fps"), doc.fps }, { QStringLiteral("layers"), layers }, { QStringLiteral("frames"), frames } })
		.toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, Document *out, QString *error)
{
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	if (o.isEmpty()) {
		*error = QStringLiteral("Not a Pixel Studio file");
		return false;
	}
	if (o.value(QStringLiteral("formatVersion")).toInt() != 1) {
		*error = QStringLiteral("Made by a newer RYTE (format %1)").arg(o.value(QStringLiteral("formatVersion")).toInt());
		return false;
	}
	Document d;
	d.width = o.value(QStringLiteral("width")).toInt();
	d.height = o.value(QStringLiteral("height")).toInt();
	d.fps = qBound(1, o.value(QStringLiteral("fps")).toInt(8), 60);
	const QJsonArray layers = o.value(QStringLiteral("layers")).toArray();
	const QJsonArray frames = o.value(QStringLiteral("frames")).toArray();
	// The budget first: nothing is decoded for a file that claims too much.
	if (!fitsBudget(d.width, d.height, int(layers.size()), int(frames.size()))) {
		*error = QStringLiteral("The picture is too large or has too many layers or frames");
		return false;
	}
	for (const QJsonValue &v : layers) {
		const QJsonObject l = v.toObject();
		const QString blend = l.value(QStringLiteral("blend")).toString();
		d.layers << Layer { l.value(QStringLiteral("name")).toString().left(100), l.value(QStringLiteral("visible")).toBool(true),
			qBound(0, l.value(QStringLiteral("opacity")).toInt(100), 100), blendModes().contains(blend) ? blend : QStringLiteral("normal") };
	}
	for (const QJsonValue &f : frames) {
		const QJsonArray images = f.toArray();
		if (images.size() != layers.size()) {
			*error = QStringLiteral("A frame does not have one picture per layer");
			return false;
		}
		QList<QImage> frame;
		for (const QJsonValue &v : images) {
			QImage img;
			const QByteArray png = QByteArray::fromBase64(v.toString().toLatin1());
			QBuffer buffer;
			buffer.setData(png);
			QImageReader reader(&buffer, "PNG");
			// Check the stored size before decoding, so a tiny PNG can't claim a huge picture.
			if (reader.size() != QSize(d.width, d.height) || !reader.read(&img)) {
				*error = QStringLiteral("A layer picture is damaged or has the wrong size");
				return false;
			}
			frame << img.convertToFormat(QImage::Format_ARGB32);
		}
		d.frames << frame;
	}
	*out = d;
	return true;
}

bool addLayer(Document &doc, int above, const QString &name)
{
	if (!fitsBudget(doc.width, doc.height, int(doc.layers.size()) + 1, int(doc.frames.size()))) {
		return false;
	}
	const int at = qBound(0, above + 1, int(doc.layers.size()));
	doc.layers.insert(at, Layer { name, true });
	for (QList<QImage> &frame : doc.frames) {
		frame.insert(at, PixelOps::blank(doc.width, doc.height));
	}
	return true;
}

bool removeLayer(Document &doc, int layer)
{
	if (doc.layers.size() <= 1 || layer < 0 || layer >= doc.layers.size()) {
		return false;
	}
	doc.layers.removeAt(layer);
	for (QList<QImage> &frame : doc.frames) {
		frame.removeAt(layer);
	}
	return true;
}

bool moveLayer(Document &doc, int layer, int to)
{
	if (layer < 0 || layer >= doc.layers.size() || to < 0 || to >= doc.layers.size() || to == layer) {
		return false;
	}
	doc.layers.move(layer, to);
	for (QList<QImage> &frame : doc.frames) {
		frame.move(layer, to);
	}
	return true;
}

bool addFrame(Document &doc, int after, bool copy)
{
	if (after < 0 || after >= doc.frames.size() || !fitsBudget(doc.width, doc.height, int(doc.layers.size()), int(doc.frames.size()) + 1)) {
		return false;
	}
	QList<QImage> frame = doc.frames.at(after);
	if (!copy) {
		for (QImage &img : frame) {
			img = PixelOps::blank(doc.width, doc.height);
		}
	}
	doc.frames.insert(after + 1, frame);
	return true;
}

bool removeFrame(Document &doc, int frame)
{
	if (doc.frames.size() <= 1 || frame < 0 || frame >= doc.frames.size()) {
		return false;
	}
	doc.frames.removeAt(frame);
	return true;
}

bool resizeCanvas(Document &doc, int width, int height, bool centre)
{
	if (!fitsBudget(width, height, int(doc.layers.size()), int(doc.frames.size()))) {
		return false;
	}
	const QPoint offset = centre ? QPoint((width - doc.width) / 2, (height - doc.height) / 2) : QPoint();
	for (QList<QImage> &frame : doc.frames) {
		for (QImage &img : frame) {
			QImage out = PixelOps::blank(width, height);
			QPainter p(&out);
			p.setCompositionMode(QPainter::CompositionMode_Source);
			p.drawImage(offset, img);
			p.end();
			img = out;
		}
	}
	doc.width = width;
	doc.height = height;
	return true;
}

namespace {

// GIF's variable-length LZW, packed into 255-byte sub-blocks.
QByteArray lzw(const QList<quint8> &indexes, int minCodeSize)
{
	QByteArray out;
	QByteArray block;
	quint32 bits = 0;
	int bitCount = 0;
	const auto emitCode = [&](int code, int size) {
		bits |= quint32(code) << bitCount;
		bitCount += size;
		while (bitCount >= 8) {
			block.append(char(bits & 0xff));
			bits >>= 8;
			bitCount -= 8;
			if (block.size() == 255) {
				out.append(char(255)).append(block);
				block.clear();
			}
		}
	};
	const int clear = 1 << minCodeSize;
	const int end = clear + 1;
	QHash<quint32, int> table; // (prefix code << 8 | next index) → code
	int next = end + 1;
	int size = minCodeSize + 1;
	emitCode(clear, size);
	int prefix = -1;
	for (quint8 index : indexes) {
		if (prefix < 0) {
			prefix = index;
			continue;
		}
		const quint32 key = (quint32(prefix) << 8) | index;
		const auto it = table.constFind(key);
		if (it != table.constEnd()) {
			prefix = it.value();
			continue;
		}
		emitCode(prefix, size);
		if (next < 4096) {
			table.insert(key, next++);
			if (next > (1 << size) && size < 12) {
				++size;
			}
		} else {
			// The table is full: start over.
			emitCode(clear, size);
			table.clear();
			next = end + 1;
			size = minCodeSize + 1;
		}
		prefix = index;
	}
	if (prefix >= 0) {
		emitCode(prefix, size);
	}
	emitCode(end, size);
	if (bitCount > 0) {
		block.append(char(bits & 0xff));
	}
	if (!block.isEmpty()) {
		out.append(char(block.size())).append(block);
	}
	return out.append(char(0));
}

void put16(QByteArray &out, int v)
{
	out.append(char(v & 0xff)).append(char((v >> 8) & 0xff));
}

} // namespace

QByteArray toGif(const Document &doc, bool *reduced)
{
	if (reduced) {
		*reduced = false;
	}
	QByteArray out("GIF89a");
	put16(out, doc.width);
	put16(out, doc.height);
	out.append(char(0x00)).append(char(0)).append(char(0)); // no global colour table
	// Loop forever (NETSCAPE2.0).
	out.append("\x21\xff\x0bNETSCAPE2.0\x03\x01", 16);
	put16(out, 0);
	out.append(char(0));
	const int delay = qMax(2, qRound(100.0 / qMax(1, doc.fps))); // hundredths of a second
	for (int f = 0; f < doc.frames.size(); ++f) {
		const QImage img = composite(doc, f);
		// Colours: transparent (alpha < 128) is index 0; the rest at full alpha.
		int shift = 0;
		QHash<QRgb, int> palette;
		while (true) {
			palette.clear();
			bool fits = true;
			const quint32 mask = (0xffu << shift) & 0xffu;
			for (int y = 0; y < img.height() && fits; ++y) {
				const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					if (qAlpha(line[x]) < 128) {
						continue;
					}
					const QRgb c = qRgb(qRed(line[x]) & mask, qGreen(line[x]) & mask, qBlue(line[x]) & mask);
					if (!palette.contains(c)) {
						if (palette.size() == 255) {
							fits = false;
							break;
						}
						palette.insert(c, int(palette.size()) + 1);
					}
				}
			}
			if (fits) {
				break;
			}
			++shift;
			if (reduced) {
				*reduced = true;
			}
		}
		const quint32 mask = (0xffu << shift) & 0xffu;
		int depth = 1; // colour table of 2^depth entries
		while ((1 << depth) < palette.size() + 1) {
			++depth;
		}
		QList<quint8> indexes;
		indexes.reserve(img.width() * img.height());
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				indexes << quint8(qAlpha(line[x]) < 128 ? 0 : palette.value(qRgb(qRed(line[x]) & mask, qGreen(line[x]) & mask, qBlue(line[x]) & mask)));
			}
		}
		// Graphic control: restore to background after the frame (so transparency works), delay, transparent index 0.
		out.append("\x21\xf9\x04", 3).append(char(0x09));
		put16(out, delay);
		out.append(char(0)).append(char(0));
		out.append(char(0x2c));
		put16(out, 0);
		put16(out, 0);
		put16(out, doc.width);
		put16(out, doc.height);
		out.append(char(0x80 | (depth - 1))); // local colour table
		QByteArray table(3 << depth, '\0');
		for (auto it = palette.cbegin(); it != palette.cend(); ++it) {
			table[it.value() * 3] = char(qRed(it.key()));
			table[it.value() * 3 + 1] = char(qGreen(it.key()));
			table[it.value() * 3 + 2] = char(qBlue(it.key()));
		}
		out.append(table);
		const int minCodeSize = qMax(2, depth);
		out.append(char(minCodeSize));
		out.append(lzw(indexes, minCodeSize));
	}
	return out.append(char(0x3b));
}

bool fromAnimation(const QString &path, Document *out, QString *error)
{
	QImageReader reader(path);
	const QSize size = reader.size();
	const int count = qMax(1, reader.imageCount());
	if (!fitsBudget(size.width(), size.height(), 1, qMin(count, kMaxFrames + 1))) {
		*error = QStringLiteral("The animation is too large or has too many frames (up to %1)").arg(kMaxFrames);
		return false;
	}
	Document d;
	d.width = size.width();
	d.height = size.height();
	d.layers << Layer { QStringLiteral("Layer 1"), true };
	int delay = 0;
	while (d.frames.size() < kMaxFrames) {
		const int next = reader.nextImageDelay();
		QImage img;
		if (!reader.read(&img)) {
			break;
		}
		if (delay <= 0 && next > 0) {
			delay = next;
		}
		img = img.convertToFormat(QImage::Format_ARGB32);
		if (img.size() != size) {
			img = img.copy(0, 0, size.width(), size.height()); // a frame never grows the canvas
		}
		d.frames << QList<QImage> { img };
		if (!reader.supportsAnimation() || !reader.canRead()) {
			break;
		}
	}
	if (d.frames.isEmpty()) {
		*error = reader.errorString();
		return false;
	}
	d.fps = delay > 0 ? qBound(1, qRound(1000.0 / delay), 60) : 8;
	*out = d;
	return true;
}

QList<QColor> parsePalette(const QByteArray &data, QString *error)
{
	QList<QColor> out;
	const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
	static const QRegularExpression triple(QStringLiteral(R"(^\s*(\d{1,3})\s+(\d{1,3})\s+(\d{1,3})(?:\s|$))"));
	static const QRegularExpression hex(QStringLiteral(R"(^\s*#?([0-9A-Fa-f]{6})(?:[0-9A-Fa-f]{2})?\s*$)"));
	const bool jasc = lines.value(0).trimmed() == QLatin1String("JASC-PAL");
	for (int i = 0; i < lines.size() && out.size() < 256; ++i) {
		const QString line = lines.at(i).trimmed();
		// GIMP's header lines and comments; JASC's version and count lines.
		if (line.isEmpty() || (line.startsWith(QLatin1Char(0x23)) && line.size() != 7) || line.startsWith(QLatin1String("GIMP")) || line.startsWith(QLatin1String("Name:"))
			|| line.startsWith(QLatin1String("Columns:")) || (jasc && i < 3)) {
			continue;
		}
		QRegularExpressionMatch m = triple.match(line);
		if (m.hasMatch()) {
			const int r = m.captured(1).toInt(), g = m.captured(2).toInt(), b = m.captured(3).toInt();
			if (r <= 255 && g <= 255 && b <= 255) {
				out << QColor(r, g, b);
			}
			continue;
		}
		m = hex.match(line);
		if (m.hasMatch()) {
			out << QColor(QLatin1Char('#') + m.captured(1));
		}
	}
	if (out.isEmpty() && error) {
		*error = QStringLiteral("No colours found (GIMP .gpl, JASC .pal or one RRGGBB per line)");
	}
	return out;
}

} // namespace PixelDoc
