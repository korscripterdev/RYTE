#include "editor/ImageViewer.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/FileActions.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QMenu>
#include <QMovie>
#include <QPainter>
#include <QSvgRenderer>
#include <QVariantAnimation>
#include <QWheelEvent>

#include <cmath>

namespace {

constexpr qreal kMinScale = 0.02;
constexpr qreal kMaxScale = 128.0;
constexpr int kInfoHeight = 28;

} // namespace

ImageViewer::ImageViewer(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	m_zoomAnimation = new QVariantAnimation(this);
	m_zoomAnimation->setStartValue(0.0);
	m_zoomAnimation->setEndValue(1.0);
	m_zoomAnimation->setEasingCurve(QEasingCurve::OutCubic);
	connect(m_zoomAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		// Interpolate in log space so every step feels the same size.
		const qreal t = v.toReal();
		const qreal scale = std::exp(std::log(m_zoomFrom) + (std::log(m_zoomTo) - std::log(m_zoomFrom)) * t);
		setScaleAround(scale, m_anchorView, m_anchorImage);
	});
	connect(m_zoomAnimation, &QVariantAnimation::finished, this, qOverload<>(&QWidget::update));
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		m_checker = QPixmap();
		update();
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("imageViewer."))) {
			update();
		}
	});
	reload();
}

QString ImageViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void ImageViewer::reload()
{
	delete m_svg;
	m_svg = nullptr;
	delete m_movie;
	m_movie = nullptr;
	const QString suffix = QFileInfo(m_path).suffix().toLower();
	if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
		m_svg = new QSvgRenderer(m_path, this);
		if (m_svg->isValid()) {
			QSize size = m_svg->defaultSize();
			if (size.isEmpty()) {
				size = QSize(512, 512);
			}
			m_image = QImage(size, QImage::Format_ARGB32_Premultiplied);
			m_image.fill(Qt::transparent);
			QPainter painter(&m_image);
			m_svg->render(&painter);
		} else {
			delete m_svg;
			m_svg = nullptr;
			m_image = QImage();
		}
	} else {
		QImageReader reader(m_path);
		reader.setAutoTransform(true);
		// imageCount() is 0 when the format doesn't know the count up front (GIF).
		const bool animated = reader.supportsAnimation() && reader.imageCount() != 1;
		m_image = reader.read();
		if (animated && !m_image.isNull()) {
			m_movie = new QMovie(m_path, QByteArray(), this);
			m_movie->setCacheMode(QMovie::CacheAll); // allows stepping backwards
			connect(m_movie, &QMovie::frameChanged, this, &ImageViewer::showFrame);
			connect(m_movie, &QMovie::stateChanged, this, qOverload<>(&QWidget::update));
			if (m_movie->frameCount() == 1) {
				delete m_movie;
				m_movie = nullptr;
			} else if (Settings::boolValue("imageViewer.playAnimations")) {
				m_movie->start();
			} else {
				m_movie->jumpToFrame(0);
			}
		}
	}
	m_pixmap = QPixmap::fromImage(m_image);
	m_center = QPointF(m_image.width() / 2.0, m_image.height() / 2.0);
	m_fit = Settings::boolValue("imageViewer.fitOnOpen");
	m_scale = m_fit ? fitScale() : 1.0;
	update();
}

void ImageViewer::showFrame()
{
	const QImage frame = m_movie->currentImage();
	if (frame.isNull()) {
		return;
	}
	m_image = frame;
	m_pixmap = QPixmap::fromImage(m_image);
	update();
}

void ImageViewer::togglePlayback()
{
	if (!m_movie) {
		return;
	}
	if (m_movie->state() == QMovie::NotRunning) {
		m_movie->start();
	} else {
		m_movie->setPaused(m_movie->state() == QMovie::Running);
	}
	update();
}

