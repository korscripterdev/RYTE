#pragma once

// The presentation editor's pieces shared by its files: the slide canvas, the slide show and helpers.
#include "office/slides/SlideEditor.h"

#include "office/common/EditorKit.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <cmath>

using namespace Slides;

class SlideCanvas : public QWidget
{
public:
	explicit SlideCanvas(SlideEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setMinimumSize(320, 200);
	}
	int selected = -1;

	void finishText()
	{
		if (!m_text) {
			return;
		}
		QTextEdit *t = m_text;
		m_text = nullptr;
		const int slide = m_editor->currentSlide();
		const int index = m_textElement;
		const QList<Paragraph> paras = fromTextDocument(*t->document(), m_editor->presentation().slides[slide].elements[index]);
		t->deleteLater();
		m_editor->edit(SlideEditor::tr("Edit Text"), [slide, index, paras](Presentation &p) { p.slides[slide].elements[index].paragraphs = paras; });
		update();
	}

protected:
	double scale() const
	{
		const QSize s = m_editor->presentation().size;
		return qMin((width() - 40.0) / s.width(), (height() - 40.0) / s.height());
	}
	QPointF origin() const
	{
		const QSize s = m_editor->presentation().size;
		return QPointF((width() - s.width() * scale()) / 2, (height() - s.height() * scale()) / 2);
	}
	QPointF toSlide(QPointF p) const { return (p - origin()) / scale(); }
	QRectF toWidget(const QRectF &r) const { return QRectF(origin() + r.topLeft() * scale(), r.size() * scale()); }

	const Slide *slide() const
	{
		const Presentation &p = m_editor->presentation();
		return m_editor->currentSlide() < p.slides.size() ? &p.slides[m_editor->currentSlide()] : nullptr;
	}

