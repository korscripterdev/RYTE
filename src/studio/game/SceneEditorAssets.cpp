// Game scene editor › the Assets tab (the scene's pictures and sounds, dragged onto the scene)
// and the Timeline tab (keyframes for an object's position, turn, size and fade).
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QTabWidget>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>

namespace {

// The fields the engine's keyframes can drive (tweenable in ryte-engine.js), in display order.
const QStringList keyProps { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("rotation"), QStringLiteral("scaleX"), QStringLiteral("scaleY"), QStringLiteral("alpha") };

double fieldDefault(const QString &prop)
{
	return prop.startsWith(QLatin1String("scale")) || prop == QLatin1String("alpha") ? 1 : 0;
}

// The value of a track at t: straight lines between keys, held before the first and after the last (as the engine does).
double trackValue(const QJsonArray &keys, double t, double fallback)
{
	if (keys.isEmpty()) return fallback;
	const auto at = [&](int i) { return keys[i].toArray(); };
	if (t <= at(0).at(0).toDouble()) return at(0).at(1).toDouble();
	for (int i = 1; i < keys.size(); ++i) {
		if (t <= at(i).at(0).toDouble()) {
			const double t0 = at(i - 1).at(0).toDouble(), t1 = at(i).at(0).toDouble();
			const double v0 = at(i - 1).at(1).toDouble(), v1 = at(i).at(1).toDouble();
			return t1 > t0 ? v0 + (v1 - v0) * (t - t0) / (t1 - t0) : v1;
		}
	}
	return at(keys.size() - 1).at(1).toDouble();
}

} // namespace

// One row per track with its keys as diamonds and the current time as a line; a click sets the time.
class TimelineStrip : public QWidget
{
public:
	explicit TimelineStrip(QWidget *parent, std::function<void(double)> seek) : QWidget(parent), m_seek(std::move(seek))
	{
		setMinimumHeight(int(keyProps.size()) * 20 + 22);
		setMouseTracking(false);
	}
	QJsonObject tracks;
	double duration = 1, time = 0;

protected:
	static constexpr int labelWidth = 64;
	double xOf(double t) const { return labelWidth + (width() - labelWidth - 8) * (duration > 0 ? t / duration : 0); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QColor text = palette().color(QPalette::Text), muted = palette().color(QPalette::PlaceholderText);
		// The ruler: a tick every tenth of the length, seconds written at the ends.
		p.setPen(muted);
		for (int i = 0; i <= 10; ++i) p.drawLine(QPointF(xOf(duration * i / 10), 14), QPointF(xOf(duration * i / 10), i % 5 ? 18 : 20));
		p.drawText(QRectF(labelWidth, 0, 60, 14), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("0s"));
		p.drawText(QRectF(width() - 68, 0, 60, 14), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1s").arg(duration, 0, 'g', 3));
		for (int r = 0; r < keyProps.size(); ++r) {
			const double y = 22 + r * 20 + 10;
			const QJsonArray keys = tracks.value(keyProps[r]).toArray();
			p.setPen(keys.isEmpty() ? muted : text);
			p.drawText(QRectF(4, y - 10, labelWidth - 8, 20), Qt::AlignLeft | Qt::AlignVCenter, keyProps[r]);
			p.setPen(QPen(muted, 1, Qt::DotLine));
			p.drawLine(QPointF(labelWidth, y), QPointF(width() - 8, y));
			p.setPen(Qt::NoPen);
			p.setBrush(RYTE_THEME.theme().color("accent"));
			for (const QJsonValue &k : keys) {
				const QPointF c(xOf(k.toArray().at(0).toDouble()), y);
				p.drawPolygon(QPolygonF { c + QPointF(0, -5), c + QPointF(5, 0), c + QPointF(0, 5), c + QPointF(-5, 0) });
			}
		}
		p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 1.5));
		p.drawLine(QPointF(xOf(time), 12), QPointF(xOf(time), height()));
	}
	void mousePressEvent(QMouseEvent *e) override { seekTo(e->position().x()); }
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (e->buttons() & Qt::LeftButton) seekTo(e->position().x());
	}

