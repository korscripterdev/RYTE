#include "editor/Minimap.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextLayout>

namespace {
constexpr int kMaxLines = 40000;
}

Minimap::Minimap(QPlainTextEdit *editor)
	: QWidget(editor)
	, m_editor(editor)
{
	setCursor(Qt::ArrowCursor);
	setMouseTracking(true);
	m_timer.setSingleShot(true);
	m_timer.setInterval(180);
	connect(&m_timer, &QTimer::timeout, this, &Minimap::render);
	connect(editor->document(), &QTextDocument::contentsChanged, this, &Minimap::scheduleRender);
	connect(editor->verticalScrollBar(), &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
	connect(editor->verticalScrollBar(), &QScrollBar::rangeChanged, this, qOverload<>(&QWidget::update));
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &Minimap::scheduleRender);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("editor.minimap."))) {
			scheduleRender();
		}
	});
	scheduleRender();
}

void Minimap::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (m_image.width() != width()) {
		scheduleRender();
	}
}

void Minimap::scheduleRender()
{
	m_timer.start();
}

void Minimap::render()
{
	const Theme &t = RYTE_THEME.theme();
	QTextDocument *doc = m_editor->document();
	const int lines = qMin(doc->blockCount(), kMaxLines);
	m_lineHeight = qBound(1, Settings::intValue("editor.minimap.scale"), 4);
	const double opacity = qBound(10, Settings::intValue("editor.minimap.opacity"), 100) / 100.0;
	const int imageWidth = qMax(16, width());
	m_image = QImage(imageWidth, qMax(1, lines * m_lineHeight), QImage::Format_ARGB32_Premultiplied);
	m_image.fill(Qt::transparent);

	const QColor base = t.color("editorText");
	QTextBlock block = doc->begin();
	for (int line = 0; block.isValid() && line < lines; block = block.next()) {
		if (!block.isVisible()) {
			continue;
		}
		const QString text = block.text();
		const QList<QTextLayout::FormatRange> formats = block.layout() ? block.layout()->formats() : QList<QTextLayout::FormatRange>();
		int col = 0;
		const int y = line * m_lineHeight;
		for (int i = 0; i < text.size() && col < imageWidth - 4; ++i) {
			const QChar c = text[i];
			if (c == QLatin1Char('\t')) {
				col += 4;
				continue;
			}
			if (c.isSpace()) {
				++col;
				continue;
			}
			QColor color = base;
			for (const QTextLayout::FormatRange &r : formats) {
				if (i >= r.start && i < r.start + r.length && r.format.hasProperty(QTextFormat::ForegroundBrush)) {
					color = r.format.foreground().color();
					break;
				}
			}
			color.setAlphaF(color.alphaF() * opacity);
			const QRgb px = qPremultiply(color.rgba());
			for (int dy = 0; dy < m_lineHeight - 0; ++dy) {
				if (y + dy < m_image.height()) {
					reinterpret_cast<QRgb *>(m_image.scanLine(y + dy))[col + 2] = px;
				}
			}
			++col;
		}
		++line;
	}
	update();
}

int Minimap::scrollOffset() const
{
	const QScrollBar *bar = m_editor->verticalScrollBar();
	const int overflow = m_image.height() - height();
	if (overflow <= 0 || bar->maximum() <= 0) {
		return 0;
	}
	return int(double(bar->value()) / bar->maximum() * overflow);
}

void Minimap::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	const int offset = scrollOffset();
	p.drawImage(0, -offset, m_image);

	// Visible-region slider.
	if (Settings::stringValue("editor.minimap.showSlider") == QLatin1String("mouseover") && !m_hover && !m_dragging) {
		return;
	}
	const QScrollBar *bar = m_editor->verticalScrollBar();
	const int visibleLines = qMax(1, bar->pageStep());
	const int top = bar->value() * m_lineHeight - offset;
	QColor slider = t.color("text");
	slider.setAlpha(m_hover || m_dragging ? 34 : 18);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(slider);
	const QRectF sliderRect(1, top, width() - 2, visibleLines * m_lineHeight);
	const qreal radius = qMin<qreal>(t.radiusSmall, qMin(sliderRect.width(), sliderRect.height()) / 2);
	p.drawRoundedRect(sliderRect, radius, radius);
}

void Minimap::scrollTo(int y)
{
	QScrollBar *bar = m_editor->verticalScrollBar();
	const int line = (y + scrollOffset()) / m_lineHeight - bar->pageStep() / 2;
	bar->setValue(qBound(bar->minimum(), line, bar->maximum()));
}

void Minimap::mousePressEvent(QMouseEvent *event)
{
	m_dragging = true;
	scrollTo(int(event->position().y()));
}

void Minimap::mouseMoveEvent(QMouseEvent *event)
{
	if (m_dragging) {
		scrollTo(int(event->position().y()));
	}
}

void Minimap::mouseReleaseEvent(QMouseEvent *)
{
	m_dragging = false;
	update();
}

void Minimap::enterEvent(QEnterEvent *)
{
	m_hover = true;
	update();
}

void Minimap::leaveEvent(QEvent *)
{
	m_hover = false;
	update();
}
