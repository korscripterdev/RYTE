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
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QStandardPaths>
#include <QSplitter>
#include <QSpinBox>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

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
	QRectF boundingRect() const override { return QRectF(QPointF(), m_e.geometry.size()).adjusted(-2, -2, 2, 2); }
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
	{
		p->setRenderHint(QPainter::Antialiasing);
		const QRectF r(QPointF(), m_e.geometry.size());
		const qreal half = m_e.borderWidth / 2;
		p->setPen(m_e.borderWidth > 0 ? QPen(m_e.border, m_e.borderWidth) : Qt::NoPen);
		p->setBrush(m_e.background);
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
		if (pos() != m_e.geometry.topLeft()) {
			m_owner->moveElement(m_e.id, pos());
		}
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
	auto *screen = new QComboBox(this);
	const QList<QPair<QString, QSize>> sizes { { tr("Desktop 1280×800"), { 1280, 800 } }, { tr("Window 800×600"), { 800, 600 } },
		{ tr("Phone 390×844"), { 390, 844 } }, { tr("Tablet 820×1180"), { 820, 1180 } } };
	for (const auto &s : sizes) {
		screen->addItem(s.first, s.second);
	}
	screen->setToolTip(tr("Screen size"));
	bar->addWidget(screen);
	QToolButton *preview = button(tr("Preview"), tr("Export as HTML and show it"));
	QToolButton *exportButton = button(tr("Export HTML…"), tr("Save the screen as a standalone HTML page"));
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_layers = new QListWidget(split);
	m_layers->setMinimumWidth(120);
	m_scene = new QGraphicsScene(this);
	m_view = new QGraphicsView(m_scene, split);
	m_view->setRenderHint(QPainter::Antialiasing);
	m_view->setBackgroundBrush(QColor(0x1c, 0x1c, 0x20));
	m_view->setDragMode(QGraphicsView::RubberBandDrag);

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
	form->addRow(tr("Border width"), m_borderWidth);
	form->addRow(tr("Corner radius"), m_radius);
	form->addRow(tr("Opacity"), m_opacity);
	form->addRow(tr("Rotation"), m_rotation);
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
	connect(m_fontWeight, &QSpinBox::valueChanged, this, [this](int v) {
		const int i = indexOf(m_selected);
		if (!m_updating && i >= 0) {
			change([&](UiDocument::Document &d) { d.elements[i].fontWeight = v; });
		}
	});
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

	connect(m_scene, &QGraphicsScene::selectionChanged, this, [this] {
		if (m_updating) {
			return;
		}
		const QList<QGraphicsItem *> items = m_scene->selectedItems();
		selectElement(items.isEmpty() ? QString() : items.first()->data(0).toString());
	});
	connect(m_layers, &QListWidget::currentRowChanged, this, [this](int row) {
		if (!m_updating && row >= 0) {
			selectElement(m_layers->item(row)->data(Qt::UserRole).toString());
		}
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
		const int i = indexOf(m_selected);
		if (i >= 0) {
			change([&](UiDocument::Document &d) { d.elements.removeAt(i); });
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
		const QSize s = screen->currentData().toSize();
		change([&](UiDocument::Document &d) {
			d.width = s.width();
			d.height = s.height();
		});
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
	m_undo->push(new DocCommand(&m_doc, m_doc, after, [this] {
		rebuildScene();
		showProperties();
	}));
}

void UiDesigner::moveElement(const QString &id, const QPointF &topLeft)
{
	const int i = indexOf(id);
	if (i >= 0) {
		// Deferred: the item that reported the move is rebuilt by the change.
		QMetaObject::invokeMethod(this, [this, i, topLeft] { change([&](UiDocument::Document &d) { d.elements[i].geometry.moveTopLeft(topLeft); }); },
			Qt::QueuedConnection);
	}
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
	m_updating = true;
	m_scene->clear();
	m_scene->addRect(0, 0, m_doc.width, m_doc.height, QPen(QColor(255, 255, 255, 40)), m_doc.background)->setZValue(-1);
	const QString base = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
	m_layers->clear();
	for (const UiDocument::Element &e : std::as_const(m_doc.elements)) {
		auto *item = new ElementItem(e, base, this);
		m_scene->addItem(item);
		item->setSelected(e.id == m_selected);
		auto *row = new QListWidgetItem(e.name, nullptr);
		row->setData(Qt::UserRole, e.id);
		m_layers->insertItem(0, row); // the front-most on top, as in a layers panel
		if (e.id == m_selected) {
			m_layers->setCurrentItem(row);
		}
	}
	m_scene->setSceneRect(QRectF(-40, -40, m_doc.width + 80, m_doc.height + 80));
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

bool UiDesigner::exportHtml(QString *path)
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	*path = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".html");
	QSaveFile f(*path);
	const QByteArray html = UiDocument::toHtml(m_doc).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(html) != html.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export HTML"), tr("Could not save %1: %2").arg(QFileInfo(*path).fileName(), f.errorString()));
		return false;
	}
	return true;
}