private:
	void seekTo(double x)
	{
		const double t = qBound(0.0, (x - labelWidth) / qMax(1, width() - labelWidth - 8) * duration, duration);
		m_seek(std::round(t * 100) / 100); // hundredths of a second, so keys line up
	}
	std::function<void(double)> m_seek;
};

void SceneEditor::buildAssetsTab(QTabWidget *tabs)
{
	auto *page = new QWidget(tabs);
	auto *v = new QVBoxLayout(page);
	m_assetList = new QListWidget(page);
	m_assetList->setViewMode(QListView::IconMode);
	m_assetList->setIconSize(QSize(64, 64));
	m_assetList->setGridSize(QSize(92, 96));
	m_assetList->setResizeMode(QListView::Adjust);
	m_assetList->setMovement(QListView::Static);
	m_assetList->setDragEnabled(true);
	m_assetList->setToolTip(tr("Drag a picture onto the scene to place it; double-click to give it to the selected sprite"));
	v->addWidget(m_assetList, 1);
	auto *row = new QHBoxLayout;
	const auto button = [page, row](const QString &text) {
		auto *b = new QToolButton(page);
		b->setText(text);
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	connect(button(tr("Import Picture…")), &QToolButton::clicked, this, [this] { importAsset(false); });
	connect(button(tr("Import Sound…")), &QToolButton::clicked, this, [this] { importAsset(true); });
	row->addStretch(1);
	v->addLayout(row);
	tabs->addTab(page, tr("Assets"));
	connect(m_assetList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		if (item->data(Qt::UserRole + 1).toBool()) return; // a sound: nothing to place
		const QString name = item->data(Qt::UserRole).toString();
		const QJsonObject e = entity(m_selected);
		if (e.value(QStringLiteral("components")).toObject().contains(QStringLiteral("sprite"))) {
			const QString id = m_selected;
			edit(tr("Picture"), [this, id, name](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonObject sprite = c.value(QStringLiteral("sprite")).toObject();
				sprite.insert(QStringLiteral("image"), name);
				c.insert(QStringLiteral("sprite"), sprite);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			});
			refreshInspector();
		} else {
			const double W = m_scene.value(QStringLiteral("width")).toDouble(960), H = m_scene.value(QStringLiteral("height")).toDouble(540);
			dropAsset(name, QPointF(W / 2, H / 2) + m_view->pan);
		}
	});
}