void ImageViewer::stepFrame(int delta)
{
	if (!m_movie) {
		return;
	}
	if (m_movie->state() == QMovie::Running) {
		m_movie->setPaused(true);
	}
	const int count = m_movie->frameCount();
	int target = m_movie->currentFrameNumber() + delta;
	if (count > 0) {
		target = (target % count + count) % count;
	}
	if (delta > 0 && count <= 0) {
		m_movie->jumpToNextFrame();
	} else {
		m_movie->jumpToFrame(qMax(0, target));
	}
	showFrame();
}

QRect ImageViewer::playButtonRect() const
{
	return m_movie ? QRect(10, height() - kInfoHeight + 2, kInfoHeight - 4, kInfoHeight - 6) : QRect();
}

qreal ImageViewer::fitScale() const
{
	if (m_image.isNull()) {
		return 1.0;
	}
	const qreal w = qMax(40.0, width() - 40.0);
	const qreal h = qMax(40.0, height() - 40.0 - kInfoHeight);
	return qMin(1.0, qMin(w / m_image.width(), h / m_image.height()));
}

QPointF ImageViewer::viewCenter() const
{
	return QPointF(width() / 2.0, (height() - kInfoHeight) / 2.0);
}

QPointF ImageViewer::imageToView(const QPointF &p) const
{
	return viewCenter() + (p - m_center) * m_scale;
}

QPointF ImageViewer::viewToImage(const QPointF &p) const
{
	return m_center + (p - viewCenter()) / m_scale;
}

void ImageViewer::clampCenter()
{
	// Keep the image on screen: centered when it fits, otherwise no empty edges beyond half a view.
	const qreal halfW = (width() / 2.0) / m_scale;
	const qreal halfH = ((height() - kInfoHeight) / 2.0) / m_scale;
	const auto clampAxis = [](qreal c, qreal half, qreal size) {
		if (size <= half * 2) {
			return size / 2.0;
		}
		return qBound(half, c, size - half);
	};
	m_center.setX(clampAxis(m_center.x(), halfW, m_image.width()));
	m_center.setY(clampAxis(m_center.y(), halfH, m_image.height()));
}

void ImageViewer::setScaleAround(qreal scale, const QPointF &anchorView, const QPointF &anchorImage)
{
	m_scale = qBound(kMinScale, scale, kMaxScale);
	m_center = anchorImage - (anchorView - viewCenter()) / m_scale;
	clampCenter();
	update();
}

void ImageViewer::zoomAt(qreal targetScale, const QPointF &anchorView, bool animate)
{
	if (m_image.isNull()) {
		return;
	}
	targetScale = qBound(kMinScale, targetScale, kMaxScale);
	m_fit = false;
	// Callers pass a target relative to the running animation's end, so quick wheel
	// turns accumulate instead of restarting from the current frame.
	m_zoomAnimation->stop();
	m_anchorView = anchorView;
	m_anchorImage = viewToImage(anchorView);
	m_zoomFrom = m_scale;
	m_zoomTo = targetScale;
	const int ms = animate && Settings::boolValue("imageViewer.animateZoom") ? RYTE_THEME.duration(140) : 0;
	if (ms <= 0) {
		setScaleAround(m_zoomTo, m_anchorView, m_anchorImage);
		return;
	}
	m_zoomAnimation->setDuration(ms);
	m_zoomAnimation->start();
}

void ImageViewer::zoomIn()
{
	zoomAt((m_zoomAnimation->state() == QAbstractAnimation::Running ? m_zoomTo : m_scale) * 1.5, viewCenter());
}

void ImageViewer::zoomOut()
{
	zoomAt((m_zoomAnimation->state() == QAbstractAnimation::Running ? m_zoomTo : m_scale) / 1.5, viewCenter());
}

void ImageViewer::zoomToFit()
{
	m_zoomAnimation->stop();
	m_anchorView = viewCenter();
	m_anchorImage = QPointF(m_image.width() / 2.0, m_image.height() / 2.0);
	m_zoomFrom = m_scale;
	m_zoomTo = fitScale();
	m_fit = true;
	const int ms = Settings::boolValue("imageViewer.animateZoom") ? RYTE_THEME.duration(160) : 0;
	if (ms <= 0) {
		setScaleAround(m_zoomTo, m_anchorView, m_anchorImage);
	} else {
		m_zoomAnimation->setDuration(ms);
		m_zoomAnimation->start();
	}
}

