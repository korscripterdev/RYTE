#include "studio/UiDesigner.h"

#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsObject>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QShortcut>
#include <QStandardPaths>
#include <QSplitter>
#include <QSpinBox>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QtMath>

namespace {

constexpr double kSnap = 8;

// The whole document before and after one change.
class DocCommand : public QUndoCommand
{
public:
	DocCommand(UiDocument::Document *doc, const UiDocument::Document &before, const UiDocument::Document &after, std::function<void()> apply)
		: m_doc(doc)
		, m_before(before)
		, m_after(after)
		, m_apply(std::move(apply))
	{
	}
	void undo() override
	{
		*m_doc = m_before;
		m_apply();
	}
	void redo() override
	{
		*m_doc = m_after;
		m_apply();
	}

private:
	UiDocument::Document *m_doc;
	UiDocument::Document m_before;
	UiDocument::Document m_after;
	std::function<void()> m_apply;
};

// One element on the canvas, drawn the way the HTML export shows it.
class ElementItem : public QGraphicsObject
{
public:
	ElementItem(const UiDocument::Element &e, const QString &baseDir, UiDesigner *owner)
		: m_e(e)
		, m_owner(owner)
	{
		setPos(e.geometry.topLeft());
		setRotation(e.rotation);
		setOpacity(e.opacity);
		setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
		setData(0, e.id);
		if (e.kind == UiDocument::Kind::Image && !e.imagePath.isEmpty()) {
			m_image.load(QDir(baseDir).filePath(e.imagePath));
		}
	}
	QRectF boundingRect() const override
	{
		const qreal s = m_e.shadowBlur / 2 + qAbs(m_e.shadowY);
		return QRectF(QPointF(), m_e.geometry.size()).adjusted(-2 - s, -2 - s, 2 + s, 2 + s);
	}
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
	{
		p->setRenderHint(QPainter::Antialiasing);
		const QRectF r(QPointF(), m_e.geometry.size());
		const qreal half = m_e.borderWidth / 2;
		if (m_e.shadowBlur > 0) {
			// A soft shadow from a few widening translucent layers.
			const int steps = 6;
			p->setPen(Qt::NoPen);
			for (int i = steps; i >= 1; --i) {
				QColor c = m_e.shadowColor;
				c.setAlphaF(c.alphaF() / steps);
				const qreal grow = m_e.shadowBlur * i / steps / 2;
				p->setBrush(c);
				p->drawRoundedRect(r.translated(0, m_e.shadowY).adjusted(-grow, -grow, grow, grow), m_e.radius + grow, m_e.radius + grow);
			}
		}
		p->setPen(m_e.borderWidth > 0 ? QPen(m_e.border, m_e.borderWidth) : Qt::NoPen);
		if (m_e.gradientTo.isValid()) {
			// CSS angle: 0deg points up, 180deg down.
			const qreal rad = qDegreesToRadians(m_e.gradientAngle);
			const QPointF dir(qSin(rad), -qCos(rad));
			const QPointF c = r.center();
			const qreal len = (qAbs(dir.x()) * r.width() + qAbs(dir.y()) * r.height()) / 2;
			QLinearGradient g(c - dir * len, c + dir * len);
			g.setColorAt(0, m_e.background);
			g.setColorAt(1, m_e.gradientTo);
			p->setBrush(g);
		} else {
			p->setBrush(m_e.background);
		}
		p->drawRoundedRect(r.adjusted(half, half, -half, -half), m_e.radius, m_e.radius);
		if (!m_image.isNull()) {
			QPainterPath clip;
			clip.addRoundedRect(r, m_e.radius, m_e.radius);
			p->save();
			p->setClipPath(clip);
			p->drawImage(r, m_image.scaled(r.size().toSize(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
			p->restore();
		}
		if (!m_e.text.isEmpty() && m_e.kind != UiDocument::Kind::Image) {
			QFont f = p->font();
			if (!m_e.fontFamily.isEmpty()) {
				f.setFamily(m_e.fontFamily);
			}
			f.setPixelSize(qMax(1, int(m_e.fontSize)));
			f.setWeight(QFont::Weight(m_e.fontWeight));
			p->setFont(f);
			p->setPen(m_e.foreground);
			const Qt::Alignment h = m_e.align == QLatin1String("center") ? Qt::AlignHCenter : m_e.align == QLatin1String("right") ? Qt::AlignRight : Qt::AlignLeft;
			p->drawText(r.adjusted(10, 0, -10, 0), h | Qt::AlignVCenter, m_e.text);
		}
		if (isSelected()) {
			p->setPen(QPen(QColor(61, 109, 242), 1.5, Qt::DashLine));
			p->setBrush(Qt::NoBrush);
			p->drawRect(r.adjusted(-1, -1, 1, 1));
		}
	}

protected:
	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
	{
		if (change == ItemPositionChange) {
			// Snap to the grid while dragging; Alt drags freely.
			QPointF p = value.toPointF();
			if (!(QApplication::keyboardModifiers() & Qt::AltModifier)) {
				p = QPointF(qRound(p.x() / kSnap) * kSnap, qRound(p.y() / kSnap) * kSnap);
			}
			return p;
		}
		return QGraphicsObject::itemChange(change, value);
	}
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
	{
		QGraphicsObject::mouseReleaseEvent(event);
		m_owner->commitMoves();
	}

private:
	UiDocument::Element m_e;
	UiDesigner *m_owner;
	QImage m_image;
};

QPushButton *colorButton(QWidget *parent)
{
	auto *b = new QPushButton(parent);
	b->setFixedHeight(24);
	return b;
}

void paintColorButton(QPushButton *b, const QColor &c)
{
	b->setText(c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb));
	b->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border-radius: 4px; }")
						 .arg(c.name(QColor::HexArgb), c.lightness() > 140 || c.alpha() < 100 ? QStringLiteral("#000") : QStringLiteral("#fff")));
}

} // namespace

