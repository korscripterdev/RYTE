// Game export: HTML5 page, web app (PWA) folder, itch.io zip.
#include "studio/game/GameExport.h"

#include "core/Zip.h"
#include "studio/game/GameRuntime.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QSaveFile>
#include <QPainter>

namespace GameExport {

namespace {
QString tr(const char *s)
{
	return QCoreApplication::translate("GameExport", s);
}

QByteArray png(const QImage &img)
{
	QByteArray out;
	QBuffer buffer(&out);
	buffer.open(QIODevice::WriteOnly);
	img.save(&buffer, "PNG");
	return out;
}

// A square icon: the picture centred and cropped, or the scene's background colour when there is none.
QImage squareIcon(const QImage &src, int size, const QColor &fallback)
{
	QImage out(size, size, QImage::Format_ARGB32_Premultiplied);
	out.fill(fallback);
	if (!src.isNull()) {
		const int side = qMin(src.width(), src.height());
		QPainter p(&out);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(QRect(0, 0, size, size), src, QRect((src.width() - side) / 2, (src.height() - side) / 2, side, side));
	}
	return out;
}
} // namespace

QByteArray html(const QJsonObject &sceneIn, const QString &folder, QString *error, const QString &head, const QString &bodyEnd)
{
	const QString engine = GameRuntime::engineSource();
	if (engine.isEmpty()) {
		*error = QCoreApplication::translate("GameExport", "The game engine runtime is missing from this build");
		return {};
	}
	// Every asset as a data URL, so the page is one self-contained file.
	QJsonObject scene = sceneIn;
	QJsonObject assets = scene.value(QStringLiteral("assets")).toObject();
	QJsonObject data;
	QMimeDatabase mimes;
	for (const QString &group : { QStringLiteral("images"), QStringLiteral("sounds") }) {
		QJsonObject out;
		const QJsonObject in = assets.value(group).toObject();
		for (auto it = in.begin(); it != in.end(); ++it) {
			const QString rel = it.value().toString();
			if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1String(".."))) continue;
			QFile f(QDir(folder).filePath(rel));
			if (!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024 * 1024) {
				*error = QCoreApplication::translate("GameExport", "Could not read the asset %1").arg(rel);
				return {};
			}
			out.insert(it.key(), QStringLiteral("data:%1;base64,%2").arg(mimes.mimeTypeForFile(f.fileName()).name(), QString::fromLatin1(f.readAll().toBase64())));
		}
		data.insert(group, out);
	}
	const QString title = scene.value(QStringLiteral("name")).toString(QStringLiteral("Game")).toHtmlEscaped();
	QString sceneJson = QString::fromUtf8(QJsonDocument(scene).toJson(QJsonDocument::Compact));
	QString assetJson = QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
	// "</script>" inside JSON strings would end the script element early.
	sceneJson.replace(QStringLiteral("</"), QStringLiteral("<\\/"));
	assetJson.replace(QStringLiteral("</"), QStringLiteral("<\\/"));
	QString safeEngine = engine + GameRuntime::pluginSource(folder);
	safeEngine.replace(QStringLiteral("</script"), QStringLiteral("<\\/script"));
	const QString page = QStringLiteral(R"(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>%1</title>%5
<style>html,body{margin:0;height:100%;background:#000;overflow:hidden}canvas{display:block;width:100vw;height:100vh;touch-action:none}</style></head>
<body><canvas id="game"></canvas>
<script>%2</script>
<script>
(function () {
var SCENE = %3, ASSETS = %4;
var canvas = document.getElementById('game'), ctx = canvas.getContext('2d');
var images = {}, sounds = {}, music = null;
Object.keys(ASSETS.images || {}).forEach(function (k) { var i = new Image(); i.src = ASSETS.images[k]; images[k] = i; });
Object.keys(ASSETS.sounds || {}).forEach(function (k) { sounds[k] = ASSETS.sounds[k]; });
var host = {
  log: function (level, m) { (level === 'error' ? console.error : console.log)(m); },
  playSound: function (n) { if (sounds[n]) { try { new Audio(sounds[n]).play(); } catch (e) {} } },
  playMusic: function (n, loop, vol) { if (music) music.pause(); music = sounds[n] ? new Audio(sounds[n]) : null; if (music) { music.loop = loop; music.volume = vol; music.play().catch(function () {}); } },
  stopMusic: function () { if (music) { music.pause(); music = null; } },
  setMusicVolume: function (v) { if (music) music.volume = v; },
  loadScene: function () { return null; },
  saveGame: function (json) { try { localStorage.setItem('ryte-save:' + document.title, json); } catch (e) {} },
  loadGame: function () { try { return localStorage.getItem('ryte-save:' + document.title) || ''; } catch (e) { return ''; } }
};
var game = new RyteEngine.Game(SCENE, host);
game.start();
function fit() { var r = window.devicePixelRatio || 1; canvas.width = innerWidth * r; canvas.height = innerHeight * r; }
addEventListener('resize', fit); fit();
function view() { var s = Math.min(canvas.width / game.width, canvas.height / game.height); return { s: s, x: (canvas.width - game.width * s) / 2, y: (canvas.height - game.height * s) / 2 }; }
function key(e) { return e.key.length === 1 ? e.key.toLowerCase() : e.key; }
addEventListener('keydown', function (e) { if (!e.repeat) game.input('keydown', key(e), 0, 0); if (e.key.indexOf('Arrow') === 0 || e.key === ' ') e.preventDefault(); });
addEventListener('keyup', function (e) { game.input('keyup', key(e), 0, 0); });
function pointer(type, e) { var v = view(), r = window.devicePixelRatio || 1; game.input(type, '', ((e.clientX * r) - v.x) / v.s, ((e.clientY * r) - v.y) / v.s); }
canvas.addEventListener('pointerdown', function (e) { pointer('mousedown', e); });
canvas.addEventListener('pointermove', function (e) { pointer('mousemove', e); });
addEventListener('pointerup', function (e) { pointer('mouseup', e); });
function draw(list) {
  var v = view(), W = list.width, H = list.height, cam = list.camera;
  ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.fillStyle = '#000'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  ctx.save(); ctx.beginPath(); ctx.rect(v.x, v.y, W * v.s, H * v.s); ctx.clip();
  ctx.fillStyle = list.background; ctx.fillRect(v.x, v.y, W * v.s, H * v.s);
  list.items.forEach(function (it) {
    ctx.save(); ctx.translate(v.x, v.y); ctx.scale(v.s, v.s);
    if (!it.screen) { ctx.translate(W / 2, H / 2); ctx.scale(cam.zoom, cam.zoom); ctx.translate(-cam.x, -cam.y); }
    ctx.translate(it.x, it.y); ctx.rotate(it.rot * Math.PI / 180); ctx.scale(it.sx, it.sy); ctx.globalAlpha = it.alpha;
    if (it.t === 'rect') {
      ctx.fillStyle = it.color; ctx.beginPath();
      if (it.round > 0 && ctx.roundRect) ctx.roundRect(-it.w / 2, -it.h / 2, it.w, it.h, it.round); else ctx.rect(-it.w / 2, -it.h / 2, it.w, it.h);
      ctx.fill(); if (it.outline) { ctx.strokeStyle = it.outline; ctx.lineWidth = 2; ctx.stroke(); }
    } else if (it.t === 'circle') {
      ctx.fillStyle = it.color; ctx.beginPath(); ctx.arc(0, 0, it.r, 0, Math.PI * 2); ctx.fill();
      if (it.outline) { ctx.strokeStyle = it.outline; ctx.lineWidth = 2; ctx.stroke(); }
    } else if (it.t === 'image') {
      var img = images[it.image]; if (it.flip) ctx.scale(-1, 1);
      if (img && img.complete && img.naturalWidth) {
        var sx = 0, sy = 0, sw = img.naturalWidth, sh = img.naturalHeight;
        if (it.frame !== undefined) { sw = img.naturalWidth / it.cols; sh = img.naturalHeight / it.rows; sx = (it.frame % it.cols) * sw; sy = Math.floor(it.frame / it.cols) % it.rows * sh; }
        ctx.drawImage(img, sx, sy, sw, sh, -it.w / 2, -it.h / 2, it.w, it.h);
      } else { ctx.fillStyle = it.color || '#ff40a0'; ctx.fillRect(-it.w / 2, -it.h / 2, it.w, it.h); }
    } else if (it.t === 'text') {
      ctx.fillStyle = it.color; ctx.font = (it.bold ? 'bold ' : '') + it.size + 'px sans-serif'; ctx.textAlign = it.align; ctx.textBaseline = 'middle'; ctx.fillText(it.text, 0, 0);
    }
    ctx.restore();
  });
  var L = list.lighting;
  if (L) {
    shade = shade || document.createElement('canvas');
    var sw = Math.max(1, Math.round(W * v.s)), sh = Math.max(1, Math.round(H * v.s));
    if (shade.width !== sw || shade.height !== sh) { shade.width = sw; shade.height = sh; }
    var d = shade.getContext('2d'), glows = [];
    d.globalCompositeOperation = 'source-over'; d.clearRect(0, 0, sw, sh);
    d.globalAlpha = L.darkness; d.fillStyle = L.color; d.fillRect(0, 0, sw, sh); d.globalAlpha = 1;
    d.globalCompositeOperation = 'destination-out';
    L.lights.forEach(function (l) {
      var x = (l.screen ? l.x : (l.x - cam.x) * cam.zoom + W / 2) * v.s, y = (l.screen ? l.y : (l.y - cam.y) * cam.zoom + H / 2) * v.s, r = l.r * v.s * (l.screen ? 1 : cam.zoom);
      var g = d.createRadialGradient(x, y, 0, x, y, r); g.addColorStop(0, 'rgba(0,0,0,' + l.intensity + ')'); g.addColorStop(1, 'rgba(0,0,0,0)');
      d.fillStyle = g; d.fillRect(x - r, y - r, r * 2, r * 2); glows.push([x, y, r, l.color]);
    });
    ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.drawImage(shade, v.x, v.y);
    ctx.globalCompositeOperation = 'lighter'; ctx.globalAlpha = 0.27;
    glows.forEach(function (q) { var g = ctx.createRadialGradient(v.x + q[0], v.y + q[1], 0, v.x + q[0], v.y + q[1], q[2]); g.addColorStop(0, q[3]); g.addColorStop(1, 'rgba(0,0,0,0)'); ctx.fillStyle = g; ctx.fillRect(v.x + q[0] - q[2], v.y + q[1] - q[2], q[2] * 2, q[2] * 2); });
    ctx.globalCompositeOperation = 'source-over'; ctx.globalAlpha = 1;
  }
  ctx.restore();
}
var shade = null;
var last = performance.now();
function frame(now) { game.update(Math.min(0.1, (now - last) / 1000)); last = now; draw(game.render()); requestAnimationFrame(frame); }
requestAnimationFrame(frame);
})();
</script>%6</body></html>
)")
							 .arg(title, safeEngine, sceneJson, assetJson, head, bodyEnd);
	return page.toUtf8();
}

