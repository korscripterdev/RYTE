// Game scene editor › the Tiles tab: paint the selected tilemap with the mouse.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"
#include "studio/game/TileMap.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
constexpr int CharRole = Qt::UserRole, FrameRole = Qt::UserRole + 1;

QJsonObject tilemapOf(const QJsonObject &e)
{
	return e.value(QStringLiteral("components")).toObject().value(QStringLiteral("tilemap")).toObject();
}
} // namespace

void SceneEditor::buildTilesTab(QTabWidget *tabs)
{
	auto *tab = new QWidget(tabs);
	auto *l = new QVBoxLayout(tab);
	auto *tools = new QHBoxLayout;
	const auto toolButton = [tab, tools](const QString &text, const QString &tip) {
		auto *b = new QToolButton(tab);
		b->setText(text);
		b->setToolTip(tip);
		b->setCheckable(true);
		b->setAutoRaise(true);
		tools->addWidget(b);
		return b;
	};
	m_paintButton = toolButton(tr("Paint Tiles"), tr("Click or drag in the scene to paint the selected tilemap; right-drag still pans"));
	connect(m_paintButton, &QToolButton::toggled, this, [this](bool on) {
		if (on && tilemapOf(entity(m_selected)).isEmpty()) m_status->setText(tr("Select a tilemap object first (Add › Tilemap)"));
		m_view->update();
	});
	auto *group = m_tileTools = new QButtonGroup(tab);
	const QStringList names { tr("Brush"), tr("Fill"), tr("Erase") };
	const QStringList tips { tr("Paint one tile at a time"), tr("Fill the joined area of the same tile"), tr("Clear tiles") };
	for (int i = 0; i < names.size(); ++i) {
		QToolButton *b = toolButton(names[i], tips[i]);
		b->setChecked(i == 0);
		group->addButton(b, i);
	}
	connect(group, &QButtonGroup::idClicked, this, [this](int id) {
		m_tileTool = id;
		m_paintButton->setChecked(true);
	});
	tools->addStretch(1);
	l->addLayout(tools);
	m_tileHint = new QLabel(tab);
	m_tileHint->setObjectName(QStringLiteral("Muted"));
	m_tileHint->setWordWrap(true);
	l->addWidget(m_tileHint);
	m_tileGrid = new QToolButton(tab);
	m_tileGrid->setAutoRaise(true);
	l->addWidget(m_tileGrid);
	m_tileList = new QListWidget(tab);
	m_tileList->setViewMode(QListView::IconMode);
	m_tileList->setIconSize(QSize(32, 32));
	m_tileList->setResizeMode(QListView::Adjust);
	m_tileList->setMovement(QListView::Static);
	m_tileList->setSpacing(4);
	l->addWidget(m_tileList, 1);
	auto *row = new QHBoxLayout;
	m_tileSolid = new QCheckBox(tr("Solid (blocks)"), tab);
	m_tileSolid->setToolTip(tr("Whether the selected tile blocks bodies; collisions report the tilemap object"));
	row->addWidget(m_tileSolid);
	row->addStretch(1);
	auto *addColour = new QToolButton(tab);
	addColour->setText(tr("+ Colour Tile…"));
	addColour->setAutoRaise(true);
	row->addWidget(addColour);
	l->addLayout(row);
	tabs->addTab(tab, tr("Tiles"));

	connect(m_tileList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
		const QString solid = tilemapOf(entity(m_selected)).value(QStringLiteral("solid")).toString(QStringLiteral("#"));
		const QString c = item ? item->data(CharRole).toString() : QString();
		const QSignalBlocker block(m_tileSolid);
		m_tileSolid->setChecked(!c.isEmpty() && solid.contains(c));
		m_tileSolid->setEnabled(item != nullptr);
		if (item && m_tileTool == 2) {
			m_tileTool = 0;
			m_tileTools->button(0)->setChecked(true);
		}
	});
	connect(m_tileSolid, &QCheckBox::toggled, this, [this](bool on) {
		QListWidgetItem *item = m_tileList->currentItem();
		QJsonObject e = entity(m_selected);
		if (!item || tilemapOf(e).isEmpty()) return;
		QJsonObject comps = e.value(QStringLiteral("components")).toObject();
		QJsonObject tm = comps.value(QStringLiteral("tilemap")).toObject();
		const QChar c = tileChar(item, tm);
		QString solid = tm.value(QStringLiteral("solid")).toString(QStringLiteral("#"));
		solid.remove(c);
		if (on) solid += c;
		tm.insert(QStringLiteral("solid"), solid);
		comps.insert(QStringLiteral("tilemap"), tm);
		e.insert(QStringLiteral("components"), comps);
		edit(tr("Solid Tile"), [this, e](QJsonObject &s) { setEntity(s, e); });
		refreshInspector();
	});
	connect(addColour, &QToolButton::clicked, this, [this] {
		QJsonObject e = entity(m_selected);
		if (tilemapOf(e).isEmpty()) {
			m_status->setText(tr("Select a tilemap object first (Add › Tilemap)"));
			return;
		}
		const QColor colour = EditorKit::pickColor(this, QColor(0x6b, 0x4f, 0x3a), tr("Tile Colour"));
		if (!colour.isValid()) return;
		QJsonObject comps = e.value(QStringLiteral("components")).toObject();
		QJsonObject tm = comps.value(QStringLiteral("tilemap")).toObject();
		const QChar c = TileMap::freeChar(tm.value(QStringLiteral("map")).toString(), tm.value(QStringLiteral("colors")).toString(), tm.value(QStringLiteral("tiles")).toString());
		if (c.isNull()) {
			m_status->setText(tr("This tilemap has no free tile characters left"));
			return;
		}
		tm.insert(QStringLiteral("colors"), TileMap::setPair(tm.value(QStringLiteral("colors")).toString(), c, colour.name()));
		comps.insert(QStringLiteral("tilemap"), tm);
		e.insert(QStringLiteral("components"), comps);
		edit(tr("Colour Tile"), [this, e](QJsonObject &s) { setEntity(s, e); });
		m_tileChar = c;
		refreshInspector();
	});
	connect(m_tileGrid, &QToolButton::clicked, this, [this] {
		QJsonObject e = entity(m_selected);
		QJsonObject comps = e.value(QStringLiteral("components")).toObject();
		QJsonObject tm = comps.value(QStringLiteral("tilemap")).toObject();
		const QImage img = m_preview->image(tm.value(QStringLiteral("tileset")).toString());
		const int size = qMax(1, tm.value(QStringLiteral("tileSize")).toInt(32));
		if (img.isNull()) return;
		tm.insert(QStringLiteral("tilesetColumns"), qMax(1, img.width() / size));
		tm.insert(QStringLiteral("tilesetRows"), qMax(1, img.height() / size));
		comps.insert(QStringLiteral("tilemap"), tm);
		e.insert(QStringLiteral("components"), comps);
		edit(tr("Tileset Grid"), [this, e](QJsonObject &s) { setEntity(s, e); });
		refreshInspector();
	});
}

