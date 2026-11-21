#include "office/SlideEditor.h"

#include "office/EditorKit.h"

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

// ---- Canvas -----------------------------------------------------------------------------------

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

// ---- Slide show ------------------------------------------------------------------------------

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

// ---- Editor ----------------------------------------------------------------------------------

namespace {

QString layoutLabel(const QString &id)
{
	if (id == QLatin1String("title")) return QCoreApplication::translate("SlideEditor", "Title Slide");
	if (id == QLatin1String("titleContent")) return QCoreApplication::translate("SlideEditor", "Title and Content");
	if (id == QLatin1String("sectionHeader")) return QCoreApplication::translate("SlideEditor", "Section Header");
	if (id == QLatin1String("twoContent")) return QCoreApplication::translate("SlideEditor", "Two Columns");
	return QCoreApplication::translate("SlideEditor", "Blank");
}

QString shapeLabel(const QString &id)
{
	static const QHash<QString, const char *> names { { QStringLiteral("rect"), QT_TRANSLATE_NOOP("SlideEditor", "Rectangle") },
		{ QStringLiteral("roundRect"), QT_TRANSLATE_NOOP("SlideEditor", "Rounded Rectangle") }, { QStringLiteral("ellipse"), QT_TRANSLATE_NOOP("SlideEditor", "Ellipse") },
		{ QStringLiteral("triangle"), QT_TRANSLATE_NOOP("SlideEditor", "Triangle") }, { QStringLiteral("diamond"), QT_TRANSLATE_NOOP("SlideEditor", "Diamond") },
		{ QStringLiteral("hexagon"), QT_TRANSLATE_NOOP("SlideEditor", "Hexagon") }, { QStringLiteral("rightArrow"), QT_TRANSLATE_NOOP("SlideEditor", "Arrow") },
		{ QStringLiteral("star5"), QT_TRANSLATE_NOOP("SlideEditor", "Star") }, { QStringLiteral("line"), QT_TRANSLATE_NOOP("SlideEditor", "Line") } };
	return QCoreApplication::translate("SlideEditor", names.value(id, "Shape"));
}

QString themeLabel(const QString &id)
{
	static const QHash<QString, const char *> names { { QStringLiteral("light"), QT_TRANSLATE_NOOP("SlideEditor", "Light") },
		{ QStringLiteral("dark"), QT_TRANSLATE_NOOP("SlideEditor", "Dark") }, { QStringLiteral("ocean"), QT_TRANSLATE_NOOP("SlideEditor", "Ocean") },
		{ QStringLiteral("forest"), QT_TRANSLATE_NOOP("SlideEditor", "Forest") }, { QStringLiteral("sunset"), QT_TRANSLATE_NOOP("SlideEditor", "Sunset") },
		{ QStringLiteral("mono"), QT_TRANSLATE_NOOP("SlideEditor", "Monochrome") } };
	return QCoreApplication::translate("SlideEditor", names.value(id, "Theme"));
}

} // namespace

bool SlideEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("pptx"), QStringLiteral("ppsx"), QStringLiteral("potx"), QStringLiteral("ppt") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

bool SlideEditor::createEmpty(const QString &path, QString *error)
{
	return Slides::save(path, makeNew(), error);
}

