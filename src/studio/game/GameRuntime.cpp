#include "studio/game/GameRuntime.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QRadialGradient>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef RYTE_HAS_QML
#include <QJSEngine>
#include <QJSValue>
#endif

#ifdef RYTE_HAS_MULTIMEDIA
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <QUrl>
#endif

namespace {

QColor cssColor(const QString &s, const QColor &fallback)
{
	if (s.isEmpty()) {
		return fallback;
	}
	const QColor c(s);
	return c.isValid() ? c : fallback;
}

// Only files inside the game's folder (no "..", no absolute paths): a scene cannot read the disk.
QString insideFolder(const QString &folder, const QString &relative)
{
	if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains(QLatin1String(".."))) {
		return QString();
	}
	return QDir::cleanPath(QDir(folder).filePath(relative));
}

} // namespace

GameRuntime::GameRuntime(QObject *parent)
	: QObject(parent)
{
}

GameRuntime::~GameRuntime()
{
#ifdef RYTE_HAS_QML
	delete m_js;
#endif
}

bool GameRuntime::available()
{
#ifdef RYTE_HAS_QML
	return true;
#else
	return false;
#endif
}

QString GameRuntime::engineSource()
{
	QFile f(QStringLiteral(":/engine/ryte-engine.js"));
	return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QStringList GameRuntime::pluginFiles(const QString &folder)
{
	QStringList out;
	if (folder.isEmpty()) return out;
	for (const QFileInfo &fi : QDir(QDir(folder).filePath(QStringLiteral("plugins"))).entryInfoList({ QStringLiteral("*.js") }, QDir::Files, QDir::Name)) {
		out << fi.absoluteFilePath();
	}
	return out;
}

QString GameRuntime::pluginSource(const QString &folder)
{
	QString out;
	for (const QString &path : pluginFiles(folder)) {
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) continue;
		// Each plugin is compiled on its own (new Function), so a syntax error in one stops only that one.
		const QByteArray code = QJsonDocument(QJsonArray { QString::fromUtf8(f.readAll()) }).toJson(QJsonDocument::Compact);
		const QByteArray name = QJsonDocument(QJsonArray { QFileInfo(path).fileName() }).toJson(QJsonDocument::Compact);
		out += QStringLiteral("\ntry { (new Function(%1))(); } catch (err) { if (typeof console !== 'undefined') console.error(%2 + ': ' + err.message); }\n")
				   .arg(QString::fromUtf8(code.mid(1, code.size() - 2)), QString::fromUtf8(name.mid(1, name.size() - 2)));
	}
	return out;
}

QJsonArray GameRuntime::pluginDefinitions(const QString &folder, QString *error)
{
	QJsonArray defs;
#ifdef RYTE_HAS_QML
	QStringList problems;
	for (const QString &path : pluginFiles(folder)) {
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) continue;
		QJSEngine js;
		js.evaluate(QStringLiteral("var __defs = []; var RyteEngine = { defineBehavior: function (d) { __defs.push(d); }, evaluate: function () { return 0; } };"));
		const QJSValue r = js.evaluate(QString::fromUtf8(f.readAll()), path);
		if (r.isError()) {
			problems << QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), r.toString());
			continue;
		}
		// functions do not survive JSON; only the description is kept
		const QJSValue list = js.evaluate(QStringLiteral("JSON.stringify(__defs.map(function (d) { return { type: String(d.type || ''), label: String(d.label || d.type || ''), fields: d.fields || [] }; }))"));
		for (const QJsonValue &v : QJsonDocument::fromJson(list.toString().toUtf8()).array()) {
			if (!v.toObject().value(QStringLiteral("type")).toString().isEmpty()) defs.append(v);
		}
	}
	if (error) *error = problems.join(QLatin1Char('\n'));
#else
	Q_UNUSED(folder);
	if (error) error->clear();
#endif
	return defs;
}