void ImageViewer::zoomToActualSize()
{
	zoomAt(1.0, m_mouse.x() >= 0 ? m_mouse : viewCenter());
}

void ImageViewer::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	if (m_image.isNull()) {
		p.setPen(t.color("textMuted"));
		p.drawText(rect(), Qt::AlignCenter, tr("Cannot display this image"));
		return;
	}
	const QRectF imageRect(imageToView(QPointF(0, 0)), QSizeF(m_image.size()) * m_scale);
	const QRectF viewRect(0, 0, width(), height() - kInfoHeight);
	const QRectF shown = imageRect.intersected(viewRect);
	p.setClipRect(viewRect);

	// Transparency grid: a tiled texture is much cheaper than painting squares.
	if (Settings::boolValue("imageViewer.checkerboard") && m_image.hasAlphaChannel() && !shown.isEmpty()) {
		if (m_checker.isNull()) {
			m_checker = QPixmap(16, 16);
			QPainter cp(&m_checker);
			cp.fillRect(0, 0, 16, 16, t.color("hover"));
			cp.fillRect(0, 0, 8, 8, t.color("surfaceAlt"));
			cp.fillRect(8, 8, 8, 8, t.color("surfaceAlt"));
		}
		p.save();
		p.setBrushOrigin(imageRect.topLeft());
		p.fillRect(shown, QBrush(m_checker));
		p.restore();
	}

	// Draw only the visible part of the image.
	const qreal pixelated = Settings::intValue("imageViewer.pixelatedZoom") / 100.0;
	const bool sharp = m_scale >= pixelated || !Settings::boolValue("imageViewer.smoothScaling");
	p.setRenderHint(QPainter::SmoothPixmapTransform, !sharp);
	if (m_svg && !shown.isEmpty()) {
		// Re-render the vector image at the current zoom so it stays sharp.
		m_svg->render(&p, imageRect);
	} else if (!shown.isEmpty()) {
		const QPointF a = viewToImage(shown.topLeft());
		const QPointF b = viewToImage(shown.bottomRight());
		// Expand to whole source pixels so sharp pixels line up exactly.
		const QRectF src(QPointF(std::floor(qMax(0.0, a.x())), std::floor(qMax(0.0, a.y()))),
			QPointF(std::ceil(qMin<qreal>(m_image.width(), b.x())), std::ceil(qMin<qreal>(m_image.height(), b.y()))));
		const QRectF dst(imageToView(src.topLeft()), imageToView(src.bottomRight()));
		p.drawPixmap(dst, m_pixmap, src);

		// Pixel grid when zoomed in far (like VS Code's image preview).
		if (Settings::boolValue("imageViewer.pixelGrid") && m_scale >= Settings::intValue("imageViewer.pixelGridZoom") / 100.0) {
			QColor grid = t.color("text");
			grid.setAlpha(70);
			p.setPen(QPen(grid, 1));
			for (int x = int(src.left()); x <= int(src.right()); ++x) {
				const qreal vx = std::round(imageToView(QPointF(x, 0)).x()) + 0.5;
				p.drawLine(QPointF(vx, dst.top()), QPointF(vx, dst.bottom()));
			}
			for (int y = int(src.top()); y <= int(src.bottom()); ++y) {
				const qreal vy = std::round(imageToView(QPointF(0, y)).y()) + 0.5;
				p.drawLine(QPointF(dst.left(), vy), QPointF(dst.right(), vy));
			}
		}
	}
	p.setClipping(false);

	// Info bar: size, zoom and the pixel under the mouse.
	QString info = QStringLiteral("%1 × %2  ·  %3%").arg(m_image.width()).arg(m_image.height()).arg(qRound(m_scale * 100));
	if (m_mouse.x() >= 0) {
		const QPointF ip = viewToImage(m_mouse);
		const int px = int(std::floor(ip.x()));
		const int py = int(std::floor(ip.y()));
		if (px >= 0 && py >= 0 && px < m_image.width() && py < m_image.height()) {
			const QColor c = m_image.pixelColor(px, py);
			info += QStringLiteral("  ·  (%1, %2)  %3").arg(px).arg(py).arg(c.alpha() == 255 ? c.name().toUpper() : c.name(QColor::HexArgb).toUpper());
		}
	}
	if (m_movie) {
		const int count = m_movie->frameCount();
		info += QStringLiteral("  ·  ") + tr("Frame %1/%2").arg(m_movie->currentFrameNumber() + 1).arg(count > 0 ? QString::number(count) : QStringLiteral("?"));
		// Play/pause button at the left of the info bar.
		const QRect button = playButtonRect();
		const bool playing = m_movie->state() == QMovie::Running;
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(t.color("hover"));
		p.drawRoundedRect(button, 5, 5);
		p.drawPixmap(button.center() - QPoint(7, 7), RYTE_THEME.pixmap(playing ? QStringLiteral("pause") : QStringLiteral("play"), 14, t.color("text")));
	}
	p.setPen(t.color("textMuted"));
	p.drawText(QRect(0, height() - kInfoHeight, width(), kInfoHeight - 4), Qt::AlignCenter, info);
}