UiDesigner::UiDesigner(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("dev"));
	m_undo = new QUndoStack(this);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);

	auto *bar = new QHBoxLayout;
	const auto button = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		bar->addWidget(b);
		return b;
	};
	const QList<QPair<UiDocument::Kind, QString>> adds { { UiDocument::Kind::Text, tr("+ Text") }, { UiDocument::Kind::Button, tr("+ Button") },
		{ UiDocument::Kind::Box, tr("+ Box") }, { UiDocument::Kind::Input, tr("+ Input") }, { UiDocument::Kind::Image, tr("+ Image…") } };
	for (const auto &a : adds) {
		const UiDocument::Kind kind = a.first;
		connect(button(a.second, QString()), &QToolButton::clicked, this, [this, kind] { addElement(kind); });
	}
	bar->addSpacing(8);
	QToolButton *duplicate = button(tr("Duplicate"), tr("Copy the selected element (Ctrl+D)"));
	QToolButton *remove = button(tr("Delete"), tr("Delete the selected element (Delete)"));
	QToolButton *front = button(tr("To Front"), tr("Bring to front"));
	QToolButton *back = button(tr("To Back"), tr("Send to back"));
	bar->addStretch(1);
	layout->addLayout(bar);
	bar = new QHBoxLayout; // second row: history, screen and output
	QToolButton *undo = button(tr("Undo"), tr("Undo (Ctrl+Z)"));
	QToolButton *redo = button(tr("Redo"), tr("Redo (Ctrl+Shift+Z)"));
	bar->addStretch(1);
	auto *screen = m_screen = new QComboBox(this);
	const QList<QPair<QString, QSize>> sizes { { tr("Desktop 1280×800"), { 1280, 800 } }, { tr("Window 800×600"), { 800, 600 } },
		{ tr("Phone 390×844"), { 390, 844 } }, { tr("Tablet 820×1180"), { 820, 1180 } } };
	for (const auto &s : sizes) {
		screen->addItem(s.first, s.second);
	}
	screen->addItem(tr("Custom…"));
	screen->setToolTip(tr("Screen size"));
	bar->addWidget(screen);
	QToolButton *preview = button(tr("Preview"), tr("Export as HTML and show it"));
	QToolButton *exportButton = button(tr("Export HTML…"), tr("Save the screen as a standalone HTML page"));
	QToolButton *exportQmlButton = button(tr("Export QML…"), tr("Save the screen as a Qt Quick (QML) file, anchors included"));
	QToolButton *exportReactButton = button(tr("Export React…"), tr("Save the screen as a React component (JSX)"));
	layout->addLayout(bar);
	// Align and arrange: on the selection (several with Ctrl/⌘-click or a drag on empty space).
	QToolButton *alignButton = new QToolButton(this);
	alignButton->setText(tr("Align"));
	alignButton->setToolTip(tr("Line up the selected elements; one element lines up with the screen"));
	alignButton->setAutoRaise(true);
	alignButton->setPopupMode(QToolButton::InstantPopup);
	auto *alignMenu = new QMenu(alignButton);
	const QList<QPair<QString, UiDocument::Align>> aligns { { tr("Left Edges"), UiDocument::Align::Left }, { tr("Horizontal Centres"), UiDocument::Align::HCenter },
		{ tr("Right Edges"), UiDocument::Align::Right }, { tr("Top Edges"), UiDocument::Align::Top }, { tr("Vertical Centres"), UiDocument::Align::VCenter },
		{ tr("Bottom Edges"), UiDocument::Align::Bottom } };
	for (const auto &a : aligns) {
		const UiDocument::Align how = a.second;
		alignMenu->addAction(a.first, this, [this, how] {
			const QStringList ids = selectedIds();
			if (!ids.isEmpty()) {
				change([&](UiDocument::Document &d) { UiDocument::align(d, ids, how); });
			}
		});
	}
	alignMenu->addSeparator();
	for (const bool horizontal : { true, false }) {
		alignMenu->addAction(horizontal ? tr("Distribute Horizontally") : tr("Distribute Vertically"), this, [this, horizontal] {
			const QStringList ids = selectedIds();
			UiDocument::Document next = m_doc;
			if (!UiDocument::distribute(next, ids, horizontal)) {
				QMessageBox::information(this, tr("UI Designer"), tr("Select three or more elements to distribute."));
				return;
			}
			change([&](UiDocument::Document &d) { d = next; });
		});
	}
	alignButton->setMenu(alignMenu);
	QToolButton *arrangeButton = new QToolButton(this);
	arrangeButton->setText(tr("Arrange"));
	arrangeButton->setToolTip(tr("Place the selected elements in a row, a column or a grid"));
	arrangeButton->setAutoRaise(true);
	arrangeButton->setPopupMode(QToolButton::InstantPopup);
	auto *arrangeMenu = new QMenu(arrangeButton);
	const QList<QPair<QString, UiDocument::Arrange>> arranges { { tr("In a Row…"), UiDocument::Arrange::Row }, { tr("In a Column…"), UiDocument::Arrange::Column },
		{ tr("In a Grid…"), UiDocument::Arrange::Grid } };
	for (const auto &a : arranges) {
		const UiDocument::Arrange how = a.second;
		arrangeMenu->addAction(a.first, this, [this, how] {
			const QStringList ids = selectedIds();
			if (ids.size() < 2) {
				QMessageBox::information(this, tr("UI Designer"), tr("Select two or more elements to arrange."));
				return;
			}
			bool ok = false;
			const double gap = QInputDialog::getDouble(this, tr("Arrange"), tr("Gap (px):"), 16, 0, 1000, 0, &ok);
			if (!ok) {
				return;
			}
			int columns = 3;
			if (how == UiDocument::Arrange::Grid) {
				columns = QInputDialog::getInt(this, tr("Arrange"), tr("Columns:"), 3, 1, 100, 1, &ok);
				if (!ok) {
					return;
				}
			}
			change([&](UiDocument::Document &d) { UiDocument::arrange(d, ids, how, gap, columns); });
		});
	}
	arrangeMenu->addSeparator();
	for (const auto &[layout, label] : { std::pair { "row", QT_TR_NOOP("Group into Row Container") }, std::pair { "column", QT_TR_NOOP("Group into Column Container") },
			 std::pair { "wrap", QT_TR_NOOP("Group into Wrapping Container") } }) {
		const QString value = QString::fromLatin1(layout);
		arrangeMenu->addAction(tr(label), this, [this, value] {
			const QStringList ids = selectedIds();
			if (ids.isEmpty()) {
				return;
			}
			QString box;
			change([&](UiDocument::Document &d) { box = UiDocument::groupIntoContainer(d, ids, value); });
			selectElement(box);
		});
	}
	arrangeMenu->addAction(tr("Take Out of Container"), this, [this] {
		const QStringList ids = selectedIds();
		change([&](UiDocument::Document &d) {
			for (UiDocument::Element &e : d.elements) {
				if (ids.contains(e.id)) {
					e.parentId.clear();
				}
			}
		});
	});
	arrangeButton->setMenu(arrangeMenu);
	auto *firstRow = qobject_cast<QHBoxLayout *>(layout->itemAt(0)->layout());
	firstRow->insertWidget(firstRow->count() - 1, alignButton);
	firstRow->insertWidget(firstRow->count() - 1, arrangeButton);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_layers = new QListWidget(split);
	m_layers->setMinimumWidth(120);
	m_scene = new QGraphicsScene(this);
	m_view = new QGraphicsView(m_scene, split);
	m_view->setRenderHint(QPainter::Antialiasing);
	m_view->setBackgroundBrush(QColor(0x1c, 0x1c, 0x20));
	m_view->setDragMode(QGraphicsView::RubberBandDrag);
	// The screen always fits the view, so scroll bars are never needed; without them, fitting can't
	// change the viewport size and refit again in a loop.
	m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_view->viewport()->installEventFilter(this); // refit once the view has its real size

	auto *propertiesScroll = new QScrollArea(split);
	propertiesScroll->setWidgetResizable(true);
	propertiesScroll->setMinimumWidth(260);
	propertiesScroll->setFrameShape(QFrame::NoFrame);
	m_properties = new QWidget(propertiesScroll);
	propertiesScroll->setWidget(m_properties);
	auto *form = new QFormLayout(m_properties);
	m_name = new QLineEdit(m_properties);
	m_text = new QLineEdit(m_properties);
	const auto spin = [&](double lo, double hi, double step) {
		auto *s = new QDoubleSpinBox(m_properties);
		s->setRange(lo, hi);
		s->setSingleStep(step);
		s->setDecimals(step < 1 ? 2 : 0);
		return s;
	};
	m_x = spin(-10000, 10000, 1);
	m_y = spin(-10000, 10000, 1);
	m_w = spin(1, 10000, 1);
	m_h = spin(1, 10000, 1);
	m_fontSize = spin(1, 400, 1);
	m_fontWeight = new QSpinBox(m_properties);
	m_fontWeight->setRange(100, 900);
	m_fontWeight->setSingleStep(100);
	m_radius = spin(0, 1000, 1);
	m_borderWidth = spin(0, 50, 1);
	m_opacity = spin(0, 1, 0.05);
	m_rotation = spin(-360, 360, 1);
	m_align = new QComboBox(m_properties);
	m_align->addItem(tr("Left"), QStringLiteral("left"));
	m_align->addItem(tr("Center"), QStringLiteral("center"));
	m_align->addItem(tr("Right"), QStringLiteral("right"));
	m_fg = colorButton(m_properties);
	m_bg = colorButton(m_properties);
	m_border = colorButton(m_properties);
	m_gradient = colorButton(m_properties);
	m_gradientOff = new QPushButton(tr("None"), m_properties);
	m_gradientAngle = spin(-360, 360, 15);
	m_shadow = spin(0, 200, 1);
	m_anchorX = new QComboBox(m_properties);
	m_anchorX->addItem(tr("Left"), QStringLiteral("left"));
	m_anchorX->addItem(tr("Right"), QStringLiteral("right"));
	m_anchorX->addItem(tr("Center"), QStringLiteral("center"));
	m_anchorX->addItem(tr("Stretch"), QStringLiteral("stretch"));
	m_anchorX->setToolTip(tr("What the element keeps when the screen gets wider or narrower"));
	m_anchorY = new QComboBox(m_properties);
	m_anchorY->addItem(tr("Top"), QStringLiteral("top"));
	m_anchorY->addItem(tr("Bottom"), QStringLiteral("bottom"));
	m_anchorY->addItem(tr("Center"), QStringLiteral("center"));
	m_anchorY->addItem(tr("Stretch"), QStringLiteral("stretch"));
	m_anchorY->setToolTip(tr("What the element keeps when the screen gets taller or shorter"));
	form->addRow(tr("Name"), m_name);
	form->addRow(tr("Text"), m_text);
	form->addRow(tr("X"), m_x);
	form->addRow(tr("Y"), m_y);
	form->addRow(tr("Width"), m_w);
	form->addRow(tr("Height"), m_h);
	form->addRow(tr("Font size"), m_fontSize);
	form->addRow(tr("Font weight"), m_fontWeight);
	form->addRow(tr("Text align"), m_align);
	form->addRow(tr("Text colour"), m_fg);
	form->addRow(tr("Background"), m_bg);
	form->addRow(tr("Border colour"), m_border);
	auto *gradientRow = new QHBoxLayout;
	gradientRow->addWidget(m_gradient, 1);
	gradientRow->addWidget(m_gradientOff);
	form->addRow(tr("Gradient to"), gradientRow);
	form->addRow(tr("Gradient angle"), m_gradientAngle);
	form->addRow(tr("Shadow blur"), m_shadow);
	form->addRow(tr("Border width"), m_borderWidth);
	form->addRow(tr("Corner radius"), m_radius);
	form->addRow(tr("Opacity"), m_opacity);
	form->addRow(tr("Rotation"), m_rotation);
	form->addRow(tr("Anchor (horizontal)"), m_anchorX);
	form->addRow(tr("Anchor (vertical)"), m_anchorY);
	m_layout = new QComboBox(m_properties);
	m_layout->addItem(tr("None"), QStringLiteral("none"));
	m_layout->addItem(tr("Row"), QStringLiteral("row"));
	m_layout->addItem(tr("Column"), QStringLiteral("column"));
	m_layout->addItem(tr("Wrap"), QStringLiteral("wrap"));
	m_layout->setToolTip(tr("How this element places the elements inside it"));
	m_gap = spin(0, 1000, 1);
	m_padding = spin(0, 1000, 1);
	m_link = new QComboBox(m_properties);
	m_link->setToolTip(tr("Another screen (.ryui in the same folder) that a click opens in Preview and in the exported HTML, React and QML"));
	form->addRow(tr("Layout of children"), m_layout);
	form->addRow(tr("Gap"), m_gap);
	form->addRow(tr("Padding"), m_padding);
	form->addRow(tr("On click, go to"), m_link);
	split->addWidget(m_layers);
	split->addWidget(m_view);
	split->addWidget(propertiesScroll);
	split->setStretchFactor(1, 1);
	split->setCollapsible(1, false);
	split->setCollapsible(2, false);
	split->setSizes({ 160, 900, 280 });
	layout->addWidget(split, 1);

	// Property edits, each one undo step.
	const auto bindNumber = [this](QDoubleSpinBox *s, std::function<void(UiDocument::Element &, double)> set) {
		connect(s, &QDoubleSpinBox::valueChanged, this, [this, set](double v) {
			const int i = indexOf(m_selected);
			if (!m_updating && i >= 0) {
				change([&](UiDocument::Document &d) { set(d.elements[i], v); });
			}
		});
	};
	bindNumber(m_x, [](UiDocument::Element &e, double v) { e.geometry.moveLeft(v); });
	bindNumber(m_y, [](UiDocument::Element &e, double v) { e.geometry.moveTop(v); });
	bindNumber(m_w, [](UiDocument::Element &e, double v) { e.geometry.setWidth(v); });
	bindNumber(m_h, [](UiDocument::Element &e, double v) { e.geometry.setHeight(v); });
	bindNumber(m_fontSize, [](UiDocument::Element &e, double v) { e.fontSize = v; });
	bindNumber(m_radius, [](UiDocument::Element &e, double v) { e.radius = v; });
	bindNumber(m_borderWidth, [](UiDocument::Element &e, double v) { e.borderWidth = v; });
	bindNumber(m_opacity, [](UiDocument::Element &e, double v) { e.opacity = v; });
	bindNumber(m_rotation, [](UiDocument::Element &e, double v) { e.rotation = v; });
	bindNumber(m_gradientAngle, [](UiDocument::Element &e, double v) { e.gradientAngle = v; });
	bindNumber(m_shadow, [](UiDocument::Element &e, double v) { e.shadowBlur = v; });
	bindNumber(m_gap, [](UiDocument::Element &e, double v) { e.gap = v; });
	bindNumber(m_padding, [](UiDocument::Element &e, double v) { e.padding = v; });
	connect(m_layout, &QComboBox::currentIndexChanged, this, [this] {
		const int i = indexOf(m_selected);
		if (!m_updating && i >= 0) {
			change([&](UiDocument::Document &d) { d.elements[i].layout = m_layout->currentData().toString(); });
		}
	});
	connect(m_link, &QComboBox::currentIndexChanged, this, [this] {
		const int i = indexOf(m_selected);
		if (!m_updating && i >= 0) {
			change([&](UiDocument::Document &d) { d.elements[i].link = m_link->currentData().toString(); });
		}
	});
	connect(m_fontWeight, &QSpinBox::valueChanged, this, [this](int v) {
		const int i = indexOf(m_selected);
		if (!m_updating && i >= 0) {
			change([&](UiDocument::Document &d) { d.elements[i].fontWeight = v; });
		}
	});
	for (QComboBox *anchor : { m_anchorX, m_anchorY }) {
		connect(anchor, &QComboBox::currentIndexChanged, this, [this, anchor] {
			const QString value = anchor->currentData().toString();
			const QStringList ids = selectedIds();
			if (m_updating || ids.isEmpty()) {
				return;
			}
			// Every selected element: anchors are usually set for a group at once.
			change([&](UiDocument::Document &d) {
				for (UiDocument::Element &e : d.elements) {
					if (ids.contains(e.id)) {
						(anchor == m_anchorX ? e.anchorX : e.anchorY) = value;
					}
				}
			});
		});
	}
	connect(m_align, &QComboBox::currentIndexChanged, this, [this] {
		const int i = indexOf(m_selected);
		if (!m_updating && i >= 0) {
			change([&](UiDocument::Document &d) { d.elements[i].align = m_align->currentData().toString(); });
		}
	});
	const auto bindText = [this](QLineEdit *edit, std::function<void(UiDocument::Element &, const QString &)> set) {
		connect(edit, &QLineEdit::editingFinished, this, [this, edit, set] {
			const int i = indexOf(m_selected);
			if (!m_updating && i >= 0) {
				change([&](UiDocument::Document &d) { set(d.elements[i], edit->text()); });
			}
		});
	};
	bindText(m_name, [](UiDocument::Element &e, const QString &t) { e.name = t; });
	bindText(m_text, [](UiDocument::Element &e, const QString &t) { e.text = t; });
	const auto bindColor = [this](QPushButton *b, std::function<QColor &(UiDocument::Element &)> field) {
		connect(b, &QPushButton::clicked, this, [this, field] {
			const int i = indexOf(m_selected);
			if (i < 0) {
				return;
			}
			const QColor c = QColorDialog::getColor(field(m_doc.elements[i]), this, tr("Colour"), QColorDialog::ShowAlphaChannel);
			if (c.isValid()) {
				change([&](UiDocument::Document &d) { field(d.elements[i]) = c; });
			}
		});
	};
	bindColor(m_fg, [](UiDocument::Element &e) -> QColor & { return e.foreground; });
	bindColor(m_bg, [](UiDocument::Element &e) -> QColor & { return e.background; });
	bindColor(m_border, [](UiDocument::Element &e) -> QColor & { return e.border; });
	connect(m_gradient, &QPushButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i < 0) {
			return;
		}
		const QColor start = m_doc.elements.at(i).gradientTo.isValid() ? m_doc.elements.at(i).gradientTo : m_doc.elements.at(i).background.darker(130);
		const QColor c = QColorDialog::getColor(start, this, tr("Gradient Colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			change([&](UiDocument::Document &d) { d.elements[i].gradientTo = c; });
		}
	});
	connect(m_gradientOff, &QPushButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i >= 0 && m_doc.elements.at(i).gradientTo.isValid()) {
			change([&](UiDocument::Document &d) { d.elements[i].gradientTo = QColor(); });
		}
	});

	connect(m_scene, &QGraphicsScene::selectionChanged, this, [this] {
		if (m_updating) {
			return;
		}
		// Keep the primary element while it stays selected, so Ctrl/⌘-click adds to it.
		const QStringList ids = selectedIds();
		m_selected = ids.contains(m_selected) ? m_selected : ids.value(0);
		m_updating = true;
		for (int r = 0; r < m_layers->count(); ++r) {
			m_layers->item(r)->setSelected(ids.contains(m_layers->item(r)->data(Qt::UserRole).toString()));
		}
		m_updating = false;
		showProperties();
	});
	m_layers->setSelectionMode(QAbstractItemView::ExtendedSelection);
	connect(m_layers, &QListWidget::itemSelectionChanged, this, [this] {
		if (m_updating) {
			return;
		}
		// Ctrl/Shift-click in the list selects several, like on the canvas.
		QStringList ids;
		for (QListWidgetItem *item : m_layers->selectedItems()) {
			ids << item->data(Qt::UserRole).toString();
		}
		const QString current = m_layers->currentItem() ? m_layers->currentItem()->data(Qt::UserRole).toString() : QString();
		m_selected = ids.contains(current) ? current : ids.value(0);
		m_updating = true;
		for (QGraphicsItem *item : m_scene->items()) {
			item->setSelected(ids.contains(item->data(0).toString()));
		}
		m_updating = false;
		showProperties();
	});
	connect(duplicate, &QToolButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i < 0) {
			return;
		}
		UiDocument::Element copy = m_doc.elements.at(i);
		copy.id = UiDocument::make(copy.kind, {}, 0).id;
		copy.name += tr(" copy");
		copy.geometry.translate(16, 16);
		change([&](UiDocument::Document &d) { d.elements << copy; });
		selectElement(copy.id);
	});
	connect(remove, &QToolButton::clicked, this, [this] {
		const QStringList ids = selectedIds();
		if (!ids.isEmpty()) {
			change([&](UiDocument::Document &d) { d.elements.removeIf([&](const UiDocument::Element &e) { return ids.contains(e.id); }); });
			selectElement(QString());
		}
	});
	connect(front, &QToolButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i >= 0) {
			change([&](UiDocument::Document &d) { d.elements.move(i, d.elements.size() - 1); });
		}
	});
	connect(back, &QToolButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i >= 0) {
			change([&](UiDocument::Document &d) { d.elements.move(i, 0); });
		}
	});
	connect(undo, &QToolButton::clicked, m_undo, &QUndoStack::undo);
	connect(redo, &QToolButton::clicked, m_undo, &QUndoStack::redo);
	new QShortcut(QKeySequence::Undo, this, m_undo, &QUndoStack::undo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Redo, this, m_undo, &QUndoStack::redo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Delete, m_view, remove, &QToolButton::click, Qt::WidgetShortcut);
	new QShortcut(QKeySequence(Qt::Key_Backspace), m_view, remove, &QToolButton::click, Qt::WidgetShortcut);
	new QShortcut(QKeySequence(tr("Ctrl+D")), this, duplicate, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	connect(screen, &QComboBox::activated, this, [this, screen] {
		QSize s = screen->currentData().toSize();
		if (!s.isValid()) {
			bool ok = false;
			const QString text = QInputDialog::getText(this, tr("Screen Size"), tr("Width × height (px):"), QLineEdit::Normal,
				QStringLiteral("%1×%2").arg(m_doc.width).arg(m_doc.height), &ok);
			const QStringList parts = text.split(QRegularExpression(QStringLiteral("[^0-9]+")), Qt::SkipEmptyParts);
			if (!ok || parts.size() != 2) {
				return;
			}
			s = QSize(parts.at(0).toInt(), parts.at(1).toInt());
		}
		// Anchored elements follow the new size.
		change([&](UiDocument::Document &d) { UiDocument::resizeScreen(d, s.width(), s.height()); });
	});
	connect(preview, &QToolButton::clicked, this, [this] {
		QString html;
		if (exportHtml(&html)) {
			emit previewRequested(html);
		}
	});
	connect(exportButton, &QToolButton::clicked, this, [this] {
		QString html;
		if (exportHtml(&html)) {
			QMessageBox::information(this, tr("Export HTML"), tr("Saved %1").arg(QDir::toNativeSeparators(html)));
		}
	});
	connect(exportQmlButton, &QToolButton::clicked, this, [this] { exportQml(); });
	connect(exportReactButton, &QToolButton::clicked, this, [this] { exportReact(); });
	connect(m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) { emit modificationChanged(!clean); });

	if (!m_path.isEmpty()) {
		reload();
	} else {
		m_doc.width = 1280;
		m_doc.height = 800;
		rebuildScene();
	}
	showProperties();
}

