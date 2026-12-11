#include "studio/ui/AppRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSizeGrip>
#include <QToolButton>
#include <QWindow>
#include <QHash>
#include <QtMath>

#include <cmath>

#include <functional>

#ifdef RYTE_HAS_QML
#include <QJSEngine>
#endif

namespace {

QString css(const QColor &c)
{
	return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

QString styleOf(const UiDocument::Element &e)
{
	QString bg = css(e.background);
	if (e.gradientTo.isValid()) {
		// CSS angle (180 = down) → the gradient's end point in the 0–1 box.
		const double a = (e.gradientAngle - 90) * M_PI / 180;
		bg = QStringLiteral("qlineargradient(x1:%1, y1:%2, x2:%3, y2:%4, stop:0 %5, stop:1 %6)")
				 .arg(0.5 - std::cos(a) / 2)
				 .arg(0.5 - std::sin(a) / 2)
				 .arg(0.5 + std::cos(a) / 2)
				 .arg(0.5 + std::sin(a) / 2)
				 .arg(css(e.background), css(e.gradientTo));
	}
	QString s = QStringLiteral("color:%1; background:%2; border-radius:%3px; font-size:%4px; font-weight:%5;")
					.arg(css(e.foreground), bg)
					.arg(e.radius)
					.arg(e.fontSize)
					.arg(e.fontWeight);
	s += e.borderWidth > 0 ? QStringLiteral("border:%1px solid %2;").arg(e.borderWidth).arg(css(e.border)) : QStringLiteral("border:none;");
	if (!e.fontFamily.isEmpty()) s += QStringLiteral("font-family:'%1';").arg(e.fontFamily);
	return s;
}

class AppWindow : public QWidget
{
public:
	AppWindow(const UiDocument::Document &doc, const QString &folder) : m_folder(folder)
	{
		setAttribute(Qt::WA_DeleteOnClose);
		m_api = new AppApi(this);
		m_api->window = this;
		m_api->find = [this](const QString &n) { return m_widgets.value(n); };
		m_api->onNavigate = [this](const QString &screen) { navigate(screen); };
		m_api->onClose = [this] { close(); };
		m_api->onTitle = [this](const QString &t) {
			setWindowTitle(t);
			update();
		};
#ifdef RYTE_HAS_QML
		m_js.installExtensions(QJSEngine::ConsoleExtension);
		QJSEngine::setObjectOwnership(m_api, QJSEngine::CppOwnership);
		QJSValue app = m_js.newQObject(m_api);
		app.setProperty(QStringLiteral("vars"), m_js.newObject());
		m_js.globalObject().setProperty(QStringLiteral("app"), app);
#endif
		const QJsonObject w = doc.window;
		m_frameless = w.value(QStringLiteral("frameless")).toBool();
		m_titleBar = m_frameless && w.value(QStringLiteral("titleBar")).toBool(true);
		m_radius = m_frameless ? w.value(QStringLiteral("radius")).toDouble(0) : 0;
		m_borderWidth = m_frameless ? w.value(QStringLiteral("borderWidth")).toDouble(0) : 0;
		m_borderColor = QColor(w.value(QStringLiteral("borderColor")).toString(QStringLiteral("#3a3f4b")));
		m_titleColor = QColor(w.value(QStringLiteral("titleColor")).toString(QStringLiteral("#ffffff")));
		m_titleBackground = QColor(w.value(QStringLiteral("titleBackground")).toString(QStringLiteral("#2b2f3a")));
		Qt::WindowFlags flags = Qt::Window;
		if (m_frameless) flags |= Qt::FramelessWindowHint;
		if (w.value(QStringLiteral("alwaysOnTop")).toBool()) flags |= Qt::WindowStaysOnTopHint;
		setWindowFlags(flags);
		if (m_frameless && m_radius > 0) setAttribute(Qt::WA_TranslucentBackground);
		setWindowOpacity(qBound(0.2, w.value(QStringLiteral("opacity")).toDouble(1), 1.0));
		m_resizable = w.value(QStringLiteral("resizable")).toBool(true);
		if (m_frameless && m_resizable) {
			m_grip = new QSizeGrip(this);
			m_grip->resize(16, 16);
		}
		load(doc);
	}

	void load(const UiDocument::Document &doc)
	{
		qDeleteAll(m_content);
		m_content.clear();
		m_widgets.clear();
		m_doc = doc;
		setWindowTitle(doc.title);
		const int top = m_titleBar ? kTitle : 0;
		const int inset = int(m_borderWidth);
		const QSize size(doc.width + 2 * inset, doc.height + top + 2 * inset);
		if (m_resizable) resize(size); else setFixedSize(size);
		for (const UiDocument::Element &e : doc.elements) {
			QWidget *wd = nullptr;
			switch (e.kind) {
			case UiDocument::Kind::Button: {
				auto *b = new QPushButton(e.text, this);
				const QString script = e.onClick, link = e.link, name = e.name.isEmpty() ? e.id : e.name;
				connect(b, &QPushButton::clicked, this, [this, script, link, name] { clicked(name, script, link); });
				b->setCursor(Qt::PointingHandCursor);
				wd = b;
				break;
			}
			case UiDocument::Kind::Input: {
				auto *l = new QLineEdit(this);
				l->setPlaceholderText(e.text);
				wd = l;
				break;
			}
			case UiDocument::Kind::Image: {
				auto *l = new QLabel(this);
				const QString path = e.imagePath.contains(QLatin1String("..")) ? QString() : QDir(m_folder).filePath(e.imagePath);
				QPixmap pm(path);
				if (!pm.isNull()) l->setPixmap(pm.scaled(e.geometry.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
				l->setAlignment(Qt::AlignCenter);
				wd = l;
				break;
			}
			default: {
				auto *l = new QLabel(e.text, this);
				l->setWordWrap(true);
				l->setAlignment((e.align == QLatin1String("center") ? Qt::AlignHCenter : e.align == QLatin1String("right") ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
				if (!e.onClick.isEmpty() || !e.link.isEmpty()) {
					l->setCursor(Qt::PointingHandCursor);
					l->installEventFilter(this);
					l->setProperty("ryteClick", e.onClick);
					l->setProperty("ryteLink", e.link);
					l->setProperty("ryteName", e.name.isEmpty() ? e.id : e.name);
				}
				wd = l;
				break;
			}
			}
			wd->setStyleSheet(styleOf(e));
			wd->setGeometry(QRectF(e.geometry.translated(inset, top + inset)).toRect());
			if (e.opacity < 1) {
				auto *fx = new QGraphicsOpacityEffect(wd);
				fx->setOpacity(e.opacity);
				wd->setGraphicsEffect(fx);
			}
			wd->show();
			m_content << wd;
			m_widgets.insert(e.id, wd);
			if (!e.name.isEmpty()) m_widgets.insert(e.name, wd);
		}
		if (m_grip) m_grip->raise();
		runScript(doc.script, QString());
		update();
	}

	void navigate(const QString &screen)
	{
		if (screen.isEmpty() || screen.contains(QLatin1Char('/')) || screen.contains(QLatin1Char('\\')) || screen.contains(QLatin1String(".."))) return;
		QFile f(QDir(m_folder).filePath(screen + QStringLiteral(".ryui")));
		UiDocument::Document doc;
		QString error;
		if (!f.open(QIODevice::ReadOnly) || !UiDocument::fromJson(f.readAll(), &doc, &error)) {
			QMessageBox::warning(this, windowTitle(), QCoreApplication::translate("AppRunner", "The screen \"%1\" could not be opened").arg(screen));
			return;
		}
		UiDocument::layoutContainers(doc);
		load(doc);
	}

	void clicked(const QString &name, const QString &script, const QString &link)
	{
		runScript(script, name);
		if (!link.isEmpty()) navigate(link);
	}

	void runScript(const QString &script, const QString &self)
	{
		if (script.trimmed().isEmpty()) return;
#ifdef RYTE_HAS_QML
		m_js.globalObject().setProperty(QStringLiteral("self"), self);
		const QJSValue r = m_js.evaluate(script, self.isEmpty() ? QStringLiteral("app") : self);
		if (r.isError()) {
			QMessageBox::warning(this, windowTitle(), QCoreApplication::translate("AppRunner", "Script error in %1: %2").arg(self.isEmpty() ? QStringLiteral("app") : self, r.toString()));
		}
#else
		Q_UNUSED(self);
#endif
	}

protected:
	static constexpr int kTitle = 32;

	bool eventFilter(QObject *o, QEvent *e) override
	{
		if (e->type() == QEvent::MouseButtonRelease) {
			clicked(o->property("ryteName").toString(), o->property("ryteClick").toString(), o->property("ryteLink").toString());
		}
		return QWidget::eventFilter(o, e);
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QRectF r = QRectF(rect()).adjusted(m_borderWidth / 2, m_borderWidth / 2, -m_borderWidth / 2, -m_borderWidth / 2);
		QPainterPath path;
		path.addRoundedRect(r, m_radius, m_radius);
		p.fillPath(path, m_doc.background);
		if (m_titleBar) {
			p.save();
			p.setClipPath(path);
			p.fillRect(QRectF(0, 0, width(), kTitle + m_borderWidth), m_titleBackground);
			p.restore();
			p.setPen(m_titleColor);
			QFont f = font();
			f.setBold(true);
			p.setFont(f);
			p.drawText(QRectF(12 + m_borderWidth, m_borderWidth, width() - 100, kTitle), Qt::AlignVCenter | Qt::AlignLeft, windowTitle());
			// Close and minimise, drawn; clicks are handled in mousePressEvent.
			p.setPen(QPen(m_titleColor, 1.6));
			const QRectF close = closeRect(), mini = minimizeRect();
			p.drawLine(close.center() + QPointF(-5, -5), close.center() + QPointF(5, 5));
			p.drawLine(close.center() + QPointF(5, -5), close.center() + QPointF(-5, 5));
			p.drawLine(mini.center() + QPointF(-5, 0), mini.center() + QPointF(5, 0));
		}
		if (m_borderWidth > 0) p.strokePath(path, QPen(m_borderColor, m_borderWidth));
	}

	QRectF closeRect() const { return QRectF(width() - kTitle - m_borderWidth, m_borderWidth, kTitle, kTitle); }
	QRectF minimizeRect() const { return QRectF(width() - 2 * kTitle - m_borderWidth, m_borderWidth, kTitle, kTitle); }

	void mousePressEvent(QMouseEvent *e) override
	{
		if (!m_titleBar || e->position().y() > kTitle + m_borderWidth) return;
		if (closeRect().contains(e->position())) {
			close();
		} else if (minimizeRect().contains(e->position())) {
			showMinimized();
		} else if (windowHandle()) {
			windowHandle()->startSystemMove(); // the title bar drags the window
		}
	}

	void resizeEvent(QResizeEvent *) override
	{
		if (m_grip) m_grip->move(width() - m_grip->width() - int(m_borderWidth), height() - m_grip->height() - int(m_borderWidth));
	}

private:
	QString m_folder;
	UiDocument::Document m_doc;
	AppApi *m_api;
	QList<QWidget *> m_content;
	QHash<QString, QWidget *> m_widgets;
	bool m_frameless = false, m_titleBar = false, m_resizable = true;
	double m_radius = 0, m_borderWidth = 0;
	QColor m_borderColor, m_titleColor, m_titleBackground;
	QSizeGrip *m_grip = nullptr;
#ifdef RYTE_HAS_QML
	QJSEngine m_js;
#endif
};

} // namespace

// ---- The script API ----------------------------------------------------------------------------

QString AppApi::text(const QString &name) const
{
	QWidget *w = find ? find(name) : nullptr;
	if (auto *l = qobject_cast<QLabel *>(w)) return l->text();
	if (auto *b = qobject_cast<QPushButton *>(w)) return b->text();
	if (auto *e = qobject_cast<QLineEdit *>(w)) return e->text();
	return QString();
}

void AppApi::setText(const QString &name, const QString &text)
{
	QWidget *w = find ? find(name) : nullptr;
	if (auto *l = qobject_cast<QLabel *>(w)) l->setText(text);
	else if (auto *b = qobject_cast<QPushButton *>(w)) b->setText(text);
	else if (auto *e = qobject_cast<QLineEdit *>(w)) e->setText(text);
}

QString AppApi::value(const QString &name) const
{
	return text(name);
}

void AppApi::show(const QString &name)
{
	if (QWidget *w = find ? find(name) : nullptr) w->show();
}

void AppApi::hide(const QString &name)
{
	if (QWidget *w = find ? find(name) : nullptr) w->hide();
}

void AppApi::setColor(const QString &name, const QString &color)
{
	if (QWidget *w = find ? find(name) : nullptr) w->setStyleSheet(w->styleSheet() + QStringLiteral("color:%1;").arg(QColor(color).name(QColor::HexArgb)));
}

void AppApi::setBackground(const QString &name, const QString &color)
{
	if (QWidget *w = find ? find(name) : nullptr) w->setStyleSheet(w->styleSheet() + QStringLiteral("background:%1;").arg(QColor(color).name(QColor::HexArgb)));
}

void AppApi::navigate(const QString &screen)
{
	if (onNavigate) onNavigate(screen);
}

void AppApi::message(const QString &text)
{
	QMessageBox::information(window, window ? window->windowTitle() : QString(), text);
}

void AppApi::setTitle(const QString &title)
{
	if (onTitle) onTitle(title);
}

void AppApi::close()
{
	if (onClose) onClose();
}

void AppApi::log(const QString &text)
{
	qInfo("%s", qPrintable(text));
}

namespace AppRunner {

bool available()
{
#ifdef RYTE_HAS_QML
	return true;
#else
	return false;
#endif
}

QWidget *run(const UiDocument::Document &docIn, const QString &folder, QString *error)
{
	Q_UNUSED(error);
	UiDocument::Document doc = docIn;
	UiDocument::layoutContainers(doc);
	auto *w = new AppWindow(doc, folder);
	w->show();
	return w;
}

} // namespace AppRunner