void ImageViewer::wheelEvent(QWheelEvent *event)
{
	if (m_image.isNull()) {
		return;
	}
	const qreal steps = event->angleDelta().y() / 120.0;
	if (steps == 0) {
		return;
	}
	const qreal base = m_zoomAnimation->state() == QAbstractAnimation::Running ? m_zoomTo : m_scale;
	zoomAt(base * std::pow(1.25, steps), event->position());
	event->accept();
}

void ImageViewer::mousePressEvent(QMouseEvent *event)
{
	setFocus();
	if (event->button() == Qt::LeftButton && playButtonRect().contains(event->position().toPoint())) {
		togglePlayback();
		return;
	}
	m_pressPos = event->position();
	m_lastPos = event->position();
	m_dragged = false;
	if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && m_spaceHeld)) {
		m_panning = true;
		updateCursorShape();
		return;
	}
	if (event->button() == Qt::LeftButton) {
		m_pressed = true;
	}
}

void ImageViewer::mouseMoveEvent(QMouseEvent *event)
{
	m_mouse = event->position();
	const QPointF delta = event->position() - m_lastPos;
	m_lastPos = event->position();
	if (m_pressed && (event->position() - m_pressPos).manhattanLength() > 4) {
		// A plain drag also pans once the image is bigger than the view.
		m_dragged = true;
		m_panning = true;
		m_pressed = false;
		updateCursorShape();
	}
	if (m_panning) {
		m_spaceUsed = m_spaceUsed || m_spaceHeld;
		m_zoomAnimation->stop();
		m_fit = false;
		m_center -= delta / m_scale;
		clampCenter();
	}
	update();
}

void ImageViewer::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_pressed && !m_dragged && event->button() == Qt::LeftButton && Settings::boolValue("imageViewer.clickToZoom")) {
		const qreal base = m_zoomAnimation->state() == QAbstractAnimation::Running ? m_zoomTo : m_scale;
		zoomAt((event->modifiers() & Qt::AltModifier) ? base / 2.0 : base * 2.0, event->position());
	}
	m_pressed = false;
	m_panning = false;
	updateCursorShape();
}