bool GameRuntime::load(const QByteArray &sceneJson, const QString &folder, QString *error)
{
	m_folder = folder;
	m_images.clear();
	m_ok = false;
	const QJsonDocument doc = QJsonDocument::fromJson(sceneJson);
	if (!doc.isObject()) {
		*error = tr("The scene is not valid JSON");
		return false;
	}
	m_assets = doc.object().value(QStringLiteral("assets")).toObject();
#ifdef RYTE_HAS_QML
	delete m_js;
	m_js = new QJSEngine;
	m_js->installExtensions(QJSEngine::ConsoleExtension);
	const QString source = engineSource();
	if (source.isEmpty()) {
		*error = tr("The game engine runtime is missing from this build");
		return false;
	}
	QJSValue r = m_js->evaluate(source, QStringLiteral("ryte-engine.js"));
	if (r.isError()) {
		*error = r.toString();
		return false;
	}
	const QString plugins = pluginSource(folder);
	if (!plugins.isEmpty()) {
		r = m_js->evaluate(plugins, QStringLiteral("plugins"));
		if (r.isError()) {
			*error = r.toString();
			return false;
		}
	}
	QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
	m_js->globalObject().setProperty(QStringLiteral("__host"), m_js->newQObject(this));
	m_js->globalObject().setProperty(QStringLiteral("__scene"), QString::fromUtf8(sceneJson));
	r = m_js->evaluate(QStringLiteral("var __game = new RyteEngine.Game(__scene, __host); 1"));
	if (r.isError()) {
		*error = r.toString();
		return false;
	}
	m_ok = true;
	return true;
#else
	*error = tr("This build of RYTE has no JavaScript engine (Qt QML), so games cannot run");
	return false;
#endif
}

void GameRuntime::start()
{
#ifdef RYTE_HAS_QML
	if (m_ok) {
		const QJSValue r = m_js->evaluate(QStringLiteral("__game.start(); 1"));
		if (r.isError()) emit logged(QStringLiteral("error"), r.toString());
	}
#endif
}

void GameRuntime::step(double seconds)
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return;
	QJSValue game = m_js->globalObject().property(QStringLiteral("__game"));
	const QJSValue r = game.property(QStringLiteral("update")).callWithInstance(game, { QJSValue(seconds) });
	if (r.isError()) emit logged(QStringLiteral("error"), r.toString());
#else
	Q_UNUSED(seconds);
#endif
}

void GameRuntime::input(const QString &type, const QString &key, double x, double y)
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return;
	QJSValue game = m_js->globalObject().property(QStringLiteral("__game"));
	game.property(QStringLiteral("input")).callWithInstance(game, { QJSValue(type), QJSValue(key), QJSValue(x), QJSValue(y) });
#else
	Q_UNUSED(type);
	Q_UNUSED(key);
	Q_UNUSED(x);
	Q_UNUSED(y);
#endif
}

QJsonObject GameRuntime::displayList()
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return {};
	const QJSValue r = m_js->evaluate(QStringLiteral("JSON.stringify(__game.render())"));
	if (r.isError()) {
		emit logged(QStringLiteral("error"), r.toString());
		return {};
	}
	return QJsonDocument::fromJson(r.toString().toUtf8()).object();
#else
	return {};
#endif
}

QJsonObject GameRuntime::snapshot()
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return {};
	const QJSValue r = m_js->evaluate(QStringLiteral("JSON.stringify(__game.snapshot())"));
	return r.isError() ? QJsonObject() : QJsonDocument::fromJson(r.toString().toUtf8()).object();
#else
	return {};
#endif
}

QJsonObject GameRuntime::debugFrame()
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return {};
	const QJSValue r = m_js->evaluate(QStringLiteral("JSON.stringify({ fired: __game.fired || [], breakHit: __game.breakHit || null })"));
	return r.isError() ? QJsonObject() : QJsonDocument::fromJson(r.toString().toUtf8()).object();
#else
	return {};
#endif
}

void GameRuntime::setBreakpoint(const QString &entityId, int event, bool on)
{
#ifdef RYTE_HAS_QML
	if (!m_ok) return;
	QJSValue f = m_js->evaluate(QStringLiteral("(function (id, i, on) { var e = __game.byId[id]; var list = e && e.components.events;"
											   " if (list && list[i]) list[i].breakpoint = on; })"));
	f.call({ QJSValue(entityId), QJSValue(event), QJSValue(on) });
#else
	Q_UNUSED(entityId);
	Q_UNUSED(event);
	Q_UNUSED(on);
#endif
}

QStringList GameRuntime::errors()
{
	QStringList out;
	for (const QJsonValue &v : displayList().value(QStringLiteral("errors")).toArray()) out << v.toString();
	return out;
}

void GameRuntime::log(const QString &level, const QString &message)
{
	emit logged(level, message);
}