SlideEditor::SlideEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo->setUndoLimit(200);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_canvas = new SlideCanvas(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	auto *split = new QSplitter(this);
	m_thumbs = new QListWidget(split);
	m_thumbs->setViewMode(QListView::ListMode);
	m_thumbs->setIconSize(QSize(176, 99));
	m_thumbs->setDragDropMode(QAbstractItemView::InternalMove);
	m_thumbs->setContextMenuPolicy(Qt::CustomContextMenu);
	m_thumbs->setMinimumWidth(150);
	auto *center = new QWidget(split);
	auto *cl = new QVBoxLayout(center);
	cl->setContentsMargins(0, 0, 0, 0);
	auto *vsplit = new QSplitter(Qt::Vertical, center);
	vsplit->addWidget(m_canvas);
	m_notes = new QPlainTextEdit(vsplit);
	m_notes->setPlaceholderText(tr("Speaker notes"));
	vsplit->setSizes({ 600, 90 });
	cl->addWidget(vsplit);
	m_canvas->setParent(vsplit);
	vsplit->insertWidget(0, m_canvas);

	auto *props = new QWidget(split);
	auto *form = new QFormLayout(props);
	const auto spin = [props](double max, const QString &suffix) {
		auto *s = new QDoubleSpinBox(props);
		s->setRange(-max, max);
		s->setDecimals(0);
		s->setSuffix(suffix);
		return s;
	};
	m_x = spin(10000, tr(" px"));
	m_y = spin(10000, tr(" px"));
	m_w = spin(10000, tr(" px"));
	m_h = spin(10000, tr(" px"));
	m_rot = spin(360, QStringLiteral("°"));
	m_size = spin(400, tr(" pt"));
	m_size->setRange(4, 400);
	m_transition = new QComboBox(props);
	m_transition->addItem(tr("None"), QStringLiteral("none"));
	m_transition->addItem(tr("Fade"), QStringLiteral("fade"));
	m_transition->addItem(tr("Push"), QStringLiteral("push"));
	m_transition->addItem(tr("Wipe"), QStringLiteral("wipe"));
	form->addRow(tr("X"), m_x);
	form->addRow(tr("Y"), m_y);
	form->addRow(tr("Width"), m_w);
	form->addRow(tr("Height"), m_h);
	form->addRow(tr("Rotation"), m_rot);
	form->addRow(tr("Text size"), m_size);
	const auto propButton = [this, form, props](const QString &label, std::function<void()> fn) {
		auto *b = new QToolButton(props);
		b->setText(label);
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, [fn = std::move(fn)] { fn(); });
		form->addRow(b);
		return b;
	};
	const auto editSelected = [this](const QString &label, std::function<void(Element &)> fn) {
		const int s = m_current, i = m_canvas->selected;
		if (i < 0) return;
		edit(label, [s, i, fn](Presentation &p) { fn(p.slides[s].elements[i]); });
	};
	propButton(tr("Fill Colour…"), [this, editSelected] {
		const QColor c = EditorKit::pickColor(this, Qt::white, tr("Fill"), true);
		editSelected(tr("Fill"), [c](Element &e) { e.fill = c; });
	});
	propButton(tr("Line Colour…"), [this, editSelected] {
		const QColor c = EditorKit::pickColor(this, Qt::black, tr("Line"), true);
		editSelected(tr("Line"), [c](Element &e) { e.line = c; });
	});
	propButton(tr("Text Colour…"), [this, editSelected] {
		const QColor c = EditorKit::pickColor(this, Qt::black, tr("Text Colour"));
		if (c.isValid()) editSelected(tr("Text Colour"), [c](Element &e) { e.defaultColor = c; for (Paragraph &p : e.paragraphs) for (Run &r : p.runs) r.color = QColor(); });
	});
	propButton(tr("Bold"), [editSelected] {
		editSelected(SlideEditor::tr("Bold"), [](Element &e) {
			const bool on = !(e.paragraphs.value(0).runs.value(0).bold);
			for (Paragraph &p : e.paragraphs) for (Run &r : p.runs) r.bold = on;
		});
	});
	auto *alignRow = new QWidget(props);
	auto *al = new QHBoxLayout(alignRow);
	al->setContentsMargins(0, 0, 0, 0);
	for (int a = 0; a < 3; ++a) {
		auto *b = new QToolButton(alignRow);
		b->setText(a == 0 ? tr("Left") : a == 1 ? tr("Centre") : tr("Right"));
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, [editSelected, a] { editSelected(SlideEditor::tr("Align"), [a](Element &e) { for (Paragraph &p : e.paragraphs) p.align = a; }); });
		al->addWidget(b);
	}
	form->addRow(tr("Align"), alignRow);
	auto *valign = new QComboBox(props);
	valign->addItems({ tr("Top"), tr("Middle"), tr("Bottom") });
	form->addRow(tr("Vertical"), valign);
	connect(valign, &QComboBox::activated, this, [editSelected](int v) { editSelected(SlideEditor::tr("Align"), [v](Element &e) { e.valign = v; }); });
	propButton(tr("Bring to Front"), [this] {
		const int s = m_current, i = m_canvas->selected;
		if (i < 0) return;
		edit(tr("Bring to Front"), [s, i](Presentation &p) { p.slides[s].elements.move(i, int(p.slides[s].elements.size()) - 1); });
		m_canvas->selected = int(m_doc.slides[s].elements.size()) - 1;
	});
	propButton(tr("Send to Back"), [this] {
		const int s = m_current, i = m_canvas->selected;
		if (i < 0) return;
		edit(tr("Send to Back"), [s, i](Presentation &p) { p.slides[s].elements.move(i, 0); });
		m_canvas->selected = 0;
	});
	propButton(tr("Duplicate"), [this] {
		const int s = m_current, i = m_canvas->selected;
		if (i < 0) return;
		edit(tr("Duplicate"), [s, i](Presentation &p) {
			Element e = p.slides[s].elements[i];
			e.rect.translate(20, 20);
			p.slides[s].elements << e;
		});
		m_canvas->selected = int(m_doc.slides[s].elements.size()) - 1;
	});
	form->addRow(tr("Transition"), m_transition);
	split->addWidget(m_thumbs);
	split->addWidget(center);
	split->addWidget(props);
	split->setStretchFactor(1, 1);
	split->setSizes({ 190, 800, 220 });
	layout->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);

	const auto geometryChanged = [this] {
		if (m_updating || m_canvas->selected < 0) return;
		const int s = m_current, i = m_canvas->selected;
		const QRectF r(m_x->value(), m_y->value(), qMax(1.0, m_w->value()), qMax(1.0, m_h->value()));
		const double rot = m_rot->value();
		edit(tr("Position"), [s, i, r, rot](Presentation &p) {
			p.slides[s].elements[i].rect = r;
			p.slides[s].elements[i].rotation = rot;
		}, true);
	};
	for (QDoubleSpinBox *b : { m_x, m_y, m_w, m_h, m_rot }) {
		connect(b, &QDoubleSpinBox::editingFinished, this, geometryChanged);
	}
	connect(m_size, &QDoubleSpinBox::editingFinished, this, [this, editSelected] {
		if (m_updating) return;
		const double pt = m_size->value();
		editSelected(tr("Text Size"), [pt](Element &e) {
			e.defaultSize = pt;
			for (Paragraph &p : e.paragraphs) for (Run &r : p.runs) r.size = 0;
		});
	});
	connect(m_transition, &QComboBox::activated, this, [this](int) {
		const int s = m_current;
		const QString t = m_transition->currentData().toString();
		edit(tr("Transition"), [s, t](Presentation &p) { p.slides[s].transition = t; });
	});
	connect(m_notes, &QPlainTextEdit::textChanged, this, [this] {
		if (m_updating) return;
		const int s = m_current;
		const QString text = m_notes->toPlainText();
		edit(tr("Notes"), [s, text](Presentation &p) { p.slides[s].notes = text; }, true);
	});
	connect(m_thumbs, &QListWidget::currentRowChanged, this, [this](int row) {
		if (!m_updating && row >= 0) setCurrent(row);
	});
	connect(m_thumbs->model(), &QAbstractItemModel::rowsMoved, this, [this](const QModelIndex &, int from, int, const QModelIndex &, int to) {
		if (m_updating) return;
		const int target = to > from ? to - 1 : to;
		edit(tr("Move Slide"), [from, target](Presentation &p) { p.slides.move(from, target); });
		setCurrent(target);
	});
	connect(m_thumbs, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pt) {
		QMenu menu(this);
		for (const QString &id : layoutIds()) {
			menu.addAction(tr("New Slide: %1").arg(layoutLabel(id)), this, [this, id] { addSlide(id); });
		}
		menu.addSeparator();
		menu.addAction(tr("Duplicate Slide"), this, [this] {
			const int s = m_current;
			edit(tr("Duplicate Slide"), [s](Presentation &p) { p.slides.insert(s + 1, p.slides[s]); });
			setCurrent(s + 1);
		});
		QAction *del = menu.addAction(tr("Delete Slide"), this, [this] {
			const int s = m_current;
			edit(tr("Delete Slide"), [s](Presentation &p) { p.slides.removeAt(s); });
			setCurrent(qMin(s, int(m_doc.slides.size()) - 1));
		});
		del->setEnabled(m_doc.slides.size() > 1);
		menu.exec(m_thumbs->mapToGlobal(pt));
	});
	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence::Undo, [this] { m_undo->undo(); });
	shortcut(QKeySequence::Redo, [this] { m_undo->redo(); });
	shortcut(QKeySequence(Qt::Key_F5), [this] { present(0); });
	shortcut(QKeySequence(QStringLiteral("Shift+F5")), [this] { present(m_current); });
	shortcut(QKeySequence(QStringLiteral("Ctrl+M")), [this] { addSlide(QStringLiteral("titleContent")); });
	reload();
}

void SlideEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	QMenu *exp = EditorKit::menuButton(bar, tr("Export"), tr("PDF, pictures, outline"));
	EditorKit::add(exp, tr("PDF…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export PDF"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".pdf"), tr("PDF (*.pdf)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	EditorKit::add(exp, tr("Slides as PNG Pictures…"), [this] { exportImages(); });
	EditorKit::add(exp, tr("Outline as Markdown…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Outline"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".md"), tr("Markdown (*.md)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	EditorKit::add(exp, tr("PowerPoint (.pptx)…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export PowerPoint"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".pptx"), tr("PowerPoint (*.pptx)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	bar->addSeparator();
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	QMenu *slide = EditorKit::menuButton(bar, tr("New Slide"), tr("A new slide after this one (Ctrl+M)"));
	for (const QString &id : layoutIds()) {
		EditorKit::add(slide, layoutLabel(id), [this, id] { addSlide(id); });
	}
	EditorKit::button(bar, tr("Text"), tr("A text box"), [this] {
		Element e;
		e.kind = Element::Text;
		e.rect = QRectF(m_doc.size.width() * 0.3, m_doc.size.height() * 0.4, m_doc.size.width() * 0.4, 80);
		e.setPlain(tr("Text"));
		addElement(e);
	});
	QMenu *shapes = EditorKit::menuButton(bar, tr("Shape"), tr("Rectangles, ellipses, arrows…"));
	for (const QString &id : { QStringLiteral("rect"), QStringLiteral("roundRect"), QStringLiteral("ellipse"), QStringLiteral("triangle"), QStringLiteral("diamond"),
			 QStringLiteral("hexagon"), QStringLiteral("rightArrow"), QStringLiteral("star5"), QStringLiteral("line") }) {
		EditorKit::add(shapes, shapeLabel(id), [this, id] {
			Element e;
			e.kind = Element::Shape;
			e.shape = id;
			e.rect = QRectF(m_doc.size.width() * 0.4, m_doc.size.height() * 0.35, 220, id == QLatin1String("line") ? 2 : 160);
			e.fill = id == QLatin1String("line") ? QColor() : QColor(0x43, 0x72, 0xc4);
			e.line = id == QLatin1String("line") ? QColor(0x40, 0x40, 0x40) : QColor();
			e.defaultColor = Qt::white;
			addElement(e);
		});
	}
	EditorKit::button(bar, tr("Picture"), tr("Insert a picture"), [this] {
		const QString file = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QFileInfo(m_path).absolutePath(), tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.webp)"));
		if (file.isEmpty()) return;
		QFile f(file);
		if (!f.open(QIODevice::ReadOnly) || f.size() > 64LL * 1024 * 1024) return;
		Element e;
		e.kind = Element::Image;
		e.image = f.readAll();
		QImage img;
		if (!img.loadFromData(e.image)) {
			EditorKit::showError(this, tr("Insert Picture"), tr("The picture could not be read"));
			return;
		}
		const double scale = qMin(1.0, qMin(m_doc.size.width() * 0.7 / img.width(), m_doc.size.height() * 0.7 / img.height()));
		e.rect = QRectF(0, 0, img.width() * scale, img.height() * scale);
		e.rect.moveCenter(QPointF(m_doc.size.width() / 2.0, m_doc.size.height() / 2.0));
		addElement(e);
	});
	bar->addSeparator();
	EditorKit::button(bar, tr("Background"), tr("This slide's background colour"), [this] {
		const QColor c = EditorKit::pickColor(this, m_doc.slides.value(m_current).background, tr("Background"));
		if (!c.isValid()) return;
		const int s = m_current;
		edit(tr("Background"), [s, c](Presentation &p) { p.slides[s].background = c; });
	});
	QMenu *theme = EditorKit::menuButton(bar, tr("Theme"), tr("Colours for every slide"));
	for (const Theme &t : themes()) {
		EditorKit::add(theme, themeLabel(t.id), [this, t] { edit(tr("Theme"), [t](Presentation &p) { applyTheme(p, t); }); });
	}
	bar->addSeparator();
	EditorKit::button(bar, tr("▶ Present"), tr("Slide show from the start (F5); Shift+F5 from this slide"), [this] { present(0); });
}

QString SlideEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool SlideEditor::isModified() const
{
	return m_modified;
}

void SlideEditor::reload()
{
	QString error;
	Presentation p;
	if (!QFileInfo::exists(m_path)) {
		p = makeNew();
		m_nativeSave = true;
	} else if (!Slides::open(m_path, &p, &m_nativeSave, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
		p = makeNew();
	}
	QStringList notes = p.warnings;
	if (!m_nativeSave && error.isEmpty()) {
		notes.prepend(tr("RYTE cannot write .%1 files: saving asks for a new file (PPTX keeps the most).").arg(QFileInfo(m_path).suffix().toLower()));
	}
	if (error.isEmpty()) {
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	m_doc = p;
	m_undo->clear();
	m_modified = false;
	m_canvas->selected = -1;
	m_current = 0;
	refreshThumbnails();
	setCurrent(0);
	emit modificationChanged(false);
}

void SlideEditor::edit(const QString &label, const std::function<void(Presentation &)> &fn, bool merge)
{
	class Step : public QUndoCommand
	{
	public:
		Step(SlideEditor *e, const Presentation &before, const Presentation &after, const QString &text, int id)
			: QUndoCommand(text), m_e(e), m_before(before), m_after(after), m_id(id) { }
		void undo() override { apply(m_before); }
		void redo() override
		{
			if (m_first) {
				m_first = false;
				return;
			}
			apply(m_after);
		}
		int id() const override { return m_id; }
		bool mergeWith(const QUndoCommand *other) override
		{
			if (other->id() != m_id || other->text() != text()) return false;
			m_after = static_cast<const Step *>(other)->m_after;
			return true;
		}

	private:
		void apply(const Presentation &p)
		{
			m_e->m_doc = p;
			m_e->m_modified = true;
			m_e->m_current = qBound(0, m_e->m_current, int(p.slides.size()) - 1);
			m_e->refreshThumbnails();
			m_e->m_canvas->selected = -1;
			m_e->m_canvas->update();
			m_e->refreshProperties();
			emit m_e->modificationChanged(true);
		}
		SlideEditor *m_e;
		Presentation m_before, m_after;
		int m_id;
		bool m_first = true;
	};
	const Presentation before = m_doc;
	fn(m_doc);
	if (m_doc.slides.isEmpty()) {
		m_doc.slides << makeSlide(QStringLiteral("blank"), m_doc.size);
	}
	m_undo->push(new Step(this, before, m_doc, label, merge ? 7 : -1));
	m_modified = true;
	m_current = qBound(0, m_current, int(m_doc.slides.size()) - 1);
	if (m_canvas->selected >= m_doc.slides[m_current].elements.size()) {
		m_canvas->selected = -1;
	}
	refreshThumbnails();
	m_canvas->update();
	refreshProperties();
	emit modificationChanged(true);
}

void SlideEditor::refreshThumbnails()
{
	m_updating = true;
	if (m_thumbs->count() != m_doc.slides.size()) {
		m_thumbs->clear();
		for (int i = 0; i < m_doc.slides.size(); ++i) {
			m_thumbs->addItem(QString::number(i + 1));
		}
	}
	for (int i = 0; i < m_doc.slides.size(); ++i) {
		m_thumbs->item(i)->setIcon(QIcon(QPixmap::fromImage(Slides::render(m_doc.slides[i], m_doc.size, 176))));
		m_thumbs->item(i)->setText(QString::number(i + 1));
	}
	m_thumbs->setCurrentRow(m_current);
	m_status->setText(tr("Slide %1 of %2").arg(m_current + 1).arg(m_doc.slides.size()));
	m_updating = false;
}

void SlideEditor::setCurrent(int slide)
{
	m_canvas->finishText();
	m_current = qBound(0, slide, int(m_doc.slides.size()) - 1);
	m_canvas->selected = -1;
	m_updating = true;
	m_thumbs->setCurrentRow(m_current);
	m_notes->setPlainText(m_doc.slides[m_current].notes);
	m_transition->setCurrentIndex(qMax(0, m_transition->findData(m_doc.slides[m_current].transition)));
	m_updating = false;
	m_status->setText(tr("Slide %1 of %2").arg(m_current + 1).arg(m_doc.slides.size()));
	m_canvas->update();
	refreshProperties();
}

void SlideEditor::selectionChanged()
{
	refreshProperties();
}

void SlideEditor::refreshProperties()
{
	m_updating = true;
	const int i = m_canvas->selected;
	const bool has = i >= 0 && m_current < m_doc.slides.size() && i < m_doc.slides[m_current].elements.size();
	for (QDoubleSpinBox *b : { m_x, m_y, m_w, m_h, m_rot, m_size }) {
		b->setEnabled(has);
	}
	if (has) {
		const Element &e = m_doc.slides[m_current].elements[i];
		m_x->setValue(e.rect.x());
		m_y->setValue(e.rect.y());
		m_w->setValue(e.rect.width());
		m_h->setValue(e.rect.height());
		m_rot->setValue(e.rotation);
		m_size->setValue(e.defaultSize);
	}
	m_updating = false;
}

void SlideEditor::addSlide(const QString &layout)
{
	const int at = m_current + 1;
	const QSize size = m_doc.size;
	const QColor bg = m_doc.slides.value(m_current).background;
	edit(tr("New Slide"), [at, layout, size, bg](Presentation &p) {
		Slide s = makeSlide(layout, size);
		s.background = bg;
		p.slides.insert(qMin(at, int(p.slides.size())), s);
	});
	setCurrent(at);
}

void SlideEditor::addElement(Element element)
{
	const int s = m_current;
	edit(tr("Insert"), [s, element](Presentation &p) { p.slides[s].elements << element; });
	m_canvas->selected = int(m_doc.slides[s].elements.size()) - 1;
	m_canvas->update();
	refreshProperties();
}

void SlideEditor::present(int from)
{
	m_canvas->finishText();
	auto *show = new SlideShow(m_doc, from);
	QScreen *screen = window()->screen();
	show->setGeometry(screen ? screen->geometry() : QRect(0, 0, 1280, 720));
	show->showFullScreen();
	show->activateWindow();
	show->setFocus();
}

void SlideEditor::exportImages()
{
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Export Slides as Pictures"), QFileInfo(m_path).absolutePath());
	if (folder.isEmpty()) {
		return;
	}
	const QString base = QFileInfo(m_path).completeBaseName();
	for (int i = 0; i < m_doc.slides.size(); ++i) {
		Slides::render(m_doc.slides[i], m_doc.size, 1920).save(QDir(folder).filePath(QStringLiteral("%1-%2.png").arg(base).arg(i + 1, 2, 10, QLatin1Char('0'))));
	}
	m_status->setText(tr("%n slide(s) saved as pictures", nullptr, int(m_doc.slides.size())));
}

bool SlideEditor::save()
{
	m_canvas->finishText();
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Presentation"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".pptx"), tr("PowerPoint (*.pptx)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool SlideEditor::saveAs(const QString &path)
{
	QString error;
	if (!Slides::save(path, m_doc, &error)) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	if (QFileInfo(path).suffix().compare(QLatin1String("pptx"), Qt::CaseInsensitive) == 0) {
		m_path = path;
		m_nativeSave = true;
		m_modified = false;
		m_notice->hide();
		emit titleChanged();
		emit modificationChanged(false);
	}
	return true;
}

QJsonObject SlideEditor::scriptState(const QJsonObject &) const
{
	QJsonArray slides;
	for (const Slide &s : m_doc.slides) {
		QJsonArray elements;
		for (const Element &e : s.elements) {
			elements.append(QJsonObject { { "kind", e.kind == Element::Text ? "text" : e.kind == Element::Shape ? "shape" : "image" }, { "shape", e.shape },
				{ "role", e.role }, { "text", e.plain() }, { "x", e.rect.x() }, { "y", e.rect.y() }, { "width", e.rect.width() }, { "height", e.rect.height() },
				{ "fill", e.fill.isValid() ? e.fill.name() : QString() }, { "size", e.defaultSize } });
		}
		slides.append(QJsonObject { { "elements", elements }, { "background", s.background.name() }, { "notes", s.notes }, { "transition", s.transition } });
	}
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "width", m_doc.size.width() }, { "height", m_doc.size.height() }, { "current", m_current },
		{ "slides", slides } };
}

// Operations: { "op": "addSlide", "layout"?, "at"? }, { "op": "deleteSlide", "slide" }, { "op": "addText", "slide", "text", "x", "y", "width", "height", "size"? },
// { "op": "addShape", "slide", "shape", "x", "y", "width", "height", "fill"? }, { "op": "setText", "slide", "element", "text" },
// { "op": "move", "slide", "element", "x", "y", "width"?, "height"? }, { "op": "remove", "slide", "element" }, { "op": "notes", "slide", "text" },
// { "op": "background", "slide", "color" }, { "op": "theme", "id" }
bool SlideEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Presentation p = m_doc;
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		const int s = o.value(QStringLiteral("slide")).toInt(m_current);
		const bool needsSlide = op != QLatin1String("addSlide") && op != QLatin1String("theme");
		if (needsSlide && (s < 0 || s >= p.slides.size())) {
			*error = QStringLiteral("No slide %1").arg(s);
			return false;
		}
		const int el = o.value(QStringLiteral("element")).toInt(-1);
		const bool needsElement = op == QLatin1String("setText") || op == QLatin1String("move") || op == QLatin1String("remove");
		if (needsElement && (el < 0 || el >= p.slides[s].elements.size())) {
			*error = QStringLiteral("No element %1 on slide %2").arg(el).arg(s);
			return false;
		}
		const QRectF rect(o.value(QStringLiteral("x")).toDouble(100), o.value(QStringLiteral("y")).toDouble(100), o.value(QStringLiteral("width")).toDouble(400),
			o.value(QStringLiteral("height")).toDouble(100));
		if (op == QLatin1String("addSlide")) {
			const QString layout = o.value(QStringLiteral("layout")).toString(QStringLiteral("titleContent"));
			p.slides.insert(qBound(0, o.value(QStringLiteral("at")).toInt(int(p.slides.size())), int(p.slides.size())),
				makeSlide(layoutIds().contains(layout) ? layout : QStringLiteral("blank"), p.size));
		} else if (op == QLatin1String("deleteSlide")) {
			p.slides.removeAt(s);
		} else if (op == QLatin1String("addText")) {
			Element e;
			e.rect = rect;
			e.defaultSize = o.value(QStringLiteral("size")).toDouble(24);
			e.setPlain(o.value(QStringLiteral("text")).toString());
			p.slides[s].elements << e;
		} else if (op == QLatin1String("addShape")) {
			Element e;
			e.kind = Element::Shape;
			e.shape = o.value(QStringLiteral("shape")).toString(QStringLiteral("rect"));
			e.rect = rect;
			e.fill = QColor(o.value(QStringLiteral("fill")).toString(QStringLiteral("#4372c4")));
			e.setPlain(o.value(QStringLiteral("text")).toString());
			p.slides[s].elements << e;
		} else if (op == QLatin1String("setText")) {
			p.slides[s].elements[el].setPlain(o.value(QStringLiteral("text")).toString());
		} else if (op == QLatin1String("move")) {
			QRectF r = p.slides[s].elements[el].rect;
			r.moveTo(o.value(QStringLiteral("x")).toDouble(r.x()), o.value(QStringLiteral("y")).toDouble(r.y()));
			r.setWidth(o.value(QStringLiteral("width")).toDouble(r.width()));
			r.setHeight(o.value(QStringLiteral("height")).toDouble(r.height()));
			p.slides[s].elements[el].rect = r;
		} else if (op == QLatin1String("remove")) {
			p.slides[s].elements.removeAt(el);
		} else if (op == QLatin1String("notes")) {
			p.slides[s].notes = o.value(QStringLiteral("text")).toString();
		} else if (op == QLatin1String("background")) {
			p.slides[s].background = QColor(o.value(QStringLiteral("color")).toString());
		} else if (op == QLatin1String("theme")) {
			bool found = false;
			for (const Theme &t : themes()) {
				if (t.id == o.value(QStringLiteral("id")).toString()) {
					applyTheme(p, t);
					found = true;
				}
			}
			if (!found) {
				*error = QStringLiteral("No theme \"%1\"").arg(o.value(QStringLiteral("id")).toString());
				return false;
			}
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&p](Presentation &target) { target = p; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
