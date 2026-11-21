#include "office/cad/DrawingEditor.h"
#include "office/cad/DrawingEditorParts.h"

#include "core/Settings.h"
#include "office/common/EditorKit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QRegularExpression>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;
using namespace CadParts;

// ---- Canvas -----------------------------------------------------------------------------------

// ---- Editor -----------------------------------------------------------------------------------

bool DrawingEditor::handles(const QString &path)
{
	const QString s = QFileInfo(path).suffix().toLower();
	return s == QLatin1String("dxf") || s == QLatin1String("dwg");
}

bool DrawingEditor::createEmpty(const QString &path, QString *error)
{
	Dxf::Drawing d;
	d.layers << QStringLiteral("0");
	return Dxf::save(path, d, error);
}

QString DrawingEditor::converterPath() const
{
	return Settings::stringValue("cad.dwgConverter");
}

DrawingEditor::DrawingEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo->setUndoLimit(200);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_canvas = new CadCanvas(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);
	auto *split = new QSplitter(this);
	split->addWidget(m_canvas);
	auto *side = new QWidget(split);
	auto *sl = new QVBoxLayout(side);
	sl->setContentsMargins(4, 4, 4, 4);
	auto *title = new QLabel(tr("Layers (tick to show, double-click to draw on)"), side);
	title->setObjectName(QStringLiteral("Muted"));
	title->setWordWrap(true);
	sl->addWidget(title);
	m_layers = new QListWidget(side);
	sl->addWidget(m_layers, 1);
	auto *lb = new QHBoxLayout;
	auto *addLayer = new QToolButton(side);
	addLayer->setText(tr("New"));
	auto *colourLayer = new QToolButton(side);
	colourLayer->setText(tr("Colour"));
	auto *delLayer = new QToolButton(side);
	delLayer->setText(tr("Delete"));
	for (QToolButton *b : { addLayer, colourLayer, delLayer }) {
		b->setAutoRaise(true);
		lb->addWidget(b);
	}
	sl->addLayout(lb);
	split->addWidget(side);
	split->setStretchFactor(0, 1);
	split->setSizes({ 900, 200 });
	layout->addWidget(split, 1);
	auto *bottom = new QWidget(this);
	auto *bl = new QHBoxLayout(bottom);
	bl->setContentsMargins(6, 2, 6, 2);
	m_command = new QLineEdit(bottom);
	m_command->setPlaceholderText(tr("Point: x,y or @dx,dy · Enter alone finishes"));
	m_command->setMaximumWidth(280);
	m_status = new QLabel(bottom);
	m_status->setObjectName(QStringLiteral("Muted"));
	bl->addWidget(m_command);
	bl->addWidget(m_status, 1);
	layout->addWidget(bottom);

	connect(m_command, &QLineEdit::returnPressed, this, [this] {
		const QString t = m_command->text().trimmed();
		m_command->clear();
		if (t.isEmpty()) {
			m_canvas->finish();
			return;
		}
		static const QRegularExpression re(QStringLiteral("^(@?)\\s*(-?[0-9.]+)\\s*[, ]\\s*(-?[0-9.]+)$"));
		const auto m = re.match(t);
		if (!m.hasMatch()) {
			setStatus(tr("Type a point as x,y or @dx,dy"));
			return;
		}
		m_canvas->addPoint(QPointF(m.captured(2).toDouble(), m.captured(3).toDouble()), !m.captured(1).isEmpty());
	});
	connect(m_layers, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (m_updating) return;
		const QString name = item->data(Qt::UserRole).toString();
		if (item->checkState() == Qt::Checked) m_canvas->hidden.remove(name); else m_canvas->hidden.insert(name);
		m_canvas->update();
	});
	connect(m_layers, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		m_layer = item->data(Qt::UserRole).toString();
		refreshLayers();
	});
	connect(addLayer, &QToolButton::clicked, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("New Layer"), tr("Name"), QLineEdit::Normal, QString(), &ok).trimmed();
		if (!ok || name.isEmpty() || m_drawing.layers.contains(name)) return;
		edit(tr("New Layer"), [name](Dxf::Drawing &d) {
			d.layers << name;
			d.layerColors.insert(name, 7);
		});
		m_layer = name;
		refreshLayers();
	});
	connect(colourLayer, &QToolButton::clicked, this, [this] {
		QStringList names;
		for (const auto &c : layerColours()) names << tr(c.second);
		const int i = EditorKit::askChoice(this, tr("Layer Colour"), m_layer, names);
		if (i < 0) return;
		const QString layer = m_layer;
		const int aci = layerColours()[i].first;
		edit(tr("Layer Colour"), [layer, aci](Dxf::Drawing &d) { d.layerColors.insert(layer, aci); });
	});
	connect(delLayer, &QToolButton::clicked, this, [this] {
		const QString layer = m_layer;
		if (layer == QLatin1String("0")) return;
		for (const Entity &e : m_drawing.entities) {
			if (e.layer == layer) {
				setStatus(tr("The layer still has shapes; delete or move them first"));
				return;
			}
		}
		edit(tr("Delete Layer"), [layer](Dxf::Drawing &d) {
			d.layers.removeAll(layer);
			d.layerColors.remove(layer);
		});
		m_layer = QStringLiteral("0");
		refreshLayers();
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
	shortcut(QKeySequence::SelectAll, [this] {
		m_canvas->selected.clear();
		for (int i = 0; i < m_drawing.entities.size(); ++i) m_canvas->selected << i;
		selectionChanged();
	});
	reload();
}

QString DrawingEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool DrawingEditor::isModified() const
{
	return m_modified;
}

void DrawingEditor::setStatus(const QString &text)
{
	m_status->setText(text);
}

void DrawingEditor::reload()
{
	QString error;
	Dxf::Drawing d;
	QStringList notes;
	m_nativeSave = true;
	QString source = m_path;
	if (QFileInfo(m_path).suffix().compare(QLatin1String("dwg"), Qt::CaseInsensitive) == 0 && QFileInfo::exists(m_path)) {
		QFile f(m_path);
		if (f.open(QIODevice::ReadOnly)) {
			const QString version = Dxf::dwgVersion(f.read(6));
			if (!version.isEmpty()) {
				notes << tr("DWG from %1").arg(version);
			}
		}
		m_dwgTemp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("ryte-dwg-%1.dxf").arg(QUuid::createUuid().toString(QUuid::Id128)));
		if (!Dxf::dwgToDxf(m_path, m_dwgTemp, converterPath(), &error)) {
			m_notice->setText(error);
			m_notice->show();
			m_drawing = Dxf::Drawing();
			m_drawing.layers << QStringLiteral("0");
			m_nativeSave = false;
			refreshLayers();
			return;
		}
		source = m_dwgTemp;
	}
	if (QFileInfo::exists(source) && !Dxf::load(source, &d, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
	} else {
		if (!d.skipped.isEmpty()) {
			QStringList kinds;
			for (auto it = d.skipped.cbegin(); it != d.skipped.cend(); ++it) {
				kinds << QStringLiteral("%1 × %2").arg(it.key()).arg(it.value());
			}
			notes << tr("Not editable and dropped when saving: %1").arg(kinds.join(QStringLiteral(", ")));
		}
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	if (d.layers.isEmpty() || !d.layers.contains(QStringLiteral("0"))) {
		d.layers.prepend(QStringLiteral("0"));
	}
	if (!m_dwgTemp.isEmpty()) {
		QFile::remove(m_dwgTemp);
		m_dwgTemp.clear();
	}
	m_drawing = d;
	m_layer = QStringLiteral("0");
	m_canvas->selected.clear();
	m_undo->clear();
	m_modified = false;
	refreshLayers();
	m_canvas->fit();
	emit modificationChanged(false);
}

void DrawingEditor::edit(const QString &label, const std::function<void(Dxf::Drawing &)> &fn)
{
	class Step : public QUndoCommand
	{
	public:
		Step(DrawingEditor *e, const Dxf::Drawing &b, const Dxf::Drawing &a, const QString &t) : QUndoCommand(t), m_e(e), m_b(b), m_a(a) { }
		void undo() override { apply(m_b); }
		void redo() override
		{
			if (m_first) {
				m_first = false;
				return;
			}
			apply(m_a);
		}

	private:
		void apply(const Dxf::Drawing &d)
		{
			m_e->m_drawing = d;
			m_e->m_modified = true;
			m_e->m_canvas->selected.removeIf([&d](int i) { return i >= d.entities.size(); });
			m_e->refreshLayers();
			m_e->m_canvas->update();
			emit m_e->modificationChanged(true);
		}
		DrawingEditor *m_e;
		Dxf::Drawing m_b, m_a;
		bool m_first = true;
	};
	const Dxf::Drawing before = m_drawing;
	fn(m_drawing);
	Dxf::updateBounds(m_drawing);
	m_undo->push(new Step(this, before, m_drawing, label));
	m_modified = true;
	m_canvas->selected.removeIf([this](int i) { return i >= m_drawing.entities.size(); });
	m_canvas->update();
	emit modificationChanged(true);
}

bool DrawingEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Drawing"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".dxf"), tr("DXF R12 (*.dxf);;DWG (*.dwg)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool DrawingEditor::saveAs(const QString &path)
{
	QString error;
	if (!Dxf::save(path, m_drawing, &error, converterPath())) {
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