void ImageViewer::keyPressEvent(QKeyEvent *event)
{
	switch (event->key()) {
	case Qt::Key_Space:
		if (!event->isAutoRepeat()) {
			m_spaceHeld = true;
			m_spaceUsed = false;
			updateCursorShape();
		}
		return;
	case Qt::Key_K:
		togglePlayback();
		return;
	case Qt::Key_Comma:
		stepFrame(-1);
		return;
	case Qt::Key_Period:
		stepFrame(1);
		return;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		zoomIn();
		return;
	case Qt::Key_Minus:
		zoomOut();
		return;
	case Qt::Key_0:
		zoomToFit();
		return;
	case Qt::Key_1:
		zoomToActualSize();
		return;
	case Qt::Key_Left:
	case Qt::Key_Right:
	case Qt::Key_Up:
	case Qt::Key_Down: {
		const qreal step = 60.0 / m_scale;
		m_center += QPointF(event->key() == Qt::Key_Left ? -step : event->key() == Qt::Key_Right ? step : 0,
			event->key() == Qt::Key_Up ? -step : event->key() == Qt::Key_Down ? step : 0);
		m_fit = false;
		clampCenter();
		update();
		return;
	}
	default:
		break;
	}
	EditorTab::keyPressEvent(event);
}

void ImageViewer::keyReleaseEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
		m_spaceHeld = false;
		// A tap (no drag) pauses or plays an animation, like the video player.
		if (!m_spaceUsed) {
			togglePlayback();
		}
		updateCursorShape();
		return;
	}
	EditorTab::keyReleaseEvent(event);
}

void ImageViewer::focusOutEvent(QFocusEvent *event)
{
	m_spaceHeld = false;
	m_panning = false;
	updateCursorShape();
	EditorTab::focusOutEvent(event);
}

void ImageViewer::leaveEvent(QEvent *event)
{
	m_mouse = QPointF(-1, -1);
	update();
	EditorTab::leaveEvent(event);
}

void ImageViewer::updateCursorShape()
{
	if (m_panning) {
		setCursor(Qt::ClosedHandCursor);
	} else if (m_spaceHeld) {
		setCursor(Qt::OpenHandCursor);
	} else {
		unsetCursor();
	}
}

void ImageViewer::resizeEvent(QResizeEvent *event)
{
	EditorTab::resizeEvent(event);
	if (m_fit) {
		m_scale = fitScale();
	}
	clampCenter();
}

void ImageViewer::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	QAction *copy = menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Image"), this, [this] {
		QApplication::clipboard()->setImage(m_image);
	});
	copy->setEnabled(!m_image.isNull());
	if (m_movie) {
		copy->setText(tr("Copy Current Frame"));
		menu.addSeparator();
		const bool playing = m_movie->state() == QMovie::Running;
		menu.addAction(RYTE_THEME.icon(playing ? QStringLiteral("pause") : QStringLiteral("play")),
			(playing ? tr("Pause") : tr("Play")) + QStringLiteral("	Space"), this, &ImageViewer::togglePlayback);
		menu.addAction(tr("Previous Frame") + QStringLiteral("	,"), this, [this] { stepFrame(-1); });
		menu.addAction(tr("Next Frame") + QStringLiteral("	."), this, [this] { stepFrame(1); });
	}
	const QPointF ip = viewToImage(event->pos());
	const QPoint pixel(int(std::floor(ip.x())), int(std::floor(ip.y())));
	if (m_image.rect().contains(pixel)) {
		const QColor c = m_image.pixelColor(pixel);
		const QString hex = c.alpha() == 255 ? c.name().toUpper() : c.name(QColor::HexArgb).toUpper();
		menu.addAction(tr("Copy Color %1").arg(hex), this, [hex] { QApplication::clipboard()->setText(hex); });
	}
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("zoom-in")), tr("Zoom In") + QStringLiteral("\t+"), this, &ImageViewer::zoomIn);
	menu.addAction(RYTE_THEME.icon(QStringLiteral("zoom-out")), tr("Zoom Out") + QStringLiteral("\t-"), this, &ImageViewer::zoomOut);
	menu.addAction(tr("Fit to Window") + QStringLiteral("\t0"), this, &ImageViewer::zoomToFit);
	menu.addAction(tr("Actual Size (100%)") + QStringLiteral("\t1"), this, &ImageViewer::zoomToActualSize);
	if (m_svg) {
		menu.addSeparator();
		menu.addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Open as Code"), this, [this] { emit openAsCodeRequested(m_path); });
	}
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(event->globalPos());
}