	QList<QRectF> handles(const QRectF &r) const
	{
		const QRectF w = toWidget(r);
		QList<QRectF> out;
		for (const QPointF &c : { w.topLeft(), QPointF(w.center().x(), w.top()), w.topRight(), QPointF(w.right(), w.center().y()), w.bottomRight(),
				 QPointF(w.center().x(), w.bottom()), w.bottomLeft(), QPointF(w.left(), w.center().y()) }) {
			out << QRectF(c - QPointF(4, 4), QSizeF(8, 8));
		}
		return out;
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), palette().color(QPalette::Window).darker(108));
		const Slide *s = slide();
		if (!s) {
			return;
		}
		const QSize size = m_editor->presentation().size;
		p.fillRect(toWidget(QRectF(QPointF(3, 3), QSizeF(size))), QColor(0, 0, 0, 50));
		p.save();
		p.translate(origin());
		p.scale(scale(), scale());
		Slide shown = *s;
		if (m_dragging && selected >= 0 && selected < shown.elements.size()) {
			shown.elements[selected].rect = m_dragRect;
		}
		Slides::paint(p, shown, size, m_text ? m_textElement : -1);
		p.restore();
		if (selected >= 0 && selected < shown.elements.size()) {
			const QRectF r = toWidget(shown.elements[selected].rect);
			p.setPen(QPen(QColor(0x2f, 0x81, 0xf7), 1.5, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawRect(r);
			p.setPen(QPen(QColor(0x2f, 0x81, 0xf7), 1));
			p.setBrush(Qt::white);
			for (const QRectF &h : handles(shown.elements[selected].rect)) {
				p.drawRect(h);
			}
		}
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		finishText();
		setFocus();
		const Slide *s = slide();
		if (!s || e->button() != Qt::LeftButton) {
			return;
		}
		m_press = e->position();
		if (selected >= 0 && selected < s->elements.size()) {
			const QList<QRectF> hs = handles(s->elements[selected].rect);
			for (int i = 0; i < hs.size(); ++i) {
				if (hs[i].adjusted(-3, -3, 3, 3).contains(e->position())) {
					m_handle = i;
					m_dragging = true;
					m_start = m_dragRect = s->elements[selected].rect;
					return;
				}
			}
		}
		const QPointF pt = toSlide(e->position());
		selected = -1;
		for (int i = int(s->elements.size()) - 1; i >= 0; --i) {
			if (s->elements[i].rect.adjusted(-4, -4, 4, 4).contains(pt)) {
				selected = i;
				break;
			}
		}
		if (selected >= 0) {
			m_handle = -1;
			m_dragging = true;
			m_start = m_dragRect = s->elements[selected].rect;
		}
		m_editor->selectionChanged();
		update();
	}

	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!m_dragging) {
			return;
		}
		const QPointF d = (e->position() - m_press) / scale();
		QRectF r = m_start;
		if (m_handle < 0) {
			r.translate(d);
			// Snap to the slide's centre lines and edges within 6 px.
			const QSize size = m_editor->presentation().size;
			const double snap = 6 / scale();
			if (std::fabs(r.center().x() - size.width() / 2.0) < snap) r.moveCenter(QPointF(size.width() / 2.0, r.center().y()));
			if (std::fabs(r.center().y() - size.height() / 2.0) < snap) r.moveCenter(QPointF(r.center().x(), size.height() / 2.0));
			if (std::fabs(r.left()) < snap) r.moveLeft(0);
			if (std::fabs(r.top()) < snap) r.moveTop(0);
		} else {
			const int h = m_handle;
			if (h == 0 || h == 6 || h == 7) r.setLeft(m_start.left() + d.x());
			if (h == 2 || h == 3 || h == 4) r.setRight(m_start.right() + d.x());
			if (h == 0 || h == 1 || h == 2) r.setTop(m_start.top() + d.y());
			if (h == 4 || h == 5 || h == 6) r.setBottom(m_start.bottom() + d.y());
			if (e->modifiers() & Qt::ShiftModifier && m_start.height() > 0) {
				r.setHeight(r.width() * m_start.height() / m_start.width()); // keep the proportions
			}
			r = r.normalized();
			if (r.width() < 8) r.setWidth(8);
			if (r.height() < 8) r.setHeight(8);
		}
		m_dragRect = r;
		update();
	}

	void mouseReleaseEvent(QMouseEvent *) override
	{
		if (!m_dragging) {
			return;
		}
		m_dragging = false;
		if (m_dragRect != m_start && selected >= 0) {
			const int slide = m_editor->currentSlide(), index = selected;
			const QRectF r = m_dragRect;
			m_editor->edit(m_handle < 0 ? SlideEditor::tr("Move") : SlideEditor::tr("Resize"), [slide, index, r](Presentation &p) { p.slides[slide].elements[index].rect = r; });
		}
		update();
	}

	void mouseDoubleClickEvent(QMouseEvent *e) override
	{
		const Slide *s = slide();
		if (!s || selected < 0 || selected >= s->elements.size()) {
			return;
		}
		const Element &el = s->elements[selected];
		if (el.kind == Element::Image) {
			return;
		}
		Q_UNUSED(e);
		m_textElement = selected;
		m_text = new QTextEdit(this);
		m_text->setFrameShape(QFrame::NoFrame);
		m_text->setStyleSheet(QStringLiteral("QTextEdit { background: rgba(255,255,255,235); color: black; }"));
		toTextDocument(el, m_text->document());
		// The editor shows the text at the canvas' zoom.
		const double z = scale();
		QFont f = m_text->document()->defaultFont();
		f.setPointSizeF(qMax(4.0, el.defaultSize * z));
		m_text->document()->setDefaultFont(f);
		QTextCursor all(m_text->document());
		all.select(QTextCursor::Document);
		// Scale every run's size to the zoom too; sizes are scaled back when the text is read.
		for (QTextBlock b = m_text->document()->begin(); b.isValid(); b = b.next()) {
			for (auto it = b.begin(); !it.atEnd(); ++it) {
				QTextCursor c(m_text->document());
				c.setPosition(it.fragment().position());
				c.setPosition(it.fragment().position() + it.fragment().length(), QTextCursor::KeepAnchor);
				QTextCharFormat cf;
				cf.setFontPointSize(qMax(4.0, it.fragment().charFormat().fontPointSize() * z));
				c.mergeCharFormat(cf);
			}
		}
		m_zoom = z;
		m_text->setGeometry(toWidget(el.rect).toRect().adjusted(0, 0, 0, qMax(0, int(40 * z))));
		m_text->show();
		m_text->setFocus();
		m_text->moveCursor(QTextCursor::End);
		m_text->installEventFilter(this);
		update();
	}

	bool eventFilter(QObject *o, QEvent *e) override
	{
		if (o == m_text && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
			unzoomText();
			finishText();
			return true;
		}
		if (o == m_text && e->type() == QEvent::FocusOut) {
			QTimer::singleShot(0, this, [this] {
				if (m_text && !m_text->hasFocus()) {
					unzoomText();
					finishText();
				}
			});
		}
		return QWidget::eventFilter(o, e);
	}

	void unzoomText()
	{
		if (!m_text || m_zoom <= 0) {
			return;
		}
		QTextDocument *doc = m_text->document();
		for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
			for (auto it = b.begin(); !it.atEnd(); ++it) {
				QTextCursor c(doc);
				c.setPosition(it.fragment().position());
				c.setPosition(it.fragment().position() + it.fragment().length(), QTextCursor::KeepAnchor);
				QTextCharFormat cf;
				const double pt = it.fragment().charFormat().fontPointSize();
				cf.setFontPointSize(qMax(1.0, std::round(pt / m_zoom * 2) / 2));
				c.mergeCharFormat(cf);
			}
		}
		m_zoom = 0;
	}

	void keyPressEvent(QKeyEvent *e) override
	{
		const Slide *s = slide();
		if (!s || selected < 0 || selected >= s->elements.size()) {
			QWidget::keyPressEvent(e);
			return;
		}
		const int slideIndex = m_editor->currentSlide(), index = selected;
		const double step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
		QPointF d;
		switch (e->key()) {
		case Qt::Key_Delete:
		case Qt::Key_Backspace:
			selected = -1;
			m_editor->edit(SlideEditor::tr("Delete"), [slideIndex, index](Presentation &p) { p.slides[slideIndex].elements.removeAt(index); });
			m_editor->selectionChanged();
			return;
		case Qt::Key_Left: d = QPointF(-step, 0); break;
		case Qt::Key_Right: d = QPointF(step, 0); break;
		case Qt::Key_Up: d = QPointF(0, -step); break;
		case Qt::Key_Down: d = QPointF(0, step); break;
		case Qt::Key_Return:
		case Qt::Key_F2:
			mouseDoubleClickEvent(nullptr);
			return;
		default:
			QWidget::keyPressEvent(e);
			return;
		}
		m_editor->edit(SlideEditor::tr("Move"), [slideIndex, index, d](Presentation &p) { p.slides[slideIndex].elements[index].rect.translate(d); }, true);
	}

