#include "office/model3d/ModelEditor.h"
#include "office/model3d/ModelEditorParts.h"

#include "office/common/EditorKit.h"

#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include <cmath>

using namespace Scene3D;

// ---- Canvas -----------------------------------------------------------------------------------

// ---- Editor ----------------------------------------------------------------------------------

bool ModelEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply"), QStringLiteral("gltf"), QStringLiteral("glb"),
		QStringLiteral("fbx"), QStringLiteral("ryscene3d") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

ModelEditor::ModelEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo->setUndoLimit(100);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_canvas = new Model3DCanvas(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	auto *split = new QSplitter(this);
	m_list = new QListWidget(split);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setMinimumWidth(150);
	split->addWidget(m_list);
	split->addWidget(m_canvas);
	auto *props = new QWidget(split);
	auto *form = new QFormLayout(props);
	m_name = new QLineEdit(props);
	form->addRow(tr("Name"), m_name);
	const char *labels[3] = { "X", "Y", "Z" };
	const auto row = [&](const QString &title, QDoubleSpinBox **boxes, double step, int decimals) {
		auto *w = new QWidget(props);
		auto *h = new QHBoxLayout(w);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(2);
		for (int i = 0; i < 3; ++i) {
			boxes[i] = new QDoubleSpinBox(w);
			boxes[i]->setRange(-1e7, 1e7);
			boxes[i]->setDecimals(decimals);
			boxes[i]->setSingleStep(step);
			boxes[i]->setPrefix(QString::fromLatin1(labels[i]) + QLatin1Char(' '));
			h->addWidget(boxes[i]);
		}
		form->addRow(title, w);
	};
	row(tr("Position"), m_pos, 0.1, 3);
	row(tr("Rotation"), m_rot, 5, 1);
	row(tr("Scale"), m_scale, 0.1, 3);
	m_color = new QToolButton(props);
	m_color->setText(tr("Colour…"));
	m_color->setAutoRaise(true);
	form->addRow(tr("Colour"), m_color);
	m_info = new QLabel(props);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	form->addRow(m_info);
	split->addWidget(props);
	split->setStretchFactor(1, 1);
	split->setSizes({ 170, 800, 260 });
	layout->addWidget(split, 1);

	const auto apply = [this] {
		if (m_updating || m_selected.size() != 1) return;
		const int i = m_selected.first();
		const QVector3D pos(float(m_pos[0]->value()), float(m_pos[1]->value()), float(m_pos[2]->value()));
		const QVector3D rot(float(m_rot[0]->value()), float(m_rot[1]->value()), float(m_rot[2]->value()));
		const QVector3D sc(float(m_scale[0]->value()), float(m_scale[1]->value()), float(m_scale[2]->value()));
		edit(tr("Transform"), [i, pos, rot, sc](Scene &s) {
			s.objects[i].position = pos;
			s.objects[i].rotation = rot;
			s.objects[i].scale = sc;
		}, true);
	};
	for (int k = 0; k < 3; ++k) {
		for (QDoubleSpinBox *b : { m_pos[k], m_rot[k], m_scale[k] }) {
			connect(b, &QDoubleSpinBox::editingFinished, this, apply);
		}
	}
	connect(m_name, &QLineEdit::editingFinished, this, [this] {
		if (m_updating || m_selected.size() != 1) return;
		const int i = m_selected.first();
		const QString name = m_name->text().trimmed();
		if (name.isEmpty() || name == m_scene.objects[i].name) return;
		edit(tr("Rename"), [i, name](Scene &s) { s.objects[i].name = name; });
	});
	connect(m_color, &QToolButton::clicked, this, [this] {
		if (m_selected.isEmpty()) return;
		const QColor c = EditorKit::pickColor(this, m_scene.objects[m_selected.first()].color, tr("Colour"));
		if (!c.isValid()) return;
		const QList<int> sel = m_selected;
		edit(tr("Colour"), [sel, c](Scene &s) { for (int i : sel) s.objects[i].color = c; });
	});
	connect(m_list, &QListWidget::itemSelectionChanged, this, [this] {
		if (m_updating) return;
		m_selected.clear();
		for (QListWidgetItem *item : m_list->selectedItems()) {
			m_selected << m_list->row(item);
		}
		m_canvas->update();
		refreshProperties();
	});
	connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (m_updating) return;
		const int i = m_list->row(item);
		const bool visible = item->checkState() == Qt::Checked;
		if (i >= 0 && i < m_scene.objects.size() && m_scene.objects[i].visible != visible) {
			edit(visible ? tr("Show") : tr("Hide"), [i, visible](Scene &s) { s.objects[i].visible = visible; });
		}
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
	shortcut(QKeySequence(Qt::Key_Delete), [this] {
		if (m_selected.isEmpty() || !m_canvas->hasFocus()) return;
		QList<int> sel = m_selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		m_selected.clear();
		edit(tr("Delete"), [sel](Scene &s) { for (int i : sel) s.objects.removeAt(i); });
	});
	shortcut(QKeySequence(QStringLiteral("Ctrl+D")), [this] {
		if (m_selected.isEmpty()) return;
		const QList<int> sel = m_selected;
		edit(tr("Duplicate"), [sel](Scene &s) {
			for (int i : sel) {
				Object o = s.objects[i];
				o.name += QStringLiteral(" copy");
				o.position += QVector3D(0.2f, 0, 0.2f);
				s.objects << o;
			}
		});
	});
	const auto setMode = [this](const QString &mode) {
		m_mode = mode;
		m_canvas->update();
	};
	shortcut(QKeySequence(Qt::Key_G), [setMode] { setMode(QStringLiteral("move")); });
	shortcut(QKeySequence(Qt::Key_R), [setMode] { setMode(QStringLiteral("rotate")); });
	shortcut(QKeySequence(Qt::Key_S), [setMode] { setMode(QStringLiteral("scale")); });
	for (const QString &a : { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") }) {
		shortcut(QKeySequence(a.toUpper()), [this, a] {
			m_axis = m_axis == a ? QString() : a;
			m_canvas->update();
		});
	}
	reload();
}

QString ModelEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool ModelEditor::isModified() const
{
	return m_modified;
}

void ModelEditor::reload()
{
	QString error;
	Scene s;
	m_nativeSave = true;
	const QString suffix = QFileInfo(m_path).suffix().toLower();
	if (QFileInfo::exists(m_path) && !Scene3D::load(m_path, &s, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
	} else {
		QStringList notes = s.warnings;
		if (suffix == QLatin1String("fbx")) {
			m_nativeSave = false;
			notes.prepend(tr("FBX is read only: saving asks for a GLB, OBJ, STL, PLY or .ryscene3d file."));
		}
		if (suffix == QLatin1String("obj") || suffix == QLatin1String("stl") || suffix == QLatin1String("ply")) {
			notes.prepend(tr("%1 keeps no object transforms: saving writes the objects where they are.").arg(suffix.toUpper()));
		}
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	m_scene = s;
	m_selected.clear();
	m_undo->clear();
	m_modified = false;
	refreshList();
	refreshProperties();
	m_canvas->fit();
	emit modificationChanged(false);
}

void ModelEditor::edit(const QString &label, const std::function<void(Scene &)> &fn, bool merge)
{
	class Step : public QUndoCommand
	{
	public:
		Step(ModelEditor *e, const Scene &before, const Scene &after, const QString &text, int id) : QUndoCommand(text), m_e(e), m_before(before), m_after(after), m_id(id) { }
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
		bool mergeWith(const QUndoCommand *o) override
		{
			if (o->id() != m_id || o->text() != text()) return false;
			m_after = static_cast<const Step *>(o)->m_after;
			return true;
		}

	private:
		void apply(const Scene &s)
		{
			m_e->m_scene = s;
			m_e->m_modified = true;
			m_e->m_selected.removeIf([&s](int i) { return i >= s.objects.size(); });
			m_e->refreshList();
			m_e->refreshProperties();
			m_e->m_canvas->update();
			emit m_e->modificationChanged(true);
		}
		ModelEditor *m_e;
		Scene m_before, m_after;
		int m_id;
		bool m_first = true;
	};
	const Scene before = m_scene;
	fn(m_scene);
	m_undo->push(new Step(this, before, m_scene, label, merge ? 9 : -1));
	m_modified = true;
	m_selected.removeIf([this](int i) { return i >= m_scene.objects.size(); });
	refreshList();
	refreshProperties();
	m_canvas->update();
	emit modificationChanged(true);
}

bool ModelEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Model"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".glb"),
			tr("glTF binary (*.glb);;glTF (*.gltf);;Wavefront OBJ (*.obj);;STL (*.stl);;PLY (*.ply);;RYTE scene (*.ryscene3d)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool ModelEditor::saveAs(const QString &path)
{
	QString error;
	if (!Scene3D::save(path, m_scene, &error)) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	m_path = path;
	m_nativeSave = true;
	m_modified = false;
	emit titleChanged();
	emit modificationChanged(false);
	return true;
}

