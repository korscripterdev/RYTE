#include "editor/CodeScreenshot.h"

#include "editor/CodeEditor.h"
#include "office/common/EditorKit.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextLayout>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace CodeScreenshot {

namespace {

constexpr int kMaxLines = 1000;
constexpr qreal kScale = 2.0; // crisp on high-density screens and when shared

QPainterPath smooth(const QList<QPointF> &pts)
{
	QPainterPath path;
	if (pts.isEmpty()) {
		return path;
	}
	path.moveTo(pts.first());
	if (pts.size() == 1) {
		path.lineTo(pts.first() + QPointF(0.01, 0.01));
		return path;
	}
	for (int i = 1; i + 1 < pts.size(); ++i) {
		const QPointF mid = (pts.at(i) + pts.at(i + 1)) / 2;
		path.quadTo(pts.at(i), mid);
	}
	path.lineTo(pts.last());
	return path;
}

void pixelate(QImage &image, const QRectF &logical, int cellLogical)
{
	const qreal dpr = image.devicePixelRatio();
	const QRect r = QRectF(logical.topLeft() * dpr, logical.size() * dpr).toAlignedRect().intersected(image.rect());
	if (r.width() < 2 || r.height() < 2) {
		return;
	}
	const int cell = qMax(2, int(cellLogical * dpr));
	const QImage region = image.copy(r);
	const QImage small = region.scaled(qMax(1, r.width() / cell), qMax(1, r.height() / cell), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	QImage big = small.scaled(r.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
	big.setDevicePixelRatio(dpr); // the painter works in logical coordinates of the image
	QPainter p(&image);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.drawImage(QPointF(r.topLeft()) / dpr, big);
}

} // namespace

QImage renderCode(CodeEditor *editor, int firstLine, int lastLine, bool lineNumbers, bool frame, const QString &title)
{
	const Theme &t = RYTE_THEME.theme();
	QColor bg = t.color("editorBackground");
	if (bg.alpha() < 255) {
		bg = t.color("background").alpha() == 255 ? t.color("background") : QColor(0x1e, 0x1f, 0x24);
	}
	const QColor fg = t.color("text");
	QColor muted = t.color("textMuted");
	muted.setAlpha(150);
	const QFont font = editor->font();
	const QFontMetricsF fm(font);
	const qreal lineHeight = fm.lineSpacing();
	QTextDocument *doc = editor->document();
	lastLine = qMin(lastLine, qMin(doc->blockCount() - 1, firstLine + kMaxLines - 1));

	// Lay every line out with the formats the highlighter gave it.
	QTextOption option;
	option.setTabStopDistance(editor->tabStopDistance());
	option.setWrapMode(QTextOption::NoWrap);
	QList<std::shared_ptr<QTextLayout>> layouts;
	qreal textWidth = 0;
	for (int n = firstLine; n <= lastLine; ++n) {
		const QTextBlock block = doc->findBlockByNumber(n);
		auto layout = std::make_shared<QTextLayout>(block.text(), font);
		layout->setTextOption(option);
		if (block.layout()) {
			// Without the room the editor makes for inlay hints and colour swatches: they aren't drawn here.
			QList<QTextLayout::FormatRange> formats = block.layout()->formats();
			for (QTextLayout::FormatRange &f : formats) {
				f.format.clearProperty(QTextFormat::FontLetterSpacing);
				f.format.clearProperty(QTextFormat::FontLetterSpacingType);
			}
			layout->setFormats(formats);
		}
		layout->beginLayout();
		QTextLine line = layout->createLine();
		if (line.isValid()) {
			line.setLineWidth(1e6);
			line.setPosition(QPointF(0, 0));
		}
		layout->endLayout();
		textWidth = qMax(textWidth, line.isValid() ? line.naturalTextWidth() : 0.0);
		layouts << layout;
	}
	const qreal gutter = lineNumbers ? fm.horizontalAdvance(QString::number(lastLine + 1)) + 22 : 0;
	const qreal pad = 22;
	const qreal titleBar = frame ? 36 : 0;
	const qreal margin = frame ? 44 : 0;
	const QSizeF card(qMax<qreal>(240, gutter + textWidth + pad * 2), titleBar + pad * 2 + lineHeight * layouts.size());
	const QSizeF size(card.width() + margin * 2, card.height() + margin * 2);

	QImage image((size * kScale).toSize(), QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(kScale);
	image.fill(Qt::transparent);
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	if (frame) {
		QLinearGradient g(0, 0, size.width(), size.height());
		const QColor accent = t.color("accent");
		g.setColorAt(0, accent.lighter(135));
		g.setColorAt(1, accent.darker(160));
		p.setPen(Qt::NoPen);
		p.setBrush(g);
		p.drawRoundedRect(QRectF(QPointF(0, 0), size), 18, 18);
		// A soft shadow under the card.
		for (int i = 8; i > 0; --i) {
			p.setBrush(QColor(0, 0, 0, 7));
			p.drawRoundedRect(QRectF(margin - i, margin - i + 6, card.width() + i * 2, card.height() + i * 2), 14 + i, 14 + i);
		}
	}
	const QRectF cardRect(QPointF(margin, margin), card);
	p.setPen(frame ? QPen(QColor(255, 255, 255, 30), 1) : Qt::NoPen);
	p.setBrush(bg);
	p.drawRoundedRect(cardRect, 12, 12);
	if (frame) {
		const QColor dots[] = { QColor(0xff, 0x5f, 0x57), QColor(0xfe, 0xbc, 0x2e), QColor(0x28, 0xc8, 0x40) };
		p.setPen(Qt::NoPen);
		for (int i = 0; i < 3; ++i) {
			p.setBrush(dots[i]);
			p.drawEllipse(QPointF(cardRect.left() + 20 + i * 18, cardRect.top() + titleBar / 2 + 2), 5.5, 5.5);
		}
		if (!title.isEmpty()) {
			QFont tf = QApplication::font();
			if (tf.pointSizeF() > 0) {
				tf.setPointSizeF(tf.pointSizeF() * 0.95);
			}
			p.setFont(tf);
			p.setPen(muted);
			p.drawText(QRectF(cardRect.left(), cardRect.top() + 2, cardRect.width(), titleBar), Qt::AlignCenter, title);
		}
	}
	p.setFont(font);
	const QList<QPair<int, int>> hidden = editor->hiddenRanges();
	const qreal x = cardRect.left() + pad;
	qreal y = cardRect.top() + titleBar + pad;
	for (int i = 0; i < layouts.size(); ++i) {
		if (lineNumbers) {
			p.setPen(muted);
			p.drawText(QRectF(x, y, gutter - 14, lineHeight), Qt::AlignRight | Qt::AlignVCenter, QString::number(firstLine + i + 1));
		}
		p.setPen(fg);
		layouts.at(i)->draw(&p, QPointF(x + gutter, y));
		// Mosaics and masked secrets stay hidden in the picture: tiles from their position only.
		const QTextBlock block = doc->findBlockByNumber(firstLine + i);
		const QTextLine line = layouts.at(i)->lineCount() > 0 ? layouts.at(i)->lineAt(0) : QTextLine();
		for (const auto &[from, to] : hidden) {
			const int a = qMax(from, block.position()) - block.position();
			const int b = qMin(to, block.position() + block.length() - 1) - block.position();
			if (!line.isValid() || b <= a) {
				continue;
			}
			const qreal left = x + gutter + line.cursorToX(a);
			const qreal right = x + gutter + line.cursorToX(b);
			const qreal tile = qMax<qreal>(4, lineHeight / 3);
			p.save();
			p.setPen(Qt::NoPen);
			for (qreal ty = y; ty < y + lineHeight - 0.5; ty += tile) {
				for (qreal tx = left; tx < right - 0.5; tx += tile) {
					const uint h = qHash(QPoint(int((tx - left) / tile) + (firstLine + i) * 131, int((ty - y) / tile)));
					const qreal k = 0.18 + (h % 100) / 100.0 * 0.42;
					p.setBrush(QColor::fromRgbF(bg.redF() + (fg.redF() - bg.redF()) * k, bg.greenF() + (fg.greenF() - bg.greenF()) * k, bg.blueF() + (fg.blueF() - bg.blueF()) * k));
					p.drawRect(QRectF(tx, ty, qMin(tile, right - tx), qMin(tile, y + lineHeight - ty)));
				}
			}
			p.restore();
		}
		y += lineHeight;
	}
	p.end();
	return image;
}

QImage compose(const QImage &base, const QList<Shape> &shapes)
{
	QImage out = base.copy();
	out.setDevicePixelRatio(base.devicePixelRatio());
	for (const Shape &s : shapes) {
		if (s.points.isEmpty()) {
			continue;
		}
		const QPointF a = s.points.first();
		const QPointF b = s.points.last();
		const QRectF box = QRectF(a, b).normalized();
		if (s.tool == Tool::Mosaic) {
			pixelate(out, box, qMax(6, s.width * 3));
			continue;
		}
		QPainter p(&out);
		p.setRenderHint(QPainter::Antialiasing);
		QColor c = s.color;
		switch (s.tool) {
		case Tool::Pencil:
			p.setPen(QPen(c, qMax(1.0, s.width * 0.5), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPolyline(QPolygonF(QList<QPointF>(s.points)));
			break;
		case Tool::Pen:
			p.setPen(QPen(c, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPath(smooth(s.points));
			break;
		case Tool::Brush:
			c.setAlpha(210);
			p.setPen(QPen(c, s.width * 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPath(smooth(s.points));
			break;
		case Tool::Highlighter: {
			c.setAlpha(85);
			p.setPen(QPen(c, s.width * 4.0, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
			p.drawPath(smooth(s.points));
			break;
		}
		case Tool::Rectangle:
			p.setPen(QPen(c, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(box, 6, 6);
			break;
		case Tool::Ellipse:
			p.setPen(QPen(c, s.width));
			p.setBrush(Qt::NoBrush);
			p.drawEllipse(box);
			break;
		case Tool::Arrow: {
			p.setPen(QPen(c, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawLine(a, b);
			const qreal angle = std::atan2(b.y() - a.y(), b.x() - a.x());
			const qreal head = 10 + s.width * 2.5;
			QPolygonF tip;
			tip << b << b - QPointF(std::cos(angle - 0.45) * head, std::sin(angle - 0.45) * head)
				<< b - QPointF(std::cos(angle + 0.45) * head, std::sin(angle + 0.45) * head);
			p.setBrush(c);
			p.drawPolygon(tip);
			break;
		}
		case Tool::Text: {
			QFont f = QApplication::font();
			f.setBold(true);
			f.setPixelSize(13 + s.width * 3);
			p.setFont(f);
			// A halo keeps the text readable on any code.
			QPainterPath path;
			path.addText(a, f, s.text);
			p.setPen(QPen(QColor(0, 0, 0, 160), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPath(path);
			p.fillPath(path, c);
			break;
		}
		case Tool::Mosaic: break;
		}
	}
	return out;
}

// ---- The editing surface -------------------------------------------------------------------

class Dialog::Canvas : public QWidget
{
public:
	explicit Canvas(Dialog *owner)
		: QWidget(owner)
		, m_owner(owner)
	{
		setCursor(Qt::CrossCursor);
		setMouseTracking(false);
	}
	void setImage(const QImage &image)
	{
		m_image = image;
		setFixedSize((QSizeF(image.size()) / image.devicePixelRatio()).toSize());
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		// A checkerboard under transparent corners.
		const int c = 8;
		for (int y = 0; y < height(); y += c) {
			for (int x = 0; x < width(); x += c) {
				p.fillRect(x, y, c, c, ((x / c + y / c) % 2) ? QColor(0x3a, 0x3d, 0x44) : QColor(0x32, 0x35, 0x3b));
			}
		}
		p.drawImage(QPointF(0, 0), m_live.isNull() ? m_image : m_live);
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		if (e->button() != Qt::LeftButton) {
			return;
		}
		Shape s;
		s.tool = m_owner->m_tool;
		s.color = m_owner->m_color;
		s.width = m_owner->m_width;
		s.points << e->position();
		if (s.tool == Tool::Text) {
			bool ok = false;
			s.text = QInputDialog::getText(this, tr("Text"), tr("Text to put on the picture:"), QLineEdit::Normal, QString(), &ok);
			if (ok && !s.text.isEmpty()) {
				m_owner->m_shapes << s;
				m_owner->m_redo.clear();
				m_owner->refresh();
			}
			return;
		}
		m_drawing = true;
		m_current = s;
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!m_drawing) {
			return;
		}
		const bool freehand = m_current.tool == Tool::Pencil || m_current.tool == Tool::Pen || m_current.tool == Tool::Brush || m_current.tool == Tool::Highlighter;
		if (freehand) {
			m_current.points << e->position();
		} else {
			if (m_current.points.size() > 1) {
				m_current.points.removeLast();
			}
			m_current.points << e->position();
		}
		m_live = compose(m_image, { m_current });
		update();
	}
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if (!m_drawing || e->button() != Qt::LeftButton) {
			return;
		}
		m_drawing = false;
		m_live = QImage();
		if (m_current.points.size() == 1 && m_current.tool != Tool::Pencil && m_current.tool != Tool::Pen && m_current.tool != Tool::Brush) {
			update();
			return; // a click without a drag draws no shape
		}
		m_owner->m_shapes << m_current;
		m_owner->m_redo.clear();
		m_owner->refresh();
	}

private:
	Dialog *m_owner;
	QImage m_image;
	QImage m_live;
	Shape m_current;
	bool m_drawing = false;
};

Dialog::Dialog(CodeEditor *editor, QWidget *parent)
	: QDialog(parent)
	, m_editor(editor)
{
	setWindowTitle(tr("Code Screenshot"));
	const QTextCursor c = editor->textCursor();
	if (c.hasSelection()) {
		QTextCursor a(editor->document());
		a.setPosition(c.selectionStart());
		QTextCursor b(editor->document());
		b.setPosition(c.selectionEnd());
		m_first = a.blockNumber();
		m_last = b.blockNumber() - (b.positionInBlock() == 0 && b.blockNumber() > a.blockNumber() ? 1 : 0);
	} else {
		m_first = 0;
		m_last = editor->document()->blockCount() - 1;
	}
	m_title = QFileInfo(editor->filePath()).fileName();

	auto *layout = new QVBoxLayout(this);
	auto *bar = new QToolBar(this);
	bar->setIconSize(QSize(18, 18));
	auto *group = new QButtonGroup(this);
	group->setExclusive(true);
	const struct {
		Tool tool;
		const char *icon;
		const char *tip;
	} tools[] = {
		{ Tool::Pencil, "pencil", QT_TR_NOOP("Pencil: thin lines") },
		{ Tool::Pen, "pen", QT_TR_NOOP("Pen: smooth lines") },
		{ Tool::Brush, "brush", QT_TR_NOOP("Brush: thick strokes") },
		{ Tool::Highlighter, "highlighter", QT_TR_NOOP("Highlighter: see-through marker") },
		{ Tool::Rectangle, "square", QT_TR_NOOP("Rectangle") },
		{ Tool::Ellipse, "circle", QT_TR_NOOP("Ellipse") },
		{ Tool::Arrow, "arrow-up-right", QT_TR_NOOP("Arrow") },
		{ Tool::Text, "font", QT_TR_NOOP("Text: click where it goes") },
		{ Tool::Mosaic, "grid", QT_TR_NOOP("Mosaic: drag over what to hide") },
	};
	for (const auto &tool : tools) {
		QToolButton *b = EditorKit::iconButton(bar, QString::fromLatin1(tool.icon), tr(tool.tip), [this, t = tool.tool] { m_tool = t; }, true);
		group->addButton(b);
		b->setChecked(tool.tool == m_tool);
	}
	bar->addSeparator();
	m_colorButton = EditorKit::button(bar, tr("Colour"), tr("The colour to draw with"), [this] {
		const QColor picked = EditorKit::pickColor(this, m_color, tr("Colour"));
		if (picked.isValid()) {
			m_color = picked;
			EditorKit::setSwatch(m_colorButton, m_color);
		}
	});
	EditorKit::setSwatch(m_colorButton, m_color);
	m_widthBox = new QSpinBox(bar);
	m_widthBox->setRange(1, 20);
	m_widthBox->setValue(m_width);
	m_widthBox->setToolTip(tr("Size"));
	connect(m_widthBox, &QSpinBox::valueChanged, this, [this](int v) { m_width = v; });
	bar->addWidget(m_widthBox);
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] {
		if (!m_shapes.isEmpty()) {
			m_redo << m_shapes.takeLast();
			refresh();
		}
	});
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Shift+Z)"), [this] {
		if (!m_redo.isEmpty()) {
			m_shapes << m_redo.takeLast();
			refresh();
		}
	});
	bar->addSeparator();
	auto *numbers = new QCheckBox(tr("Line numbers"), bar);
	numbers->setChecked(m_lineNumbers);
	connect(numbers, &QCheckBox::toggled, this, [this](bool on) {
		m_lineNumbers = on;
		rebuildBase();
	});
	bar->addWidget(numbers);
	auto *frame = new QCheckBox(tr("Window frame"), bar);
	frame->setChecked(m_frame);
	connect(frame, &QCheckBox::toggled, this, [this](bool on) {
		m_frame = on;
		rebuildBase();
	});
	bar->addWidget(frame);
	layout->addWidget(bar);

	m_scroll = new QScrollArea(this);
	m_scroll->setAlignment(Qt::AlignCenter);
	m_canvas = new Canvas(this);
	m_scroll->setWidget(m_canvas);
	layout->addWidget(m_scroll, 1);

	auto *buttons = new QHBoxLayout;
	auto *hint = new QLabel(tr("Shapes added after a mosaic are not hidden by it. Changing line numbers or the frame clears the drawing."), this);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	buttons->addWidget(hint, 1);
	auto *copy = new QPushButton(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy"), this);
	auto *save = new QPushButton(RYTE_THEME.icon(QStringLiteral("save")), tr("Save PNG…"), this);
	auto *close = new QPushButton(tr("Close"), this);
	buttons->addWidget(copy);
	buttons->addWidget(save);
	buttons->addWidget(close);
	layout->addLayout(buttons);
	connect(copy, &QPushButton::clicked, this, &Dialog::copyImage);
	connect(save, &QPushButton::clicked, this, &Dialog::saveImage);
	connect(close, &QPushButton::clicked, this, &QDialog::accept);

	auto *undo = new QAction(this);
	undo->setShortcut(QKeySequence::Undo);
	connect(undo, &QAction::triggered, this, [this] {
		if (!m_shapes.isEmpty()) {
			m_redo << m_shapes.takeLast();
			refresh();
		}
	});
	addAction(undo);
	auto *redo = new QAction(this);
	redo->setShortcut(QKeySequence::Redo);
	connect(redo, &QAction::triggered, this, [this] {
		if (!m_redo.isEmpty()) {
			m_shapes << m_redo.takeLast();
			refresh();
		}
	});
	addAction(redo);

	rebuildBase();
	resize(qBound(bar->sizeHint().width() + 40, m_canvas->width() + 60, 1200), qMin(820, m_canvas->height() + 160));
}

void Dialog::rebuildBase()
{
	m_base = renderCode(m_editor, m_first, m_last, m_lineNumbers, m_frame, m_title);
	m_shapes.clear(); // positions belong to the old picture
	m_redo.clear();
	refresh();
}

void Dialog::refresh()
{
	m_canvas->setImage(compose(m_base, m_shapes));
}

void Dialog::copyImage()
{
	QApplication::clipboard()->setImage(compose(m_base, m_shapes));
}

void Dialog::saveImage()
{
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
	const QString base = m_title.isEmpty() ? QStringLiteral("code") : QFileInfo(m_title).completeBaseName();
	QString path = QFileDialog::getSaveFileName(this, tr("Save PNG"), QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(base + QStringLiteral(".png")),
		tr("PNG image (*.png)"));
	if (path.isEmpty()) {
		return;
	}
	if (QFileInfo(path).suffix().isEmpty()) {
		path += QStringLiteral(".png");
	}
	QImageWriter writer(path, "png");
	if (!writer.write(compose(m_base, m_shapes))) {
		QMessageBox::warning(this, tr("Save PNG"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), writer.errorString()));
	}
}

} // namespace CodeScreenshot