QList<File> webApp(const QJsonObject &scene, const QString &folder, const QImage &icon, QString *error)
{
	const QString name = scene.value(QStringLiteral("name")).toString(QStringLiteral("Game"));
	const QString background = scene.value(QStringLiteral("background")).toString(QStringLiteral("#000000"));
	const QString head = QStringLiteral("<link rel=\"manifest\" href=\"manifest.webmanifest\"><link rel=\"icon\" href=\"icon-192.png\">"
										"<link rel=\"apple-touch-icon\" href=\"icon-192.png\"><meta name=\"theme-color\" content=\"%1\">")
							 .arg(background.toHtmlEscaped());
	const QString body = QStringLiteral("<script>if ('serviceWorker' in navigator && location.protocol !== 'file:') navigator.serviceWorker.register('sw.js');</script>");
	const QByteArray page = html(scene, folder, error, head, body);
	if (page.isEmpty()) return {};
	const bool wide = scene.value(QStringLiteral("width")).toDouble(960) >= scene.value(QStringLiteral("height")).toDouble(540);
	const QJsonObject manifest { { "name", name }, { "short_name", name.left(12) }, { "start_url", "." }, { "scope", "." }, { "display", "fullscreen" },
		{ "orientation", wide ? "landscape" : "portrait" }, { "background_color", background }, { "theme_color", background },
		{ "icons", QJsonArray { QJsonObject { { "src", "icon-192.png" }, { "sizes", "192x192" }, { "type", "image/png" } },
					   QJsonObject { { "src", "icon-512.png" }, { "sizes", "512x512" }, { "type", "image/png" } } } } };
	// The cache name changes with the page, so a new export replaces the old copy on players' devices.
	const QString version = QString::fromLatin1(QCryptographicHash::hash(page, QCryptographicHash::Sha256).toHex().left(12));
	const QString worker = QStringLiteral(R"(const CACHE = 'ryte-game-%1';
const FILES = ['./', 'index.html', 'manifest.webmanifest', 'icon-192.png', 'icon-512.png'];
self.addEventListener('install', e => e.waitUntil(caches.open(CACHE).then(c => c.addAll(FILES)).then(() => self.skipWaiting())));
self.addEventListener('activate', e => e.waitUntil(caches.keys().then(keys => Promise.all(keys.filter(k => k !== CACHE).map(k => caches.delete(k)))).then(() => self.clients.claim())));
self.addEventListener('fetch', e => e.respondWith(caches.match(e.request).then(r => r || fetch(e.request))));
)")
								 .arg(version);
	const QColor fill(background);
	return { { QStringLiteral("index.html"), page }, { QStringLiteral("manifest.webmanifest"), QJsonDocument(manifest).toJson() },
		{ QStringLiteral("sw.js"), worker.toUtf8() }, { QStringLiteral("icon-192.png"), png(squareIcon(icon, 192, fill.isValid() ? fill : Qt::black)) },
		{ QStringLiteral("icon-512.png"), png(squareIcon(icon, 512, fill.isValid() ? fill : Qt::black)) } };
}

