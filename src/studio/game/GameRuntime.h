#pragma once

#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <memory>

class QJSEngine;
class QPainter;

// Runs a Dev Studio game (.ryscene) with the JavaScript runtime (resources/engine/ryte-engine.js)
// in Qt's JavaScript engine, and draws its display list with QPainter. The same runtime is
// embedded in exported HTML5 games, so a game behaves the same in RYTE and in a browser.
class GameRuntime : public QObject
{
	Q_OBJECT

public:
	explicit GameRuntime(QObject *parent = nullptr);
	~GameRuntime() override;
	static bool available(); // built with Qt QML (the JavaScript engine)
	static QString engineSource();
	// Behaviour plugins: every .js in <folder>/plugins, joined; each runs in its own try block.
	static QString pluginSource(const QString &folder);
	static QStringList pluginFiles(const QString &folder);
	// What the plugins define (type, label, fields), for the editor; errors name the file.
	static QJsonArray pluginDefinitions(const QString &folder, QString *error);

	// `folder` resolves the scene's asset paths and other scenes for "change scene".
	bool load(const QByteArray &sceneJson, const QString &folder, QString *error);
	void start();
	void step(double seconds);
	void input(const QString &type, const QString &key, double x, double y);
	QJsonObject displayList(); // what render() in the runtime returns
	QJsonObject snapshot();
	// The debugger: events that ran in the last frame ({id, event}) and the breakpoint it stopped at.
	QJsonObject debugFrame();
	void setBreakpoint(const QString &entityId, int event, bool on); // on the running game
	QStringList errors();

	// Draws a display list into `target` (letterboxed to the game's size).
	void paint(QPainter &p, const QRectF &target, const QJsonObject &list);
	QImage image(const QString &name); // a scene asset, cached
	// Viewport mapping for clicks: widget position → game screen position.
	static QPointF toGame(const QRectF &target, QSizeF game, QPointF widget);
	// The engine's name for a key (ArrowLeft, " ", a …), as a browser gives it.
	static QString keyName(int key, const QString &text);

	// The host side, called from JavaScript.
	Q_INVOKABLE void log(const QString &level, const QString &message);
	Q_INVOKABLE void playSound(const QString &name);
	Q_INVOKABLE void playMusic(const QString &name, bool loop, double volume); // one track at a time
	Q_INVOKABLE void stopMusic();
	Q_INVOKABLE void setMusicVolume(double volume);
	Q_INVOKABLE QString loadScene(const QString &name);
	// A saved game (the variables as JSON), one per game folder, in RYTE's app data.
	Q_INVOKABLE void saveGame(const QString &json);
	Q_INVOKABLE QString loadGame();
	QString savePath() const;

signals:
	void logged(const QString &level, const QString &message);

private:
	QJSEngine *m_js = nullptr;
	QString m_folder;
	QJsonObject m_assets;
	QHash<QString, QImage> m_images;
	bool m_ok = false;
	QObject *m_music = nullptr; // the music player (QMediaPlayer), when there is multimedia
};