QString UiDesigner::title() const
{
	return m_path.isEmpty() ? tr("Untitled UI") : QFileInfo(m_path).fileName();
}

void UiDesigner::fitScreen()
{
	// The whole screen in view, never enlarged past 100%.
	const QRectF screen(-24, -24, m_doc.width + 48, m_doc.height + 48);
	const QSizeF room = m_view->viewport()->size();
	const qreal scale = qMin(1.0, qMin(room.width() / screen.width(), room.height() / screen.height()));
	m_view->setTransform(QTransform::fromScale(scale, scale));
	m_view->centerOn(screen.center());
}

void UiDesigner::resizeEvent(QResizeEvent *event)
{
	EditorTab::resizeEvent(event);
	fitScreen();
}

bool UiDesigner::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_view->viewport() && event->type() == QEvent::Resize
		&& static_cast<QResizeEvent *>(event)->size() != static_cast<QResizeEvent *>(event)->oldSize()) {
		fitScreen();
	}
	return EditorTab::eventFilter(watched, event);
}

QString UiDesigner::aiContext() const
{
	QJsonObject o = QJsonDocument::fromJson(UiDocument::toJson(m_doc)).object();
	o.insert(QStringLiteral("selected"), m_selected);
	return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

bool UiDesigner::applyAiChanges(const QJsonObject &changes, bool dryRun, QStringList *summary, QString *error)
{
	UiDocument::Document next = m_doc;
	if (!UiDocument::applyChanges(next, changes, summary, error)) {
		return false;
	}
	if (!dryRun) {
		change([&](UiDocument::Document &d) { d = next; });
	}
	return true;
}

bool UiDesigner::isModified() const
{
	return !m_undo->isClean();
}

int UiDesigner::indexOf(const QString &id) const
{
	for (int i = 0; i < m_doc.elements.size(); ++i) {
		if (m_doc.elements.at(i).id == id) {
			return i;
		}
	}
	return -1;
}

void UiDesigner::change(const std::function<void(UiDocument::Document &)> &edit)
{
	UiDocument::Document after = m_doc;
	edit(after);
	UiDocument::layoutContainers(after); // containers place their children after every edit
	m_undo->push(new DocCommand(&m_doc, m_doc, after, [this] {
		rebuildScene();
		showProperties();
	}));
}

QStringList UiDesigner::selectedIds() const
{
	QStringList ids;
	for (QGraphicsItem *item : m_scene->selectedItems()) {
		ids << item->data(0).toString();
	}
	if (!m_selected.isEmpty() && !ids.contains(m_selected)) {
		ids << m_selected;
	}
	return ids;
}

void UiDesigner::commitMoves()
{
	// Deferred: the items that reported the move are rebuilt by the change.
	QMetaObject::invokeMethod(this, [this] {
		QHash<QString, QPointF> moved;
		for (QGraphicsItem *item : m_scene->items()) {
			const int i = indexOf(item->data(0).toString());
			if (i >= 0 && item->pos() != m_doc.elements.at(i).geometry.topLeft()) {
				moved.insert(m_doc.elements.at(i).id, item->pos());
			}
		}
		if (!moved.isEmpty()) {
			change([&](UiDocument::Document &d) {
				// Containers carry what is inside them; an element moved along with its container moves once.
				for (auto it = moved.cbegin(); it != moved.cend(); ++it) {
					const int i = indexOf(it.key());
					bool ancestorMoved = false;
					for (QString p = d.elements.at(i).parentId; !p.isEmpty() && !ancestorMoved;) {
						ancestorMoved = moved.contains(p);
						const int pi = indexOf(p);
						p = pi >= 0 ? d.elements.at(pi).parentId : QString();
					}
					if (!ancestorMoved) {
						UiDocument::moveBy(d, { it.key() }, it.value() - d.elements.at(i).geometry.topLeft());
					}
				}
			});
		}
	}, Qt::QueuedConnection);
}

void UiDesigner::addElement(UiDocument::Kind kind)
{
	UiDocument::Element e = UiDocument::make(kind, QPointF(40 + (m_serial % 10) * 16, 40 + (m_serial % 10) * 16), m_serial);
	++m_serial;
	if (kind == UiDocument::Kind::Image) {
		const QString base = m_path.isEmpty() ? QDir::homePath() : QFileInfo(m_path).absolutePath();
		const QString image = QFileDialog::getOpenFileName(this, tr("Choose an Image"), base, tr("Images (*.png *.jpg *.jpeg *.gif *.webp *.svg)"));
		if (image.isEmpty()) {
			return;
		}
		e.imagePath = m_path.isEmpty() ? image : QDir(base).relativeFilePath(image);
	}
	change([&](UiDocument::Document &d) { d.elements << e; });
	selectElement(e.id);
}

void UiDesigner::selectElement(const QString &id)
{
	m_selected = id;
	m_updating = true;
	for (QGraphicsItem *item : m_scene->items()) {
		item->setSelected(!id.isEmpty() && item->data(0).toString() == id);
	}
	for (int r = 0; r < m_layers->count(); ++r) {
		if (m_layers->item(r)->data(Qt::UserRole).toString() == id) {
			m_layers->setCurrentRow(r);
		}
	}
	m_updating = false;
	showProperties();
}

void UiDesigner::rebuildScene()
{
	const QStringList keep = selectedIds();
	m_updating = true;
	m_scene->clear();
	m_scene->addRect(0, 0, m_doc.width, m_doc.height, QPen(QColor(255, 255, 255, 40)), m_doc.background)->setZValue(-1);
	const QString base = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
	m_layers->clear();
	for (const UiDocument::Element &e : std::as_const(m_doc.elements)) {
		auto *item = new ElementItem(e, base, this);
		m_scene->addItem(item);
		item->setSelected(keep.contains(e.id));
		auto *row = new QListWidgetItem(e.name, nullptr);
		row->setData(Qt::UserRole, e.id);
		m_layers->insertItem(0, row); // the front-most on top, as in a layers panel
		if (e.id == m_selected) {
			m_layers->setCurrentItem(row);
		}
	}
	m_scene->setSceneRect(QRectF(-40, -40, m_doc.width + 80, m_doc.height + 80));
	// The size box shows the real size: a preset, or Custom with the numbers.
	const int preset = m_screen->findData(QSize(m_doc.width, m_doc.height));
	m_screen->setItemText(m_screen->count() - 1, preset >= 0 ? tr("Custom…") : tr("Custom: %1×%2").arg(m_doc.width).arg(m_doc.height));
	m_screen->setCurrentIndex(preset >= 0 ? preset : m_screen->count() - 1);
	m_updating = false;
	fitScreen();
}

void UiDesigner::showProperties()
{
	const int i = indexOf(m_selected);
	m_properties->setEnabled(i >= 0);
	if (i < 0) {
		return;
	}
	const UiDocument::Element &e = m_doc.elements.at(i);
	m_updating = true;
	m_name->setText(e.name);
	m_text->setText(e.text);
	m_x->setValue(e.geometry.x());
	m_y->setValue(e.geometry.y());
	m_w->setValue(e.geometry.width());
	m_h->setValue(e.geometry.height());
	m_fontSize->setValue(e.fontSize);
	m_fontWeight->setValue(e.fontWeight);
	m_radius->setValue(e.radius);
	m_borderWidth->setValue(e.borderWidth);
	m_opacity->setValue(e.opacity);
	m_rotation->setValue(e.rotation);
	m_align->setCurrentIndex(qMax(0, m_align->findData(e.align)));
	paintColorButton(m_fg, e.foreground);
	paintColorButton(m_bg, e.background);
	paintColorButton(m_border, e.border);
	if (e.gradientTo.isValid()) {
		paintColorButton(m_gradient, e.gradientTo);
	} else {
		m_gradient->setText(tr("Add…"));
		m_gradient->setStyleSheet(QString());
	}
	m_gradientAngle->setValue(e.gradientAngle);
	m_shadow->setValue(e.shadowBlur);
	m_anchorX->setCurrentIndex(qMax(0, m_anchorX->findData(e.anchorX)));
	m_layout->setCurrentIndex(qMax(0, m_layout->findData(e.layout)));
	m_gap->setValue(e.gap);
	m_padding->setValue(e.padding);
	// The other screens of this folder.
	m_link->clear();
	m_link->addItem(tr("(nothing)"), QString());
	if (!m_path.isEmpty()) {
		for (const QFileInfo &fi : QDir(QFileInfo(m_path).absolutePath()).entryInfoList({ QStringLiteral("*.ryui") }, QDir::Files, QDir::Name)) {
			if (fi.absoluteFilePath() != QFileInfo(m_path).absoluteFilePath()) {
				m_link->addItem(fi.completeBaseName(), fi.completeBaseName());
			}
		}
	}
	if (!e.link.isEmpty() && m_link->findData(e.link) < 0) {
		m_link->addItem(tr("%1 (missing)").arg(e.link), e.link);
	}
	m_link->setCurrentIndex(qMax(0, m_link->findData(e.link)));
	m_anchorY->setCurrentIndex(qMax(0, m_anchorY->findData(e.anchorY)));
	m_updating = false;
}

void UiDesigner::reload()
{
	QFile f(m_path);
	QString error;
	UiDocument::Document doc;
	if (!f.open(QIODevice::ReadOnly) || !UiDocument::fromJson(f.read(UiDocument::kMaxBytes + 1), &doc, &error)) {
		QMessageBox::warning(this, tr("UI Designer"), tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error.isEmpty() ? f.errorString() : error));
		return;
	}
	m_doc = doc;
	UiDocument::layoutContainers(m_doc);
	m_serial = int(m_doc.elements.size()) + 1;
	m_undo->clear();
	rebuildScene();
}