private:
	SlideEditor *m_editor;
	QPointF m_press;
	QRectF m_start, m_dragRect;
	int m_handle = -1;
	bool m_dragging = false;
	QTextEdit *m_text = nullptr;
	int m_textElement = -1;
	double m_zoom = 0;
};

namespace SlideParts {

class SlideShow : public QWidget
{
public:
	SlideShow(const Presentation &p, int from) : m_p(p), m_index(qBound(0, from, int(p.slides.size()) - 1))
	{
		setAttribute(Qt::WA_DeleteOnClose);
		setWindowFlag(Qt::FramelessWindowHint);
		setCursor(Qt::BlankCursor);
		m_timer.setInterval(16);
		connect(&m_timer, &QTimer::timeout, this, [this] {
			m_progress = qMin(1.0, m_progress + 0.06);
			if (m_progress >= 1.0) m_timer.stop();
			update();
		});
	}
	void go(int index)
	{
		if (index < 0 || index >= m_p.slides.size()) {
			if (index >= m_p.slides.size()) close();
			return;
		}
		m_previous = grab().toImage();
		m_index = index;
		m_progress = m_p.slides[index].transition == QLatin1String("none") ? 1.0 : 0.0;
		m_timer.start();
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), Qt::black);
		const QSize s = m_p.size;
		const double sc = qMin(width() / double(s.width()), height() / double(s.height()));
		const QPointF o((width() - s.width() * sc) / 2, (height() - s.height() * sc) / 2);
		const QString t = m_p.slides[m_index].transition;
		if (m_progress < 1.0 && !m_previous.isNull()) {
			p.drawImage(0, 0, m_previous);
		}
		p.save();
		if (m_progress < 1.0 && t == QLatin1String("fade")) {
			p.setOpacity(m_progress);
		} else if (m_progress < 1.0 && t == QLatin1String("push")) {
			p.translate(0, height() * (1 - m_progress));
		} else if (m_progress < 1.0 && t == QLatin1String("wipe")) {
			p.setClipRect(QRectF(0, 0, width() * m_progress, height()));
		}
		p.translate(o);
		p.scale(sc, sc);
		Slides::paint(p, m_p.slides[m_index], s);
		p.restore();
	}
	void keyPressEvent(QKeyEvent *e) override
	{
		switch (e->key()) {
		case Qt::Key_Escape: close(); break;
		case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_Space: case Qt::Key_PageDown: case Qt::Key_Return: go(m_index + 1); break;
		case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_PageUp: case Qt::Key_Backspace: go(m_index - 1); break;
		case Qt::Key_Home: go(0); break;
		case Qt::Key_End: go(int(m_p.slides.size()) - 1); break;
		default: QWidget::keyPressEvent(e);
		}
	}
	void mousePressEvent(QMouseEvent *e) override { go(e->button() == Qt::RightButton ? m_index - 1 : m_index + 1); }

