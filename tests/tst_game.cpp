// Dev Studio's game engine: the JavaScript runtime run by GameRuntime (physics, behaviours,
// no-code events, scripts, the display list).
#include "core/Zip.h"
#include "studio/game/GameExport.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/TileMap.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QPainter>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

QJsonObject entity(const QString &name, double x, double y, const QJsonObject &components, const QStringList &tags = {})
{
	return QJsonObject { { "name", name }, { "x", x }, { "y", y }, { "components", components }, { "tags", QJsonArray::fromStringList(tags) } };
}

QJsonObject find(const QJsonObject &snapshot, const QString &name)
{
	for (const QJsonValue &v : snapshot.value(QStringLiteral("entities")).toArray()) {
		if (v.toObject().value(QStringLiteral("name")).toString() == name) return v.toObject();
	}
	return {};
}

} // namespace

class TestGame : public QObject
{
	Q_OBJECT

private slots:
	void physicsAndBehaviours()
	{
		const QJsonObject box { { "type", "box" }, { "width", 32 }, { "height", 32 } };
		QJsonArray entities;
		entities << entity(QStringLiteral("Player"), 100, 100,
						QJsonObject { { "shape", QJsonObject { { "type", "rect" }, { "width", 32 }, { "height", 32 } } }, { "body", QJsonObject { { "type", "dynamic" } } },
							{ "collider", box }, { "behaviors", QJsonArray { QJsonObject { { "type", "platformer" }, { "speed", 200 }, { "jump", 400 } } } } },
						{ QStringLiteral("player") });
		entities << entity(QStringLiteral("Ground"), 480, 500,
			QJsonObject { { "body", QJsonObject { { "type", "static" } } }, { "collider", QJsonObject { { "type", "box" }, { "width", 960 }, { "height", 40 } } },
				{ "shape", QJsonObject { { "type", "rect" }, { "width", 960 }, { "height", 40 }, { "color", "#30c060" } } } });
		entities << entity(QStringLiteral("Coin"), 300, 464,
			QJsonObject { { "collider", QJsonObject { { "type", "circle" }, { "radius", 10 }, { "trigger", true } } },
				{ "behaviors", QJsonArray { QJsonObject { { "type", "collectible" }, { "amount", 5 } } } } });
		entities << entity(QStringLiteral("Clock"), 0, 0,
			QJsonObject { { "events", QJsonArray { QJsonObject { { "when", "every:0.5" }, { "do", QJsonArray { QJsonObject { { "action", "addVar" }, { "name", "ticks" } } } } } } },
				{ "script", "function onUpdate(self, game, dt) { game.vars.frames = (game.vars.frames || 0) + 1; }" },
				{ "text", QJsonObject { { "text", "Score {score}" } } } });
		const QJsonObject scene { { "width", 960 }, { "height", 540 }, { "gravity", QJsonArray { 0, 980 } }, { "variables", QJsonObject { { "score", 0 }, { "ticks", 0 } } },
			{ "entities", entities } };
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(scene).toJson(), QString(), &error), qPrintable(error));
		game.start();
		// Two seconds: the player falls and lands on the ground (top at 480, so its centre at 464).
		for (int i = 0; i < 120; ++i) game.step(1.0 / 60);
		QJsonObject snap = game.snapshot();
		const QJsonObject player = find(snap, QStringLiteral("Player"));
		QVERIFY2(std::fabs(player.value(QStringLiteral("y")).toDouble() - 464) < 2, qPrintable(QString::number(player.value(QStringLiteral("y")).toDouble())));
		QVERIFY(player.value(QStringLiteral("grounded")).toBool());
		const QJsonObject vars = snap.value(QStringLiteral("vars")).toObject();
		QVERIFY(vars.value(QStringLiteral("ticks")).toInt() >= 3);
		QCOMPARE(vars.value(QStringLiteral("frames")).toInt(), 120);
		// Holding → walks right into the coin, which adds 5 and disappears.
		game.input(QStringLiteral("keydown"), QStringLiteral("ArrowRight"), 0, 0);
		for (int i = 0; i < 90; ++i) game.step(1.0 / 60);
		snap = game.snapshot();
		QCOMPARE(snap.value(QStringLiteral("vars")).toObject().value(QStringLiteral("score")).toInt(), 5);
		QVERIFY(find(snap, QStringLiteral("Coin")).isEmpty());
		QVERIFY(find(snap, QStringLiteral("Player")).value(QStringLiteral("x")).toDouble() > 300);
		// Jump.
		game.input(QStringLiteral("keyup"), QStringLiteral("ArrowRight"), 0, 0);
		game.input(QStringLiteral("keydown"), QStringLiteral(" "), 0, 0);
		game.step(1.0 / 60);
		game.step(1.0 / 60);
		QVERIFY(find(game.snapshot(), QStringLiteral("Player")).value(QStringLiteral("vy")).toDouble() < -300);
		// The display list: shapes and the formatted text.
		const QJsonObject list = game.displayList();
		bool sawText = false;
		for (const QJsonValue &v : list.value(QStringLiteral("items")).toArray()) {
			if (v.toObject().value(QStringLiteral("t")).toString() == QLatin1String("text")) {
				QCOMPARE(v.toObject().value(QStringLiteral("text")).toString(), QStringLiteral("Score 5"));
				sawText = true;
			}
		}
		QVERIFY(sawText);
		QVERIFY(list.value(QStringLiteral("errors")).toArray().isEmpty());
		QImage img(480, 270, QImage::Format_ARGB32);
		QPainter p(&img);
		game.paint(p, QRectF(0, 0, 480, 270), list);
		p.end();
		QVERIFY(img.pixelColor(240, 250) == QColor(0x30, 0xc0, 0x60)); // the ground is drawn
	}

	void spriteClips()
	{
		const auto frameOf = [](GameRuntime &game) {
			for (const QJsonValue &v : game.displayList().value(QStringLiteral("items")).toArray()) {
				if (v.toObject().value(QStringLiteral("t")).toString() == QLatin1String("image")) return v.toObject().value(QStringLiteral("frame")).toInt(-1);
			}
			return -1;
		};
		const QJsonObject frames { { "cols", 4 }, { "rows", 2 }, { "fps", 8 }, { "clips", "idle 0-1, run 4-7@10, jump 2-3 once" }, { "play", "idle" } };
		QJsonArray entities;
		entities << entity(QStringLiteral("Hero"), 100, 100,
			QJsonObject { { "sprite", QJsonObject { { "width", 32 }, { "height", 32 }, { "frames", frames } } },
				{ "events", QJsonArray { QJsonObject { { "when", "keydown:ArrowRight" }, { "do", QJsonArray { QJsonObject { { "action", "playAnim" }, { "name", "run" } } } } },
					QJsonObject { { "when", "key:ArrowUp" }, { "do", QJsonArray { QJsonObject { { "action", "playAnim" }, { "name", "jump" } } } } } } } });
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(QJsonObject { { "width", 320 }, { "height", 240 }, { "entities", entities } }).toJson(), QString(), &error), qPrintable(error));
		game.start();
		QSet<int> seen;
		for (int i = 0; i < 40; ++i) {
			game.step(1.0 / 60);
			seen << frameOf(game);
		}
		QCOMPARE(seen, (QSet<int> { 0, 1 })); // idle loops over 0-1 only
		// Held → "run" (4-7 at 10 fps); held every frame, it keeps playing instead of restarting.
		game.input(QStringLiteral("keydown"), QStringLiteral("ArrowRight"), 0, 0);
		seen.clear();
		for (int i = 0; i < 60; ++i) {
			game.step(1.0 / 60);
			seen << frameOf(game);
		}
		QCOMPARE(seen, (QSet<int> { 4, 5, 6, 7 }));
		game.input(QStringLiteral("keyup"), QStringLiteral("ArrowRight"), 0, 0);
		// "jump … once" stops on its last frame.
		game.input(QStringLiteral("keydown"), QStringLiteral("ArrowUp"), 0, 0);
		for (int i = 0; i < 60; ++i) game.step(1.0 / 60);
		QCOMPARE(frameOf(game), 3);
		QVERIFY(game.displayList().value(QStringLiteral("errors")).toArray().isEmpty());
	}

	void tilemapParticlesMusic()
	{
		QJsonArray entities;
		// A floor of solid tiles: row 2 of "........|........|########" with 32 px tiles from (0, 0), so its top is y = 64.
		entities << entity(QStringLiteral("Level"), 0, 0,
			QJsonObject { { "tilemap", QJsonObject { { "map", "........|........|########" }, { "tileSize", 32 }, { "colors", "#:#336699" }, { "solid", "#" } } } }, { QStringLiteral("ground") });
		entities << entity(QStringLiteral("Ball"), 100, 0,
			QJsonObject { { "shape", QJsonObject { { "type", "rect" }, { "width", 16 }, { "height", 16 } } }, { "body", QJsonObject { { "type", "dynamic" } } },
				{ "collider", QJsonObject { { "type", "box" }, { "width", 16 }, { "height", 16 } } },
				{ "events", QJsonArray { QJsonObject { { "when", "collide:ground" }, { "do", QJsonArray { QJsonObject { { "action", "setVar" }, { "name", "landed" }, { "value", "1" } } } } } } } });
		entities << entity(QStringLiteral("Fire"), 50, 50,
			QJsonObject { { "particles", QJsonObject { { "rate", 30 }, { "life", 0.5 }, { "speed", 50 }, { "color", "#ff0000" } } },
				{ "events", QJsonArray { QJsonObject { { "when", "start" }, { "do", QJsonArray {
					QJsonObject { { "action", "burst" }, { "count", "10" } }, QJsonObject { { "action", "playMusic" }, { "sound", "missing" } },
					QJsonObject { { "action", "setMusicVolume" }, { "volume", "0.3" } }, QJsonObject { { "action", "stopMusic" } } } } } } } });
		const QJsonObject scene { { "width", 320 }, { "height", 240 }, { "gravity", QJsonArray { 0, 980 } }, { "entities", entities } };
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(scene).toJson(), QString(), &error), qPrintable(error));
		game.start();
		game.step(1.0 / 60);
		int particles = 0, tiles = 0;
		for (const QJsonValue &v : game.displayList().value(QStringLiteral("items")).toArray()) {
			const QJsonObject o = v.toObject();
			particles += o.value(QStringLiteral("color")).toString() == QLatin1String("#ff0000");
			tiles += o.value(QStringLiteral("color")).toString() == QLatin1String("#336699");
		}
		QCOMPARE(tiles, 8);
		QVERIFY2(particles >= 10 && particles <= 11, qPrintable(QString::number(particles))); // the burst (+ maybe one from the rate)
		for (int i = 0; i < 120; ++i) game.step(1.0 / 60);
		const QJsonObject snap = game.snapshot();
		// The ball rests on the tiles (top 64, so its centre at 56) and the touch reached the tilemap's tag.
		const double y = find(snap, QStringLiteral("Ball")).value(QStringLiteral("y")).toDouble();
		QVERIFY2(std::fabs(y - 56) < 2, qPrintable(QString::number(y)));
		QVERIFY(find(snap, QStringLiteral("Ball")).value(QStringLiteral("grounded")).toBool());
		QCOMPARE(snap.value(QStringLiteral("vars")).toObject().value(QStringLiteral("landed")).toInt(), 1);
		// Old particles are gone after their life; the rate keeps about 30 × 0.5 alive.
		particles = 0;
		for (const QJsonValue &v : game.displayList().value(QStringLiteral("items")).toArray()) {
			particles += v.toObject().value(QStringLiteral("color")).toString() == QLatin1String("#ff0000");
		}
		QVERIFY2(particles >= 12 && particles <= 17, qPrintable(QString::number(particles)));
		QVERIFY(game.displayList().value(QStringLiteral("errors")).toArray().isEmpty()); // music actions are known
	}

	void tweens()
	{
		QJsonArray entities;
		entities << entity(QStringLiteral("Box"), 0, 0,
			QJsonObject { { "shape", QJsonObject { { "type", "rect" } } },
				{ "events", QJsonArray { QJsonObject { { "when", "start" }, { "do", QJsonArray {
					QJsonObject { { "action", "tween" }, { "property", "x" }, { "to", "100" }, { "seconds", "1" }, { "ease", "linear" } },
					QJsonObject { { "action", "tween" }, { "property", "y" }, { "to", "50" }, { "relative", true }, { "seconds", "0.5" }, { "ease", "easeOut" } },
					QJsonObject { { "action", "tween" }, { "property", "alpha" }, { "to", "0" }, { "seconds", "1" } },
					QJsonObject { { "action", "tween" }, { "property", "name" }, { "to", "1" } } } } } } } });
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(QJsonObject { { "width", 320 }, { "height", 240 }, { "entities", entities } }).toJson(), QString(), &error), qPrintable(error));
		game.start();
		for (int i = 0; i < 30; ++i) game.step(1.0 / 60);
		QJsonObject box = find(game.snapshot(), QStringLiteral("Box"));
		QVERIFY(std::fabs(box.value(QStringLiteral("x")).toDouble() - 50) < 2); // halfway, linear
		QVERIFY(std::fabs(box.value(QStringLiteral("y")).toDouble() - 50) < 0.01); // 0.5 s: done
		for (int i = 0; i < 40; ++i) game.step(1.0 / 60);
		box = find(game.snapshot(), QStringLiteral("Box"));
		QCOMPARE(box.value(QStringLiteral("x")).toDouble(), 100.0);
		double alpha = -1;
		for (const QJsonValue &v : game.displayList().value(QStringLiteral("items")).toArray()) alpha = v.toObject().value(QStringLiteral("alpha")).toDouble();
		QCOMPARE(alpha, 0.0);
		// A value that cannot be animated is an error, not a crash.
		QVERIFY(game.displayList().value(QStringLiteral("errors")).toArray().first().toString().contains(QStringLiteral("name")));
	}

	void eventsSpawnAndErrors()
	{
		QJsonArray entities;
		entities << entity(QStringLiteral("Gun"), 100, 100,
			QJsonObject { { "events", QJsonArray { QJsonObject { { "when", "key:f" }, { "if", "ammo > 0" },
									   { "do", QJsonArray { QJsonObject { { "action", "spawn" }, { "template", "bullet" }, { "vx", 300 } },
												   QJsonObject { { "action", "addVar" }, { "name", "ammo" }, { "value", "-1" } } } } } } } });
		entities << entity(QStringLiteral("Broken"), 0, 0, QJsonObject { { "script", "function onUpdate(self) { thisDoesNotExist(); }" } });
		const QJsonObject bullet { { "name", "Bullet" }, { "components", QJsonObject { { "body", QJsonObject { { "type", "kinematic" } } } } } };
		const QJsonObject scene { { "variables", QJsonObject { { "ammo", 2 } } }, { "templates", QJsonObject { { "bullet", bullet } } }, { "entities", entities } };
		GameRuntime game;
		QString error;
		QVERIFY(game.load(QJsonDocument(scene).toJson(), QString(), &error));
		game.start();
		for (int shot = 0; shot < 3; ++shot) {
			game.input(QStringLiteral("keydown"), QStringLiteral("f"), 0, 0);
			game.step(0.1);
			game.input(QStringLiteral("keyup"), QStringLiteral("f"), 0, 0);
			game.step(0.1);
		}
		const QJsonObject snap = game.snapshot();
		QCOMPARE(snap.value(QStringLiteral("vars")).toObject().value(QStringLiteral("ammo")).toInt(), 0);
		int bullets = 0;
		for (const QJsonValue &v : snap.value(QStringLiteral("entities")).toArray()) {
			if (v.toObject().value(QStringLiteral("name")).toString() == QLatin1String("Bullet")) {
				++bullets;
				QVERIFY(v.toObject().value(QStringLiteral("x")).toDouble() > 100); // flying right
			}
		}
		QCOMPARE(bullets, 2);
		// A broken script is reported, and the game keeps running.
		QVERIFY(!game.errors().isEmpty());
		QVERIFY(game.errors().first().contains(QLatin1String("Broken")));
	}

	void functionsShakeSpeedAndSaves()
	{
		QStandardPaths::setTestModeEnabled(true);
		QTemporaryDir folder;
		const auto act = [](const QString &action, const QJsonObject &more = {}) {
			QJsonObject o = more;
			o.insert(QStringLiteral("action"), action);
			return o;
		};
		QJsonArray entities;
		entities << entity(QStringLiteral("Coin"), 0, 0, {}, { QStringLiteral("coin") }) << entity(QStringLiteral("Coin2"), 0, 0, {}, { QStringLiteral("coin") });
		entities << entity(QStringLiteral("Logic"), 0, 0, QJsonObject { { "events", QJsonArray {
			QJsonObject { { "when", "start" }, { "do", QJsonArray {
				act(QStringLiteral("setVar"), { { "name", "d" }, { "value", "distance(0, 0, 3, 4) + max(1, 2) + abs(-1) + count(\"coin\")" } }),
				act(QStringLiteral("setVar"), { { "name", "r" }, { "value", "randint(1, 6)" } }),
				act(QStringLiteral("setVar"), { { "name", "bad" }, { "value", "system(1)" } }),
				act(QStringLiteral("shake"), { { "strength", "10" }, { "seconds", "0.5" } }),
				act(QStringLiteral("setTimeScale"), { { "value", "0.5" } }) } } },
			QJsonObject { { "when", "key:s" }, { "do", QJsonArray { act(QStringLiteral("setVar"), { { "name", "d" }, { "value", "99" } }), act(QStringLiteral("save")) } } },
			QJsonObject { { "when", "key:l" }, { "do", QJsonArray { act(QStringLiteral("load")) } } } } } });
		const QByteArray scene = QJsonDocument(QJsonObject { { "variables", QJsonObject { { "d", 0 } } }, { "entities", entities } }).toJson();
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(scene, folder.path(), &error), qPrintable(error));
		QFile::remove(game.savePath());
		game.start();
		game.step(0.1);
		QJsonObject vars = game.snapshot().value(QStringLiteral("vars")).toObject();
		QCOMPARE(vars.value(QStringLiteral("d")).toDouble(), 10.0); // 5 + 2 + 1 + 2 coins
		const double r = vars.value(QStringLiteral("r")).toDouble();
		QVERIFY(r >= 1 && r <= 6 && r == std::floor(r));
		QVERIFY(game.errors().join(QLatin1Char(' ')).contains(QLatin1String("system"))); // only listed functions
		// Slow motion: 0.1 s of real time is 0.05 s of game time.
		QVERIFY(std::fabs(game.snapshot().value(QStringLiteral("time")).toDouble() - 0.05) < 1e-9);
		// The camera shakes, then settles back on real time.
		const QJsonObject cam = game.displayList().value(QStringLiteral("camera")).toObject();
		QVERIFY(cam.value(QStringLiteral("x")).toDouble() != 480 || cam.value(QStringLiteral("y")).toDouble() != 270);
		for (int i = 0; i < 6; ++i) game.step(0.1);
		const QJsonObject settled = game.displayList().value(QStringLiteral("camera")).toObject();
		QCOMPARE(settled.value(QStringLiteral("x")).toDouble(), 480.0);
		QCOMPARE(settled.value(QStringLiteral("y")).toDouble(), 270.0);
		// Save, change, load: the saved value comes back, also in a fresh run.
		game.input(QStringLiteral("keydown"), QStringLiteral("s"), 0, 0);
		game.step(0.1);
		QVERIFY(QFile::exists(game.savePath()));
		GameRuntime again;
		QVERIFY(again.load(scene, folder.path(), &error));
		again.start();
		again.step(0.1);
		again.input(QStringLiteral("keydown"), QStringLiteral("l"), 0, 0);
		again.step(0.1);
		QCOMPARE(again.snapshot().value(QStringLiteral("vars")).toObject().value(QStringLiteral("d")).toDouble(), 99.0);
		QFile::remove(game.savePath());
	}

	void tilePainting()
	{
		using namespace TileMap;
		QCOMPARE(paint(QStringLiteral("##"), 3, 1, QLatin1Char('=')), QStringLiteral("##|...="));
		QCOMPARE(paint(QStringLiteral("##\n.="), 1, 1, QLatin1Char('.')), QStringLiteral("##")); // erasing trims, the separator stays
		QCOMPARE(paint(QStringLiteral("##"), -1, 0, QLatin1Char('=')), QStringLiteral("##"));	 // left of the corner
		// Fill stays inside the map and only spreads through the same tile.
		QCOMPARE(fill(QStringLiteral("#..#|#..#|####"), 1, 0, QLatin1Char('=')), QStringLiteral("#==#|#==#|####"));
		QCOMPARE(fill(QStringLiteral("#..#|####"), 0, 0, QLatin1Char('.')), QString()); // every # is joined
		QCOMPARE(fill(QStringLiteral("#.=|###"), 2, 0, QLatin1Char('.')), QStringLiteral("#|###"));
		QCOMPARE(fill(QStringLiteral("##"), 5, 0, QLatin1Char('=')), QStringLiteral("##...=")); // outside: one cell
		QCOMPARE(setPair(QStringLiteral("#:1 =:2"), QLatin1Char('='), QStringLiteral("7")), QStringLiteral("#:1 =:7"));
		QCOMPARE(setPair(QStringLiteral("#:1"), QLatin1Char('+'), QStringLiteral("3")), QStringLiteral("#:1 +:3"));
		QCOMPARE(setPair(QStringLiteral("#:1 +:3"), QLatin1Char('#'), QString()), QStringLiteral("+:3"));
		QCOMPARE(freeChar(QStringLiteral("#="), QStringLiteral("+:#fff"), QString()), QLatin1Char('*'));

		// The engine draws tileset tiles as frames of the picture and colour tiles as boxes; both collide when solid.
		const QJsonObject tm { { "map", "#+" }, { "tileSize", 16 }, { "colors", "+:#123456" }, { "solid", "#" }, { "tileset", "tiles" },
			{ "tilesetColumns", 4 }, { "tilesetRows", 2 }, { "tiles", "#:6" } };
		const QJsonObject scene { { "width", 100 }, { "height", 100 }, { "entities", QJsonArray { QJsonObject { { "id", "t" }, { "x", 0 }, { "y", 0 }, { "components", QJsonObject { { "tilemap", tm } } } } } } };
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(scene).toJson(), QString(), &error), qPrintable(error));
		game.step(1.0 / 60);
		QJsonObject image, box;
		for (const QJsonValue &v : game.displayList().value(QStringLiteral("items")).toArray()) {
			(v.toObject().value(QStringLiteral("t")).toString() == QLatin1String("image") ? image : box) = v.toObject();
		}
		QCOMPARE(image.value(QStringLiteral("frame")).toInt(), 6);
		QCOMPARE(image.value(QStringLiteral("cols")).toInt(), 4);
		QCOMPARE(image.value(QStringLiteral("rows")).toInt(), 2);
		QCOMPARE(image.value(QStringLiteral("x")).toDouble(), 8.0);
		QCOMPARE(box.value(QStringLiteral("color")).toString(), QStringLiteral("#123456"));
		QCOMPARE(box.value(QStringLiteral("x")).toDouble(), 24.0);
	}

	void animator()
	{
		// idle → run when go is set; run → hit when hurt; hit (played once) → idle when it ends.
		const QJsonObject frames { { "cols", 4 }, { "rows", 2 }, { "fps", 8 }, { "clips", "idle 0-1, run 2-3, hit 4-5 once" }, { "play", "idle" } };
		const QJsonObject animator { { "transitions", QJsonArray {
			QJsonObject { { "from", "idle" }, { "to", "run" }, { "if", "go == 1 && state == \"idle\"" } },
			QJsonObject { { "from", "*" }, { "to", "hit" }, { "if", "hurt == 1 && speed == 0" } },
			QJsonObject { { "from", "hit" }, { "to", "idle" } } } } };
		const QJsonArray events { QJsonObject { { "when", "start" }, { "do", QJsonArray { QJsonObject { { "action", "setVar" }, { "name", "go" }, { "value", "1" } } } } },
			QJsonObject { { "when", "every:0.5" }, { "do", QJsonArray { QJsonObject { { "action", "setVar" }, { "name", "hurt" }, { "value", "1" } } } } } };
		const QJsonObject scene { { "width", 100 }, { "height", 100 }, { "variables", QJsonObject { { "go", 0 }, { "hurt", 0 } } },
			{ "entities", QJsonArray { QJsonObject { { "id", "p" }, { "x", 50 }, { "y", 50 },
							  { "components", QJsonObject { { "sprite", QJsonObject { { "image", "" }, { "frames", frames } } }, { "animator", animator }, { "events", events } } } } } } };
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(scene).toJson(), QString(), &error), qPrintable(error));
		QStringList states;
		int hitFrames = 0;
		for (int i = 0; i < 90; ++i) {
			game.step(1.0 / 60);
			const QString s = game.snapshot().value(QStringLiteral("entities")).toArray().at(0).toObject().value(QStringLiteral("anim")).toString();
			if (states.isEmpty() || states.last() != s) states << s;
			hitFrames += s == QLatin1String("hit") && states.count(QStringLiteral("hit")) == 1;
		}
		QVERIFY2(game.displayList().value(QStringLiteral("errors")).toArray().isEmpty(), qPrintable(QJsonDocument(game.displayList().value(QStringLiteral("errors")).toArray()).toJson()));
		QCOMPARE(states.mid(0, 5), (QStringList { "run", "hit", "idle", "run", "hit" }));
		QVERIFY2(hitFrames >= 14 && hitFrames <= 16, qPrintable(QString::number(hitFrames))); // two frames at 8 fps = 0.25 s
	}

	void exportTargets()
	{
		QTemporaryDir dir;
		QImage pic(8, 8, QImage::Format_RGB32);
		pic.fill(Qt::red);
		QVERIFY(pic.save(dir.filePath(QStringLiteral("hero.png"))));
		QJsonObject scene { { "name", "Demo" }, { "width", 320 }, { "height", 200 }, { "background", "#102030" },
			{ "assets", QJsonObject { { "images", QJsonObject { { "hero", "hero.png" } } } } },
			{ "entities", QJsonArray { QJsonObject { { "id", "a" }, { "x", 10 }, { "y", 10 }, { "components", QJsonObject { { "sprite", QJsonObject { { "image", "hero" } } } } } } } } };
		QVERIFY(GameExport::check(scene, dir.path()).isEmpty());

		QString error;
		const QList<GameExport::File> files = GameExport::webApp(scene, dir.path(), pic, &error);
		QVERIFY2(!files.isEmpty(), qPrintable(error));
		QStringList names;
		for (const GameExport::File &f : files) names << f.name;
		QCOMPARE(names, (QStringList { "index.html", "manifest.webmanifest", "sw.js", "icon-192.png", "icon-512.png" }));
		QVERIFY(files[0].data.contains("rel=\"manifest\" href=\"manifest.webmanifest\""));
		QVERIFY(files[0].data.contains("serviceWorker.register('sw.js')"));
		QVERIFY(files[0].data.contains("data:image/png;base64,")); // the asset is inside the page
		const QJsonObject manifest = QJsonDocument::fromJson(files[1].data).object();
		QCOMPARE(manifest.value(QStringLiteral("name")).toString(), QStringLiteral("Demo"));
		QCOMPARE(manifest.value(QStringLiteral("orientation")).toString(), QStringLiteral("landscape"));
		QCOMPARE(manifest.value(QStringLiteral("icons")).toArray().size(), 2);
		QCOMPARE(QImage::fromData(files[4].data).size(), QSize(512, 512));
		QCOMPARE(QImage::fromData(files[3].data).pixelColor(96, 96), QColor(Qt::red));

		const QByteArray zip = GameExport::itchZip(scene, dir.path(), &error);
		Zip::Archive archive;
		QVERIFY2(archive.openData(zip, &error), qPrintable(error));
		QCOMPARE(archive.entries().size(), 1);
		QCOMPARE(archive.read(QStringLiteral("index.html"), &error), GameExport::html(scene, dir.path(), &error));

		// Problems are reported, and a missing asset stops the export.
		QJsonObject broken = scene;
		broken.insert(QStringLiteral("assets"), QJsonObject { { "images", QJsonObject { { "gone", "gone.png" }, { "out", "../x.png" } } } });
		broken.insert(QStringLiteral("entities"), QJsonArray());
		QCOMPARE(GameExport::check(broken, dir.path()).size(), 3);
		QVERIFY(GameExport::webApp(broken, dir.path(), pic, &error).isEmpty());
		QVERIFY(!error.isEmpty());
	}

	void debugger()
	{
		// "every:0.25" adds to n; a second event with a breakpoint fires when n reaches 2.
		const QJsonArray events { QJsonObject { { "when", "every:0.25" }, { "do", QJsonArray { QJsonObject { { "action", "addVar" }, { "name", "n" } } } } },
			QJsonObject { { "when", "update" }, { "if", "n >= 2" }, { "breakpoint", true }, { "do", QJsonArray { QJsonObject { { "action", "setVar" }, { "name", "seen" }, { "value", "1" } } } } } };
		QJsonObject counter = entity(QStringLiteral("Counter"), 0, 0, QJsonObject { { "events", events } });
		counter.insert(QStringLiteral("id"), QStringLiteral("c1"));
		const QJsonObject scene { { "variables", QJsonObject { { "n", 0 } } }, { "entities", QJsonArray { counter } } };
		GameRuntime game;
		QString error;
		QVERIFY2(game.load(QJsonDocument(scene).toJson(), QString(), &error), qPrintable(error));
		game.start();
		int frames = 0;
		QJsonObject debug;
		bool sawFirst = false;
		while (frames < 120) {
			game.step(1.0 / 60);
			++frames;
			debug = game.debugFrame();
			for (const QJsonValue &f : debug.value(QStringLiteral("fired")).toArray()) {
				if (f.toObject().value(QStringLiteral("event")).toInt() == 0) sawFirst = true;
				QCOMPARE(f.toObject().value(QStringLiteral("id")).toString(), QStringLiteral("c1"));
			}
			if (!debug.value(QStringLiteral("breakHit")).toObject().isEmpty()) break;
		}
		QVERIFY(sawFirst);
		QCOMPARE(debug.value(QStringLiteral("breakHit")).toObject().value(QStringLiteral("event")).toInt(), 1);
		QCOMPARE(game.snapshot().value(QStringLiteral("vars")).toObject().value(QStringLiteral("n")).toDouble(), 2.0);
		QVERIFY(frames >= 30 && frames <= 32); // the second tick of every:0.25 at 60 frames a second
		// The next frame starts clean; turning the breakpoint off while running stops the stops.
		game.setBreakpoint(QStringLiteral("c1"), 1, false);
		game.step(1.0 / 60);
		QVERIFY(game.debugFrame().value(QStringLiteral("breakHit")).isNull());
		QCOMPARE(game.snapshot().value(QStringLiteral("frame")).toDouble(), double(frames + 1));
	}

	void hostileScene()
	{
		GameRuntime game;
		QString error;
		QVERIFY(!game.load("not json", QString(), &error));
		// Assets cannot reach outside the game's folder.
		const QJsonObject scene { { "assets", QJsonObject { { "images", QJsonObject { { "evil", "../../secret.png" } } } } }, { "entities", QJsonArray() } };
		QVERIFY(game.load(QJsonDocument(scene).toJson(), QStringLiteral("C:/game"), &error));
		QVERIFY(game.image(QStringLiteral("evil")).isNull());
		QVERIFY(game.loadScene(QStringLiteral("../other")).isEmpty());
	}
};

QTEST_MAIN(TestGame)
#include "tst_game.moc"