void SceneEditor::refreshAssets()
{
	if (!m_assetList) return;
	m_assetList->clear();
	const QJsonObject assets = m_scene.value(QStringLiteral("assets")).toObject();
	const QColor icon = palette().color(QPalette::Text);
	for (const bool sound : { false, true }) {
		const QJsonObject group = assets.value(sound ? QStringLiteral("sounds") : QStringLiteral("images")).toObject();
		for (auto it = group.begin(); it != group.end(); ++it) {
			auto *item = new QListWidgetItem(it.key(), m_assetList);
			item->setData(Qt::UserRole, it.key());
			item->setData(Qt::UserRole + 1, sound);
			item->setToolTip(it.value().toString());
			const QImage img = sound ? QImage() : m_preview->image(it.key());
			if (!img.isNull()) {
				item->setIcon(QIcon(QPixmap::fromImage(img.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
			} else {
				item->setIcon(RYTE_THEME.icon(sound ? QStringLiteral("volume") : QStringLiteral("image"), icon));
			}
			if (sound) item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
		}
	}
	if (m_assetList->count() == 0) {
		auto *hint = new QListWidgetItem(tr("No pictures or sounds yet: import one below"), m_assetList);
		hint->setFlags(Qt::NoItemFlags);
	}
}

void SceneEditor::dropAsset(const QString &name, QPointF world)
{
	const QImage img = m_preview->image(name);
	// Sized to the picture, but no bigger than 256 px on its long side.
	QSizeF size = img.isNull() ? QSizeF(64, 64) : QSizeF(img.size());
	if (qMax(size.width(), size.height()) > 256) size.scale(256, 256, Qt::KeepAspectRatio);
	const QJsonObject e { { "id", QUuid::createUuid().toString(QUuid::Id128).left(10) }, { "name", name }, { "x", std::round(world.x()) }, { "y", std::round(world.y()) },
		{ "components", QJsonObject { { "sprite", QJsonObject { { "image", name }, { "width", std::round(size.width()) }, { "height", std::round(size.height()) } } } } } };
	edit(tr("Add Picture"), [e](QJsonObject &s) {
		QJsonArray ents = s.value(QStringLiteral("entities")).toArray();
		ents.append(e);
		s.insert(QStringLiteral("entities"), ents);
	});
	refreshTree();
	select(e.value(QStringLiteral("id")).toString());
}

void SceneEditor::buildTimelineTab(QTabWidget *tabs)
{
	auto *page = new QWidget(tabs);
	auto *v = new QVBoxLayout(page);
	auto *top = new QHBoxLayout;
	top->addWidget(new QLabel(tr("Length"), page));
	m_keyDuration = new QDoubleSpinBox(page);
	m_keyDuration->setRange(0.1, 600);
	m_keyDuration->setDecimals(2);
	m_keyDuration->setSuffix(tr(" s"));
	top->addWidget(m_keyDuration);
	m_keyLoop = new QCheckBox(tr("Loop"), page);
	top->addWidget(m_keyLoop);
	top->addStretch(1);
	v->addLayout(top);
	m_timeline = new TimelineStrip(page, [this](double t) {
		m_keyTime = qMin(t, m_keyDuration->value());
		poseAt(m_keyTime);
		refreshTimeline();
	});
	v->addWidget(m_timeline);
	auto *row = new QHBoxLayout;
	const auto button = [page, row](const QString &text, const QString &tip) {
		auto *b = new QToolButton(page);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	connect(button(tr("Key Current Values"), tr("Store where the object is now (position, turn, size, fade) at the orange line")), &QToolButton::clicked, this,
		[this] { keyTimeline(false); });
	connect(button(tr("Delete Keys Here"), tr("Remove the keys at the orange line")), &QToolButton::clicked, this, [this] { keyTimeline(true); });
	QToolButton *clear = button(tr("Remove Animation"), tr("Remove all keyframes from the selected object"));
	row->addStretch(1);
	v->addLayout(row);
	m_keyHint = new QLabel(page);
	m_keyHint->setObjectName(QStringLiteral("Muted"));
	m_keyHint->setWordWrap(true);
	v->addWidget(m_keyHint);
	v->addStretch(1);
	tabs->addTab(page, tr("Timeline"));

	const auto setKeyframeField = [this](const QString &key, const QJsonValue &value) {
		if (m_updating || m_selected.isEmpty()) return;
		const QString id = m_selected;
		edit(tr("Timeline"), [this, id, key, value](QJsonObject &s) {
			QJsonObject en = entity(id);
			QJsonObject c = en.value(QStringLiteral("components")).toObject();
			QJsonObject kf = c.value(QStringLiteral("keyframes")).toObject();
			kf.insert(key, value);
			c.insert(QStringLiteral("keyframes"), kf);
			en.insert(QStringLiteral("components"), c);
			setEntity(s, en);
		}, true);
		refreshTimeline();
	};
	connect(m_keyDuration, &QDoubleSpinBox::valueChanged, this, [setKeyframeField](double d) { setKeyframeField(QStringLiteral("duration"), d); });
	connect(m_keyLoop, &QCheckBox::toggled, this, [setKeyframeField](bool on) { setKeyframeField(QStringLiteral("loop"), on); });
	connect(clear, &QToolButton::clicked, this, [this] {
		if (m_selected.isEmpty()) return;
		const QString id = m_selected;
		edit(tr("Remove Animation"), [this, id](QJsonObject &s) {
			QJsonObject en = entity(id);
			QJsonObject c = en.value(QStringLiteral("components")).toObject();
			c.remove(QStringLiteral("keyframes"));
			en.insert(QStringLiteral("components"), c);
			setEntity(s, en);
		});
		m_keyTime = 0;
		refreshTimeline();
	});
}

void SceneEditor::refreshTimeline()
{
	if (!m_timeline) return;
	const bool was = m_updating;
	m_updating = true;
	const QJsonObject e = entity(m_selected);
	const QJsonObject kf = e.value(QStringLiteral("components")).toObject().value(QStringLiteral("keyframes")).toObject();
	m_keyDuration->setValue(kf.value(QStringLiteral("duration")).toDouble(2));
	m_keyLoop->setChecked(kf.value(QStringLiteral("loop")).toBool(true));
	m_keyTime = qMin(m_keyTime, m_keyDuration->value());
	m_timeline->tracks = kf.value(QStringLiteral("tracks")).toObject();
	m_timeline->duration = m_keyDuration->value();
	m_timeline->time = m_keyTime;
	m_timeline->update();
	m_timeline->setEnabled(!e.isEmpty());
	m_keyHint->setText(e.isEmpty() ? tr("Pick an object to animate it.")
								   : tr("At %1 s. Click the strip to pick a time, move or change the object, then Key Current Values. ▶ Play runs the animation.")
										 .arg(m_keyTime, 0, 'f', 2));
	m_updating = was;
}

void SceneEditor::keyTimeline(bool remove)
{
	if (m_selected.isEmpty()) return;
	const QString id = m_selected;
	const double t = m_keyTime;
	edit(remove ? tr("Delete Keys") : tr("Key Values"), [this, id, t, remove](QJsonObject &s) {
		QJsonObject en = entity(id);
		QJsonObject c = en.value(QStringLiteral("components")).toObject();
		QJsonObject kf = c.value(QStringLiteral("keyframes")).toObject();
		if (!kf.contains(QStringLiteral("duration"))) kf.insert(QStringLiteral("duration"), m_keyDuration->value());
		QJsonObject tracks = kf.value(QStringLiteral("tracks")).toObject();
		for (const QString &prop : keyProps) {
			QJsonArray keys = tracks.value(prop).toArray();
			for (qsizetype i = keys.size() - 1; i >= 0; --i) {
				if (std::fabs(keys[i].toArray().at(0).toDouble() - t) < 0.005) keys.removeAt(i);
			}
			if (!remove) {
				qsizetype at = 0;
				while (at < keys.size() && keys[at].toArray().at(0).toDouble() < t) ++at;
				keys.insert(at, QJsonArray { t, en.value(prop).toDouble(fieldDefault(prop)) });
			}
			if (keys.isEmpty()) tracks.remove(prop); else tracks.insert(prop, keys);
		}
		if (tracks.isEmpty()) {
			c.remove(QStringLiteral("keyframes"));
		} else {
			kf.insert(QStringLiteral("tracks"), tracks);
			c.insert(QStringLiteral("keyframes"), kf);
		}
		en.insert(QStringLiteral("components"), c);
		setEntity(s, en);
	});
	refreshTimeline();
}

void SceneEditor::poseAt(double t)
{
	const QJsonObject e = entity(m_selected);
	const QJsonObject tracks = e.value(QStringLiteral("components")).toObject().value(QStringLiteral("keyframes")).toObject().value(QStringLiteral("tracks")).toObject();
	if (tracks.isEmpty()) return;
	const QString id = m_selected;
	edit(tr("Timeline"), [this, id, t, tracks](QJsonObject &s) {
		QJsonObject en = entity(id);
		for (auto it = tracks.begin(); it != tracks.end(); ++it) {
			if (keyProps.contains(it.key())) en.insert(it.key(), trackValue(it.value().toArray(), t, en.value(it.key()).toDouble(fieldDefault(it.key()))));
		}
		setEntity(s, en);
	}, true);
	m_view->update();
}
