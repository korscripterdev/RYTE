// Dev Studio's game engine: the JavaScript runtime run by GameRuntime (physics, behaviours,
// no-code events, scripts, the display list).
#include "studio/game/GameRuntime.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QPainter>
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