void GameRuntime::playSound(const QString &name)
{
#ifdef RYTE_HAS_MULTIMEDIA
	const QString path = insideFolder(m_folder, m_assets.value(QStringLiteral("sounds")).toObject().value(name).toString());
	if (path.isEmpty() || !QFileInfo::exists(path)) {
		emit logged(QStringLiteral("error"), tr("No sound \"%1\"").arg(name));
		return;
	}
	auto *effect = new QSoundEffect(this);
	effect->setSource(QUrl::fromLocalFile(path));
	connect(effect, &QSoundEffect::playingChanged, effect, [effect] {
		if (!effect->isPlaying()) effect->deleteLater();
	});
	effect->play();
#else
	Q_UNUSED(name);
#endif
}

void GameRuntime::playMusic(const QString &name, bool loop, double volume)
{
#ifdef RYTE_HAS_MULTIMEDIA
	stopMusic();
	const QString path = insideFolder(m_folder, m_assets.value(QStringLiteral("sounds")).toObject().value(name).toString());
	if (path.isEmpty() || !QFileInfo::exists(path)) {
		emit logged(QStringLiteral("error"), tr("No sound \"%1\"").arg(name));
		return;
	}
	auto *player = new QMediaPlayer(this);
	auto *output = new QAudioOutput(player);
	output->setVolume(float(qBound(0.0, volume, 1.0)));
	player->setAudioOutput(output);
	player->setSource(QUrl::fromLocalFile(path));
	player->setLoops(loop ? QMediaPlayer::Infinite : 1);
	connect(player, &QMediaPlayer::errorOccurred, this, [this, name](QMediaPlayer::Error, const QString &message) {
		emit logged(QStringLiteral("error"), tr("Music \"%1\": %2").arg(name, message));
	});
	connect(player, &QMediaPlayer::playbackStateChanged, this, [this, name](QMediaPlayer::PlaybackState state) {
		if (state == QMediaPlayer::PlayingState) emit logged(QStringLiteral("info"), tr("Playing music \"%1\"").arg(name));
	});
	player->play();
	m_music = player;
#else
	Q_UNUSED(name);
	Q_UNUSED(loop);
	Q_UNUSED(volume);
#endif
}

void GameRuntime::stopMusic()
{
	if (m_music) {
		m_music->deleteLater(); // stops it
		m_music = nullptr;
	}
}

void GameRuntime::setMusicVolume(double volume)
{
#ifdef RYTE_HAS_MULTIMEDIA
	if (auto *player = qobject_cast<QMediaPlayer *>(m_music); player && player->audioOutput()) {
		player->audioOutput()->setVolume(float(qBound(0.0, volume, 1.0)));
	}
#else
	Q_UNUSED(volume);
#endif
}

QString GameRuntime::loadScene(const QString &name)
{
	QString file = name.endsWith(QLatin1String(".ryscene")) ? name : name + QStringLiteral(".ryscene");
	const QString path = insideFolder(m_folder, file);
	QFile f(path);
	if (path.isEmpty() || !f.open(QIODevice::ReadOnly) || f.size() > 32 * 1024 * 1024) {
		return QString();
	}
	const QByteArray data = f.readAll();
	m_assets = QJsonDocument::fromJson(data).object().value(QStringLiteral("assets")).toObject();
	m_images.clear();
	return QString::fromUtf8(data);
}

QString GameRuntime::savePath() const
{
	const QByteArray id = QCryptographicHash::hash(QDir::cleanPath(m_folder).toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
	return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/game-saves/") + QString::fromLatin1(id) + QStringLiteral(".json");
}

void GameRuntime::saveGame(const QString &json)
{
	const QByteArray data = json.toUtf8();
	if (data.size() > 1024 * 1024) {
		emit logged(QStringLiteral("error"), tr("The saved game is larger than 1 MB and was not saved"));
		return;
	}
	const QString path = savePath();
	QDir().mkpath(QFileInfo(path).path());
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		emit logged(QStringLiteral("error"), tr("Could not save the game: %1").arg(f.errorString()));
	}
}

QString GameRuntime::loadGame()
{
	QFile f(savePath());
	if (!f.open(QIODevice::ReadOnly) || f.size() > 1024 * 1024) return QString();
	return QString::fromUtf8(f.readAll());
}

QImage GameRuntime::image(const QString &name)
{
	if (name.isEmpty()) return QImage();
	auto it = m_images.constFind(name);
	if (it != m_images.cend()) return it.value();
	const QString path = insideFolder(m_folder, m_assets.value(QStringLiteral("images")).toObject().value(name).toString());
	QImage img;
	if (!path.isEmpty()) img.load(path);
	m_images.insert(name, img);
	return img;
}