bool UiDesigner::save()
{
	if (m_path.isEmpty()) {
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
		QString path = QFileDialog::getSaveFileName(this, tr("Save UI"), QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(QStringLiteral("screen.ryui")),
			tr("RYTE UI (*.ryui)"));
		if (path.isEmpty()) {
			return false;
		}
		if (QFileInfo(path).suffix().isEmpty()) {
			path += QStringLiteral(".ryui");
		}
		return saveAs(path);
	}
	return saveAs(m_path);
}

bool UiDesigner::saveAs(const QString &path)
{
	QSaveFile f(path);
	const QByteArray data = UiDocument::toJson(m_doc);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		QMessageBox::warning(this, tr("UI Designer"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	m_path = path;
	m_undo->setClean();
	emit titleChanged();
	return true;
}

bool UiDesigner::exportReact()
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	QString base = fi.completeBaseName().isEmpty() ? QStringLiteral("Screen") : fi.completeBaseName();
	base[0] = base.at(0).toUpper();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export React"), fi.absolutePath() + QLatin1Char('/') + base + QStringLiteral(".jsx"), tr("React component (*.jsx)"));
	if (path.isEmpty()) {
		return false;
	}
	QSaveFile f(path);
	const QByteArray jsx = UiDocument::toReact(m_doc, QFileInfo(path).completeBaseName()).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(jsx) != jsx.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export React"), tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), f.errorString()));
		return false;
	}
	return true;
}