// The character an item paints; a tileset tile gets a free one (added to `tiles`) the first time.
QChar SceneEditor::tileChar(QListWidgetItem *item, QJsonObject &tm)
{
	const QString c = item->data(CharRole).toString();
	if (!c.isEmpty()) return c[0];
	const QChar free = TileMap::freeChar(tm.value(QStringLiteral("map")).toString(), tm.value(QStringLiteral("colors")).toString(), tm.value(QStringLiteral("tiles")).toString());
	if (free.isNull()) return QChar();
	tm.insert(QStringLiteral("tiles"), TileMap::setPair(tm.value(QStringLiteral("tiles")).toString(), free, QString::number(item->data(FrameRole).toInt())));
	item->setData(CharRole, QString(free));
	return free;
}

void SceneEditor::refreshTiles()
{
	const QJsonObject tm = tilemapOf(entity(m_selected));
	if (QListWidgetItem *cur = m_tileList->currentItem()) {
		const QString c = cur->data(CharRole).toString();
		if (!c.isEmpty()) m_tileChar = c[0];
	}
	const QSignalBlocker block(m_tileList);
	m_tileList->clear();
	m_tileGrid->hide();
	m_tileSolid->setEnabled(false);
	if (tm.isEmpty()) {
		m_tileHint->setText(tr("Select a tilemap object (Add › Tilemap) to paint its tiles here."));
		return;
	}
	const QString solid = tm.value(QStringLiteral("solid")).toString(QStringLiteral("#"));
	const auto tip = [solid](QChar c) { return solid.contains(c) ? tr("Tile %1 (solid)").arg(c) : tr("Tile %1").arg(c); };
	const QString tilesetName = tm.value(QStringLiteral("tileset")).toString();
	const QImage tileset = tilesetName.isEmpty() ? QImage() : m_preview->image(tilesetName);
	const int cols = qMax(1, tm.value(QStringLiteral("tilesetColumns")).toInt(1)), rows = qMax(1, tm.value(QStringLiteral("tilesetRows")).toInt(1));
	const int size = qMax(1, tm.value(QStringLiteral("tileSize")).toInt(32));
	QHash<int, QChar> byFrame;
	for (const auto &[c, v] : TileMap::pairs(tm.value(QStringLiteral("tiles")).toString())) byFrame.insert(v.toInt(), c);
	QListWidgetItem *select = nullptr;
	if (!tileset.isNull()) {
		const double fw = double(tileset.width()) / cols, fh = double(tileset.height()) / rows;
		for (int f = 0; f < cols * rows; ++f) {
			QPixmap pm(32, 32);
			pm.fill(Qt::transparent);
			QPainter p(&pm);
			p.drawImage(QRectF(0, 0, 32, 32), tileset, QRectF((f % cols) * fw, (f / cols) * fh, fw, fh));
			p.end();
			auto *item = new QListWidgetItem(QIcon(pm), QString(), m_tileList);
			item->setData(FrameRole, f);
			if (byFrame.contains(f)) {
				item->setData(CharRole, QString(byFrame.value(f)));
				item->setToolTip(tip(byFrame.value(f)));
				if (byFrame.value(f) == m_tileChar) select = item;
			} else {
				item->setToolTip(tr("Tileset tile %1").arg(f));
			}
		}
		if ((cols == 1 && rows == 1) && (tileset.width() > size || tileset.height() > size)) {
			m_tileGrid->setText(tr("Cut into %1 × %2 tiles").arg(qMax(1, tileset.width() / size)).arg(qMax(1, tileset.height() / size)));
			m_tileGrid->setToolTip(tr("Set the tileset's columns and rows from the picture and the tile size"));
			m_tileGrid->show();
		}
	}
	for (const auto &[c, colour] : TileMap::pairs(tm.value(QStringLiteral("colors")).toString())) {
		if (!tileset.isNull() && std::any_of(byFrame.cbegin(), byFrame.cend(), [c](QChar x) { return x == c; })) continue; // drawn from the tileset
		QPixmap pm(32, 32);
		pm.fill(QColor(colour));
		auto *item = new QListWidgetItem(QIcon(pm), QString(c), m_tileList);
		item->setData(CharRole, QString(c));
		item->setData(FrameRole, -1);
		item->setToolTip(tip(c));
		if (c == m_tileChar) select = item;
	}
	m_tileHint->setText(m_tileList->count() ? tr("Pick a tile, turn on Paint Tiles and paint in the scene. One stroke is one undo step.")
											: tr("Add a colour tile, or choose a tileset picture in Properties."));
	if (select) {
		m_tileList->setCurrentItem(select);
		m_tileSolid->setChecked(solid.contains(select->data(CharRole).toString()));
		m_tileSolid->setEnabled(true);
	}
}