QPointF GameRuntime::toGame(const QRectF &target, QSizeF game, QPointF widget)
{
	const double s = qMin(target.width() / qMax(1.0, game.width()), target.height() / qMax(1.0, game.height()));
	const QPointF origin(target.left() + (target.width() - game.width() * s) / 2, target.top() + (target.height() - game.height() * s) / 2);
	return (widget - origin) / s;
}

QString GameRuntime::keyName(int key, const QString &text)
{
	switch (key) {
	case Qt::Key_Left: return QStringLiteral("ArrowLeft");
	case Qt::Key_Right: return QStringLiteral("ArrowRight");
	case Qt::Key_Up: return QStringLiteral("ArrowUp");
	case Qt::Key_Down: return QStringLiteral("ArrowDown");
	case Qt::Key_Space: return QStringLiteral(" ");
	case Qt::Key_Return:
	case Qt::Key_Enter: return QStringLiteral("Enter");
	case Qt::Key_Escape: return QStringLiteral("Escape");
	case Qt::Key_Shift: return QStringLiteral("Shift");
	case Qt::Key_Control: return QStringLiteral("Control");
	case Qt::Key_Tab: return QStringLiteral("Tab");
	case Qt::Key_Backspace: return QStringLiteral("Backspace");
	default: return text.toLower();
	}
}