QByteArray itchZip(const QJsonObject &scene, const QString &folder, QString *error)
{
	const QByteArray page = html(scene, folder, error);
	if (page.isEmpty()) return {};
	Zip::Writer zip;
	zip.add(QStringLiteral("index.html"), page);
	return zip.finish();
}

QStringList check(const QJsonObject &scene, const QString &folder)
{
	QStringList out;
	if (scene.value(QStringLiteral("entities")).toArray().isEmpty()) out << tr("The scene has no objects");
	const QJsonObject assets = scene.value(QStringLiteral("assets")).toObject();
	for (const QString &group : { QStringLiteral("images"), QStringLiteral("sounds") }) {
		const QJsonObject list = assets.value(group).toObject();
		for (auto it = list.begin(); it != list.end(); ++it) {
			const QString rel = it.value().toString();
			if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1String(".."))) {
				out << tr("%1: the file must be in the scene's folder (%2)").arg(it.key(), rel);
				continue;
			}
			const QFileInfo f(QDir(folder).filePath(rel));
			if (!f.isFile()) out << tr("%1: %2 is missing").arg(it.key(), rel);
			else if (f.size() > 64 * 1024 * 1024) out << tr("%1: %2 is larger than 64 MB").arg(it.key(), rel);
		}
	}
	return out;
}