bool SceneEditor::tilePainting() const
{
	return m_paintButton->isChecked() && !m_play && !tilemapOf(entity(m_selected)).isEmpty();
}

void SceneEditor::paintTile(QPointF world, bool start)
{
	if (!tilePainting() || (!start && m_tileTool == 1)) return; // fill once per click
	QJsonObject e = entity(m_selected);
	QJsonObject comps = e.value(QStringLiteral("components")).toObject();
	QJsonObject tm = comps.value(QStringLiteral("tilemap")).toObject();
	const double size = qMax(1, tm.value(QStringLiteral("tileSize")).toInt(32));
	const QPoint cell(int(std::floor((world.x() - e.value(QStringLiteral("x")).toDouble()) / size)),
		int(std::floor((world.y() - e.value(QStringLiteral("y")).toDouble()) / size)));
	if (start) m_strokeEdited = false;
	if (!start && cell == m_lastCell) return;
	const QPoint from = start ? cell : m_lastCell;
	m_lastCell = cell;
	QChar c = QLatin1Char('.');
	if (m_tileTool != 2) {
		QListWidgetItem *item = m_tileList->currentItem();
		if (!item) {
			m_status->setText(tr("Pick a tile in the Tiles tab first"));
			return;
		}
		c = tileChar(item, tm);
		if (c.isNull()) return;
	}
	const QString map = tm.value(QStringLiteral("map")).toString();
	QString painted = map;
	if (m_tileTool == 1) {
		painted = TileMap::fill(map, cell.x(), cell.y(), c);
	} else {
		// Every cell between the last mouse position and this one, so a fast drag leaves no gaps.
		const int steps = qMax(std::abs(cell.x() - from.x()), std::abs(cell.y() - from.y()));
		for (int i = 0; i <= steps; ++i) {
			const double t = steps ? double(i) / steps : 1;
			painted = TileMap::paint(painted, int(std::lround(from.x() + (cell.x() - from.x()) * t)), int(std::lround(from.y() + (cell.y() - from.y()) * t)), c);
		}
	}
	if (painted == map && tm.value(QStringLiteral("tiles")) == comps.value(QStringLiteral("tilemap")).toObject().value(QStringLiteral("tiles"))) {
		if (cell.x() < 0 || cell.y() < 0) m_status->setText(tr("Tiles start at the tilemap's top-left corner: move the object to paint further left or up"));
		return;
	}
	tm.insert(QStringLiteral("map"), painted);
	comps.insert(QStringLiteral("tilemap"), tm);
	e.insert(QStringLiteral("components"), comps);
	edit(tr("Paint Tiles"), [this, e](QJsonObject &s) { setEntity(s, e); }, m_strokeEdited); // the stroke is one undo step
	m_strokeEdited = true;
}

void SceneEditor::endTileStroke()
{
	m_lastCell = QPoint(-1, -1);
	refreshInspector();
}