void GameRuntime::paint(QPainter &p, const QRectF &target, const QJsonObject &list)
{
	const double W = qMax(1.0, list.value(QStringLiteral("width")).toDouble(960)), H = qMax(1.0, list.value(QStringLiteral("height")).toDouble(540));
	const double s = qMin(target.width() / W, target.height() / H);
	const QRectF view(target.left() + (target.width() - W * s) / 2, target.top() + (target.height() - H * s) / 2, W * s, H * s);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillRect(target, Qt::black);
	p.setClipRect(view);
	p.fillRect(view, cssColor(list.value(QStringLiteral("background")).toString(), QColor(0x20, 0x24, 0x2c)));
	const QJsonObject cam = list.value(QStringLiteral("camera")).toObject();
	const double cx = cam.value(QStringLiteral("x")).toDouble(W / 2), cy = cam.value(QStringLiteral("y")).toDouble(H / 2), zoom = cam.value(QStringLiteral("zoom")).toDouble(1);
	for (const QJsonValue &v : list.value(QStringLiteral("items")).toArray()) {
		const QJsonObject it = v.toObject();
		const QString t = it.value(QStringLiteral("t")).toString();
		p.save();
		p.translate(view.topLeft());
		p.scale(s, s);
		if (!it.value(QStringLiteral("screen")).toBool()) {
			p.translate(W / 2, H / 2);
			p.scale(zoom, zoom);
			p.translate(-cx, -cy);
		}
		p.translate(it.value(QStringLiteral("x")).toDouble(), it.value(QStringLiteral("y")).toDouble());
		p.rotate(it.value(QStringLiteral("rot")).toDouble());
		p.scale(it.value(QStringLiteral("sx")).toDouble(1), it.value(QStringLiteral("sy")).toDouble(1));
		p.setOpacity(qBound(0.0, it.value(QStringLiteral("alpha")).toDouble(1), 1.0));
		const double w = it.value(QStringLiteral("w")).toDouble(32), h = it.value(QStringLiteral("h")).toDouble(32);
		const QColor color = cssColor(it.value(QStringLiteral("color")).toString(), QColor(0x4a, 0x90, 0xe2));
		const QString outline = it.value(QStringLiteral("outline")).toString();
		if (t == QLatin1String("rect")) {
			const QRectF r(-w / 2, -h / 2, w, h);
			const double round = it.value(QStringLiteral("round")).toDouble();
			QPainterPath path;
			round > 0 ? path.addRoundedRect(r, round, round) : path.addRect(r);
			p.fillPath(path, color);
			if (!outline.isEmpty()) p.strokePath(path, QPen(cssColor(outline, Qt::white), 2));
		} else if (t == QLatin1String("circle")) {
			const double r = it.value(QStringLiteral("r")).toDouble(16);
			p.setPen(outline.isEmpty() ? Qt::NoPen : QPen(cssColor(outline, Qt::white), 2));
			p.setBrush(color);
			p.drawEllipse(QPointF(0, 0), r, r);
		} else if (t == QLatin1String("image")) {
			const QImage img = image(it.value(QStringLiteral("image")).toString());
			if (it.value(QStringLiteral("flip")).toBool()) p.scale(-1, 1);
			const QRectF r(-w / 2, -h / 2, w, h);
			if (!img.isNull()) {
				QRectF src(0, 0, img.width(), img.height());
				if (it.contains(QStringLiteral("frame"))) {
					const int cols = qMax(1, it.value(QStringLiteral("cols")).toInt(1)), rows = qMax(1, it.value(QStringLiteral("rows")).toInt(1));
					const int f = it.value(QStringLiteral("frame")).toInt();
					const double fw = double(img.width()) / cols, fh = double(img.height()) / rows;
					src = QRectF((f % cols) * fw, (f / cols % rows) * fh, fw, fh);
				}
				p.drawImage(r, img, src);
			} else {
				p.fillRect(r, it.value(QStringLiteral("color")).toString().isEmpty() ? QColor(0xff, 0x40, 0xa0) : color);
			}
		} else if (t == QLatin1String("text")) {
			QFont f = p.font();
			f.setPixelSize(qMax(1, int(it.value(QStringLiteral("size")).toDouble(24))));
			f.setBold(it.value(QStringLiteral("bold")).toBool());
			p.setFont(f);
			p.setPen(cssColor(it.value(QStringLiteral("color")).toString(), Qt::white));
			const QString align = it.value(QStringLiteral("align")).toString();
			const Qt::Alignment a = align == QLatin1String("left") ? Qt::AlignLeft : align == QLatin1String("right") ? Qt::AlignRight : Qt::AlignHCenter;
			const QRectF r(align == QLatin1String("left") ? 0 : align == QLatin1String("right") ? -4000 : -2000, -f.pixelSize(), 4000, f.pixelSize() * 2);
			p.drawText(r, a | Qt::AlignVCenter, it.value(QStringLiteral("text")).toString());
		}
		p.restore();
	}
	// Lighting: a dark layer with holes cut around each light, then a soft glow of the light's colour.
	const QJsonObject lighting = list.value(QStringLiteral("lighting")).toObject();
	if (!lighting.isEmpty()) {
		const QSize size = view.size().toSize().expandedTo(QSize(1, 1));
		QImage dark(size, QImage::Format_ARGB32_Premultiplied);
		QColor shade = cssColor(lighting.value(QStringLiteral("color")).toString(), Qt::black);
		shade.setAlphaF(qBound(0.0, lighting.value(QStringLiteral("darkness")).toDouble(0.8), 1.0));
		dark.fill(shade);
		QPainter d(&dark);
		d.setRenderHint(QPainter::Antialiasing);
		QList<std::tuple<QPointF, double, QColor>> glows;
		for (const QJsonValue &v : lighting.value(QStringLiteral("lights")).toArray()) {
			const QJsonObject l = v.toObject();
			const double lx = l.value(QStringLiteral("x")).toDouble(), ly = l.value(QStringLiteral("y")).toDouble();
			const bool screen = l.value(QStringLiteral("screen")).toBool();
			const QPointF at = (screen ? QPointF(lx, ly) : QPointF((lx - cx) * zoom + W / 2, (ly - cy) * zoom + H / 2)) * s;
			const double r = l.value(QStringLiteral("r")).toDouble(160) * s * (screen ? 1 : zoom);
			const double strength = qBound(0.0, l.value(QStringLiteral("intensity")).toDouble(1), 1.0);
			QRadialGradient g(at, r);
			g.setColorAt(0, QColor(0, 0, 0, int(255 * strength)));
			g.setColorAt(1, QColor(0, 0, 0, 0));
			d.setCompositionMode(QPainter::CompositionMode_DestinationOut);
			d.fillRect(QRectF(at.x() - r, at.y() - r, r * 2, r * 2), g);
			glows.append({ view.topLeft() + at, r, cssColor(l.value(QStringLiteral("color")).toString(), QColor(0xff, 0xd8, 0x90)) });
		}
		d.end();
		p.drawImage(view.topLeft(), dark);
		p.setCompositionMode(QPainter::CompositionMode_Plus);
		for (const auto &[at, r, color] : glows) {
			QRadialGradient g(at, r);
			QColor c = color;
			c.setAlpha(70);
			g.setColorAt(0, c);
			c.setAlpha(0);
			g.setColorAt(1, c);
			p.fillRect(QRectF(at.x() - r, at.y() - r, r * 2, r * 2), g);
		}
	}
	p.restore();
}