QString desktop(const QJsonObject &scene, const QString &folder, const QString &player, const QString &target, QString *error)
{
	const QString name = scene.value(QStringLiteral("name")).toString(QStringLiteral("Game")).remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]"))).trimmed();
	const QString program = name.isEmpty() ? QStringLiteral("Game") : name;
	const bool bundle = target.endsWith(QLatin1String(".app"));
	const QDir root(target);
	const QString exe = bundle ? root.filePath(QStringLiteral("Contents/MacOS/") + program)
							   : root.filePath(program + (player.endsWith(QLatin1String(".exe")) ? QStringLiteral(".exe") : QString()));
	const QDir game(bundle ? root.filePath(QStringLiteral("Contents/Resources/game")) : root.filePath(QStringLiteral("game")));
	const auto fail = [error](const QString &message) {
		*error = message;
		return QString();
	};
	if (!QFileInfo(player).isFile()) return fail(QCoreApplication::translate("GameExport", "The game player (ryte-player) is missing from this RYTE"));
	if (!QDir().mkpath(QFileInfo(exe).absolutePath()) || !QDir().mkpath(game.path())) return fail(QCoreApplication::translate("GameExport", "Could not create %1").arg(QDir::toNativeSeparators(target)));
	QFile::remove(exe);
	if (!QFile::copy(player, exe)) return fail(QCoreApplication::translate("GameExport", "Could not copy the player to %1").arg(QDir::toNativeSeparators(exe)));
	QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
	const auto write = [](const QString &path, const QByteArray &data) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QSaveFile f(path);
		return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
	};
	if (!write(game.filePath(QStringLiteral("main.ryscene")), QJsonDocument(scene).toJson())) return fail(QCoreApplication::translate("GameExport", "Could not write the scene"));
	// The folder's other scenes ("change scene" loads them by name) and the assets of all of them.
	QList<QJsonObject> scenes { scene };
	for (const QFileInfo &other : QDir(folder).entryInfoList({ QStringLiteral("*.ryscene") }, QDir::Files)) {
		QFile f(other.absoluteFilePath());
		if (other.size() > 32 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) continue;
		const QByteArray data = f.readAll();
		if (!write(game.filePath(other.fileName()), data)) return fail(QCoreApplication::translate("GameExport", "Could not write %1").arg(other.fileName()));
		scenes << QJsonDocument::fromJson(data).object();
	}
	for (const QJsonObject &s : scenes) {
		const QJsonObject assets = s.value(QStringLiteral("assets")).toObject();
		for (const char *group : { "images", "sounds" }) {
			const QJsonObject list = assets.value(QLatin1String(group)).toObject();
			for (auto it = list.begin(); it != list.end(); ++it) {
				const QString rel = it.value().toString();
				if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1String(".."))) continue; // check() reports these
				const QString from = QDir(folder).filePath(rel), to = game.filePath(rel);
				if (!QFileInfo(from).isFile() || QFileInfo::exists(to)) continue;
				QDir().mkpath(QFileInfo(to).absolutePath());
				if (!QFile::copy(from, to)) return fail(QCoreApplication::translate("GameExport", "Could not copy %1").arg(rel));
			}
		}
	}
	for (const QString &plugin : GameRuntime::pluginFiles(folder)) { // behaviour plugins, read again by the player
		const QString to = game.filePath(QStringLiteral("plugins/") + QFileInfo(plugin).fileName());
		QDir().mkpath(QFileInfo(to).absolutePath());
		QFile::remove(to);
		if (!QFile::copy(plugin, to)) return fail(QCoreApplication::translate("GameExport", "Could not copy %1").arg(QFileInfo(plugin).fileName()));
	}
	if (bundle) {
		const QString id = QStringLiteral("game.ryte.") + program.toLower().remove(QRegularExpression(QStringLiteral("[^a-z0-9]")));
		const QString plist = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
											 "<plist version=\"1.0\"><dict>\n<key>CFBundleExecutable</key><string>%1</string>\n<key>CFBundleName</key><string>%1</string>\n"
											 "<key>CFBundleIdentifier</key><string>%2</string>\n<key>CFBundlePackageType</key><string>APPL</string>\n"
											 "<key>CFBundleShortVersionString</key><string>1.0</string>\n<key>NSHighResolutionCapable</key><true/>\n</dict></plist>\n")
								  .arg(program.toHtmlEscaped(), id);
		if (!write(root.filePath(QStringLiteral("Contents/Info.plist")), plist.toUtf8())) return fail(QCoreApplication::translate("GameExport", "Could not write Info.plist"));
	}
	return exe;
}

} // namespace GameExport
