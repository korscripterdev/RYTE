// ryte-player: plays a Dev Studio game as a desktop program, with the same engine RYTE and
// exported HTML5 games use. The game export puts it next to a "game" folder holding main.ryscene
// and its assets (on macOS, in the .app's Resources). A scene file given on the command line wins.
#include "studio/game/GameRuntime.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRasterWindow>
#include <QTimer>

#include <cstdio>

namespace {

QString findScene(const QStringList &args)
{
	if (args.size() > 1 && QFileInfo(args.at(1)).isFile()) return QFileInfo(args.at(1)).absoluteFilePath();
	const QDir here(QCoreApplication::applicationDirPath());
	for (const QString &rel : { QStringLiteral("game/main.ryscene"), QStringLiteral("../Resources/game/main.ryscene") }) {
		if (QFileInfo(here.filePath(rel)).isFile()) return QFileInfo(here.filePath(rel)).absoluteFilePath();
	}
	return QString();
}

class PlayerWindow : public QRasterWindow
{
public:
	PlayerWindow(GameRuntime *game, QSizeF size, QString problem) : m_game(game), m_size(size), m_problem(std::move(problem))
	{
		connect(&m_tick, &QTimer::timeout, this, [this] {
			const double dt = m_clock.isValid() ? m_clock.restart() / 1000.0 : 1.0 / 60;
			if (!m_clock.isValid()) m_clock.start();
			if (m_problem.isEmpty()) m_game->step(qMin(dt, 0.1));
			update();
		});
		m_clock.start();
		m_tick.start(16);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		if (!m_problem.isEmpty()) {
			p.fillRect(QRect(QPoint(), size()), Qt::black);
			p.setPen(Qt::white);
			p.drawText(QRect(QPoint(), size()).adjusted(20, 20, -20, -20), Qt::AlignCenter | Qt::TextWordWrap, m_problem);
			return;
		}
		m_game->paint(p, QRectF(QPointF(), size()), m_game->displayList());
	}
	void keyPressEvent(QKeyEvent *e) override
	{
		if (e->key() == Qt::Key_F11 || (e->key() == Qt::Key_Return && (e->modifiers() & Qt::AltModifier))) {
			setVisibility(visibility() == QWindow::FullScreen ? QWindow::Windowed : QWindow::FullScreen);
			return;
		}
		if (!e->isAutoRepeat()) m_game->input(QStringLiteral("keydown"), GameRuntime::keyName(e->key(), e->text()), 0, 0);
	}
	void keyReleaseEvent(QKeyEvent *e) override
	{
		if (!e->isAutoRepeat()) m_game->input(QStringLiteral("keyup"), GameRuntime::keyName(e->key(), e->text()), 0, 0);
	}
	void mousePressEvent(QMouseEvent *e) override { pointer(QStringLiteral("mousedown"), e); }
	void mouseMoveEvent(QMouseEvent *e) override { pointer(QStringLiteral("mousemove"), e); }
	void mouseReleaseEvent(QMouseEvent *e) override { pointer(QStringLiteral("mouseup"), e); }

private:
	void pointer(const QString &type, QMouseEvent *e)
	{
		const QPointF g = GameRuntime::toGame(QRectF(QPointF(), size()), m_size, e->position());
		m_game->input(type, QString(), g.x(), g.y());
	}
	GameRuntime *m_game;
	QSizeF m_size;
	QString m_problem;
	QTimer m_tick;
	QElapsedTimer m_clock;
};

} // namespace

int main(int argc, char **argv)
{
	QGuiApplication app(argc, argv);
	const QString path = findScene(app.arguments());
	QByteArray data;
	QJsonObject scene;
	QString problem;
	QFile f(path);
	if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
		problem = QStringLiteral("No game found: put the game folder (with main.ryscene) next to this program, or give a .ryscene file.");
	} else {
		data = f.readAll();
		scene = QJsonDocument::fromJson(data).object();
	}
	const QString name = scene.value(QStringLiteral("name")).toString(QStringLiteral("Game"));
	QCoreApplication::setApplicationName(name); // saved games go under the game's own name
	GameRuntime game;
	QObject::connect(&game, &GameRuntime::logged, [](const QString &level, const QString &message) {
		std::fprintf(stderr, "[%s] %s\n", qPrintable(level), qPrintable(message));
	});
	if (problem.isEmpty()) {
		QString error;
		if (game.load(data, QFileInfo(path).absolutePath(), &error)) {
			game.start();
		} else {
			problem = error;
		}
	}
	const QSizeF size(scene.value(QStringLiteral("width")).toDouble(960), scene.value(QStringLiteral("height")).toDouble(540));
	PlayerWindow window(&game, size, problem);
	window.setTitle(name);
	window.resize(size.toSize());
	window.show();
	if (!problem.isEmpty()) std::fprintf(stderr, "%s\n", qPrintable(problem));
	return app.exec();
}