private:
	Presentation m_p;
	int m_index;
	double m_progress = 1.0;
	QImage m_previous;
	QTimer m_timer;
};

inline QString layoutLabel(const QString &id)
{
	if (id == QLatin1String("title")) return QCoreApplication::translate("SlideEditor", "Title Slide");
	if (id == QLatin1String("titleContent")) return QCoreApplication::translate("SlideEditor", "Title and Content");
	if (id == QLatin1String("sectionHeader")) return QCoreApplication::translate("SlideEditor", "Section Header");
	if (id == QLatin1String("twoContent")) return QCoreApplication::translate("SlideEditor", "Two Columns");
	return QCoreApplication::translate("SlideEditor", "Blank");
}

inline QString shapeLabel(const QString &id)
{
	static const QHash<QString, const char *> names { { QStringLiteral("rect"), QT_TRANSLATE_NOOP("SlideEditor", "Rectangle") },
		{ QStringLiteral("roundRect"), QT_TRANSLATE_NOOP("SlideEditor", "Rounded Rectangle") }, { QStringLiteral("ellipse"), QT_TRANSLATE_NOOP("SlideEditor", "Ellipse") },
		{ QStringLiteral("triangle"), QT_TRANSLATE_NOOP("SlideEditor", "Triangle") }, { QStringLiteral("diamond"), QT_TRANSLATE_NOOP("SlideEditor", "Diamond") },
		{ QStringLiteral("hexagon"), QT_TRANSLATE_NOOP("SlideEditor", "Hexagon") }, { QStringLiteral("rightArrow"), QT_TRANSLATE_NOOP("SlideEditor", "Arrow") },
		{ QStringLiteral("star5"), QT_TRANSLATE_NOOP("SlideEditor", "Star") }, { QStringLiteral("line"), QT_TRANSLATE_NOOP("SlideEditor", "Line") } };
	return QCoreApplication::translate("SlideEditor", names.value(id, "Shape"));
}

inline QString themeLabel(const QString &id)
{
	static const QHash<QString, const char *> names { { QStringLiteral("light"), QT_TRANSLATE_NOOP("SlideEditor", "Light") },
		{ QStringLiteral("dark"), QT_TRANSLATE_NOOP("SlideEditor", "Dark") }, { QStringLiteral("ocean"), QT_TRANSLATE_NOOP("SlideEditor", "Ocean") },
		{ QStringLiteral("forest"), QT_TRANSLATE_NOOP("SlideEditor", "Forest") }, { QStringLiteral("sunset"), QT_TRANSLATE_NOOP("SlideEditor", "Sunset") },
		{ QStringLiteral("mono"), QT_TRANSLATE_NOOP("SlideEditor", "Monochrome") } };
	return QCoreApplication::translate("SlideEditor", names.value(id, "Theme"));
}

} // namespace SlideParts
