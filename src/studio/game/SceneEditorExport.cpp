// Game scene editor › HTML5 export (one page with the engine and every asset).
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QMimeDatabase>

#include <cmath>

using namespace SceneParts;

QByteArray SceneEditor::exportHtml(const QJsonObject &sceneIn, const QString &folder, QString *error)
{
	const QString engine = GameRuntime::engineSource();
	if (engine.isEmpty()) {
		*error = tr("The game engine runtime is missing from this build");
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
				*error = tr("Could not read the asset %1").arg(rel);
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
	QString safeEngine = engine;
	safeEngine.replace(QStringLiteral("</script"), QStringLiteral("<\\/script"));
	const QString page = QStringLiteral(R"(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>%1</title>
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
  ctx.restore();
}
var last = performance.now();
function frame(now) { game.update(Math.min(0.1, (now - last) / 1000)); last = now; draw(game.render()); requestAnimationFrame(frame); }
requestAnimationFrame(frame);
})();
</script></body></html>
)")
							 .arg(title, safeEngine, sceneJson, assetJson);
	return page.toUtf8();
}

void SceneEditor::exportGame()
{
	const QString path = EditorKit::saveFileName(this, tr("Export HTML5 Game"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".html"), tr("Web page (*.html)"));
	if (path.isEmpty()) return;
	QString error;
	const QByteArray html = exportHtml(m_scene, QFileInfo(m_path).absolutePath(), &error);
	if (html.isEmpty()) {
		EditorKit::showError(this, tr("Export"), error);
		return;
	}
	if (EditorKit::writeFile(this, path, html)) {
		m_status->setText(tr("Exported %1: open it in any browser").arg(QDir::toNativeSeparators(path)));
	}
}