bool UiDesigner::exportQml()
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	// QML file names start with a capital letter to be usable as a component.
	QString base = fi.completeBaseName();
	if (base.isEmpty()) {
		base = QStringLiteral("Screen");
	}
	base[0] = base.at(0).toUpper();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export QML"), fi.absolutePath() + QLatin1Char('/') + base + QStringLiteral(".qml"), tr("QML file (*.qml)"));
	if (path.isEmpty()) {
		return false;
	}
	QSaveFile f(path);
	const QByteArray qml = UiDocument::toQml(m_doc).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(qml) != qml.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export QML"), tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), f.errorString()));
		return false;
	}
	return true;
}

bool UiDesigner::exportHtml(QString *path)
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	*path = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".html");
	// The screens this one links to, so clicking through works in the browser.
	QStringList pending;
	for (const UiDocument::Element &e : std::as_const(m_doc.elements)) {
		if (!e.link.isEmpty() && !pending.contains(e.link)) {
			pending << e.link;
		}
	}
	QSet<QString> done { fi.completeBaseName() };
	while (!pending.isEmpty()) {
		const QString name = pending.takeFirst();
		if (done.contains(name)) {
			continue;
		}
		done.insert(name);
		QFile in(fi.absoluteDir().filePath(name + QStringLiteral(".ryui")));
		UiDocument::Document other;
		QString error;
		if (!in.open(QIODevice::ReadOnly) || !UiDocument::fromJson(in.read(UiDocument::kMaxBytes + 1), &other, &error)) {
			continue; // a missing screen: its link simply leads nowhere
		}
		UiDocument::layoutContainers(other);
		QSaveFile out(fi.absoluteDir().filePath(name + QStringLiteral(".html")));
		const QByteArray html = UiDocument::toHtml(other).toUtf8();
		if (out.open(QIODevice::WriteOnly) && out.write(html) == html.size()) {
			out.commit();
		}
		for (const UiDocument::Element &e : std::as_const(other.elements)) {
			if (!e.link.isEmpty()) {
				pending << e.link;
			}
		}
	}
	QSaveFile f(*path);
	const QByteArray html = UiDocument::toHtml(m_doc).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(html) != html.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export HTML"), tr("Could not save %1: %2").arg(QFileInfo(*path).fileName(), f.errorString()));
		return false;
	}
	return true;
}
