#include "studio/ui/UiDesigner.h"
#include "studio/ui/UiDesignerParts.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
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

using namespace UiParts;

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
	QToolButton *copyStyle = button(tr("Copy Style"), tr("Remember the selected element's colours, border, corners, font and shadow"));
	QToolButton *pasteStyle = button(tr("Paste Style"), tr("Give the selected elements the copied style (one undo step)"));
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
	screen->setMinimumWidth(screen->sizeHint().width()); // never cut "Desktop 1280×800" short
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
	m_view->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_view, &QWidget::customContextMenuRequested, this, [=, this](const QPoint &at) {
		// Right-click picks the element under the cursor unless it is part of the selection already.
		if (QGraphicsItem *item = m_view->itemAt(at); item && !item->isSelected()) {
			m_scene->clearSelection();
			item->setSelected(true);
		}
		const bool any = !selectedIds().isEmpty();
		QMenu menu(this);
		for (QToolButton *b : { duplicate, remove, front, back }) {
			menu.addAction(b->text(), b, &QToolButton::click)->setEnabled(any);
		}
		menu.addSeparator();
		menu.addMenu(alignMenu)->setText(alignButton->text());
		menu.addMenu(arrangeMenu)->setText(arrangeButton->text());
		menu.exec(m_view->viewport()->mapToGlobal(at));
	});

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
	connect(copyStyle, &QToolButton::clicked, this, [this] {
		const int i = indexOf(m_selected);
		if (i < 0) {
			QMessageBox::information(this, tr("UI Designer"), tr("Select an element first"));
			return;
		}
		m_copiedStyle = UiDocument::elementStyle(m_doc.elements.at(i));
	});
	connect(pasteStyle, &QToolButton::clicked, this, [this] {
		const QStringList ids = selectedIds();
		if (m_copiedStyle.isEmpty() || ids.isEmpty()) {
			QMessageBox::information(this, tr("UI Designer"), tr("Copy a style first, then select the elements to give it to."));
			return;
		}
		UiDocument::Document after = m_doc;
		QString error;
		if (!UiDocument::pasteStyle(after, ids, m_copiedStyle, &error)) {
			QMessageBox::warning(this, tr("UI Designer"), error);
			return;
		}
		change([&](UiDocument::Document &d) { d = after; });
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

// The undo stack is deleted with the child widgets, after this; its clear() would report "clean"
// through modificationChanged to listeners that then reach into a half-destroyed tab. The scene, the same:
// deleting a selected item reports selectionChanged after the layer list is gone.
UiDesigner::~UiDesigner()
{
	disconnect(m_undo, nullptr, this, nullptr);
	disconnect(m_scene, nullptr, this, nullptr);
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

