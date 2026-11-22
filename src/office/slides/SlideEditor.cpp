#include "office/slides/SlideEditor.h"
#include "office/slides/SlideEditorParts.h"

#include "office/common/EditorKit.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <cmath>

using namespace Slides;
using namespace SlideParts;

// ---- Canvas -----------------------------------------------------------------------------------

// ---- Slide show ------------------------------------------------------------------------------

// ---- Editor ----------------------------------------------------------------------------------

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

	auto *propsScroll = new QScrollArea(split); // short windows scroll the fields instead of squashing them
	propsScroll->setWidgetResizable(true);
	propsScroll->setFrameShape(QFrame::NoFrame);
	auto *props = new QWidget(propsScroll);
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
	propsScroll->setWidget(props);
	propsScroll->setMinimumWidth(props->minimumSizeHint().width() + propsScroll->verticalScrollBar()->sizeHint().width() + 2);
	split->addWidget(propsScroll);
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

