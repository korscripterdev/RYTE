#include "ui/ColorPicker.h"

#include "theme/ThemeManager.h"

#include <QApplication>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace ColorPickerParts {

QPixmap checker(int cell)
{
	QPixmap pm(cell * 2, cell * 2);
	QPainter p(&pm);
	p.fillRect(pm.rect(), QColor(0x5a, 0x5a, 0x5a));
	p.fillRect(0, 0, cell, cell, QColor(0x3a, 0x3a, 0x3a));
	p.fillRect(cell, cell, cell, cell, QColor(0x3a, 0x3a, 0x3a));
	return pm;
}

// Saturation (x) / value (y) square for the current hue.
class SatValPlane : public QWidget
{
public:
	std::function<void(qreal, qreal)> changed;
	qreal hue = 0;
	qreal sat = 1;
	qreal val = 1;

	explicit SatValPlane(QWidget *parent)
		: QWidget(parent)
	{
		setMinimumSize(240, 200);
		setCursor(Qt::CrossCursor);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
		QPainterPath clip;
		clip.addRoundedRect(r, RYTE_THEME.theme().radiusSmall + 2, RYTE_THEME.theme().radiusSmall + 2);
		p.setClipPath(clip);
		QLinearGradient horizontal(r.topLeft(), r.topRight());
		horizontal.setColorAt(0, Qt::white);
		horizontal.setColorAt(1, QColor::fromHsvF(hue, 1, 1));
		p.fillRect(r, horizontal);
		QLinearGradient vertical(r.topLeft(), r.bottomLeft());
		vertical.setColorAt(0, QColor(0, 0, 0, 0));
		vertical.setColorAt(1, Qt::black);
		p.fillRect(r, vertical);
		p.setClipping(false);
		const QPointF handle(r.left() + sat * r.width(), r.top() + (1 - val) * r.height());
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(0, 0, 0, 120), 3));
		p.drawEllipse(handle, 7, 7);
		p.setPen(QPen(Qt::white, 2));
		p.drawEllipse(handle, 7, 7);
	}
	void mousePressEvent(QMouseEvent *e) override { pick(e->position()); }
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (e->buttons() & Qt::LeftButton) {
			pick(e->position());
		}
	}

private:
	void pick(const QPointF &pos)
	{
		sat = qBound(0.0, pos.x() / qMax(1, width()), 1.0);
		val = 1.0 - qBound(0.0, pos.y() / qMax(1, height()), 1.0);
		update();
		if (changed) {
			changed(sat, val);
		}
	}
};

// Vertical hue or alpha strip.
class Strip : public QWidget
{
public:
	enum Kind { Hue, Alpha };
	std::function<void(qreal)> changed;
	qreal value = 0; // 0..1 from top
	QColor color;    // for the alpha strip

	Strip(Kind kind, QWidget *parent)
		: QWidget(parent)
		, m_kind(kind)
	{
		setFixedWidth(22);
		setMinimumHeight(200);
		setCursor(Qt::PointingHandCursor);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QRectF r = QRectF(rect()).adjusted(3, 0.5, -3, -0.5);
		QPainterPath clip;
		clip.addRoundedRect(r, r.width() / 2, r.width() / 2);
		p.setClipPath(clip);
		QLinearGradient g(r.topLeft(), r.bottomLeft());
		if (m_kind == Hue) {
			for (int i = 0; i <= 6; ++i) {
				g.setColorAt(i / 6.0, QColor::fromHsvF(1.0 - i / 6.0 >= 1.0 ? 0.0 : 1.0 - i / 6.0, 1, 1));
			}
		} else {
			p.fillRect(r, QBrush(checker(5)));
			QColor top = color;
			top.setAlphaF(1.0);
			QColor bottom = color;
			bottom.setAlphaF(0.0);
			g.setColorAt(0, top);
			g.setColorAt(1, bottom);
		}
		p.fillRect(r, g);
		p.setClipping(false);
		const qreal y = r.top() + value * r.height();
		const QRectF handle(0.5, qBound(0.5, y - 4, height() - 8.5), width() - 1.0, 8);
		p.setPen(QPen(QColor(0, 0, 0, 130), 1));
		p.setBrush(Qt::white);
		p.drawRoundedRect(handle, 4, 4);
	}
	void mousePressEvent(QMouseEvent *e) override { pick(e->position().y()); }
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (e->buttons() & Qt::LeftButton) {
			pick(e->position().y());
		}
	}

private:
	void pick(qreal y)
	{
		value = qBound(0.0, y / qMax(1, height()), 1.0);
		update();
		if (changed) {
			changed(value);
		}
	}
	Kind m_kind;
};

// Clickable color chip; also used for the old/new preview.
class Swatch : public QWidget
{
public:
	std::function<void()> clicked;
	QColor color;
	QColor previous; // when valid, the left half shows the original color

	Swatch(const QColor &c, int size, QWidget *parent)
		: QWidget(parent)
		, color(c)
	{
		if (size > 0) {
			setFixedSize(size, size);
			setCursor(Qt::PointingHandCursor);
			setToolTip(c.alpha() == 255 ? c.name().toUpper() : c.name(QColor::HexArgb).toUpper());
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
		const int radius = qMin(RYTE_THEME.theme().radiusSmall, int(r.height() / 2));
		QPainterPath clip;
		clip.addRoundedRect(r, radius, radius);
		p.setClipPath(clip);
		p.fillRect(r, QBrush(checker(5)));
		if (previous.isValid()) {
			p.fillRect(QRectF(r.left(), r.top(), r.width() / 2, r.height()), previous);
			p.fillRect(QRectF(r.center().x(), r.top(), r.width() / 2, r.height()), color);
		} else {
			p.fillRect(r, color);
		}
		p.setClipping(false);
		p.setPen(QPen(RYTE_THEME.theme().color("border"), 1));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(r, radius, radius);
	}
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if (e->button() == Qt::LeftButton && clicked) {
			clicked();
		}
	}
};

// Full-screen overlay showing a screenshot; click picks the pixel under the mouse.
class ScreenPicker : public QWidget
{
public:
	std::function<void(const QColor &)> picked;

	explicit ScreenPicker(QScreen *screen)
		: QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool)
		, m_screen(screen)
	{
		setAttribute(Qt::WA_DeleteOnClose);
		setGeometry(screen->geometry());
		m_shot = screen->grabWindow(0);
		setMouseTracking(true);
		setCursor(Qt::CrossCursor);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.drawPixmap(rect(), m_shot);
		if (m_mouse.x() < 0) {
			return;
		}
		// Magnifier with the pixel grid around the cursor.
		const QColor c = colorAt(m_mouse);
		const int cells = 11;
		const int cell = 10;
		const QRect lens(m_mouse.x() + 18, m_mouse.y() + 18, cells * cell, cells * cell);
		const QImage img = m_shot.toImage();
		const qreal dpr = m_shot.devicePixelRatio();
		const QPoint src(int(m_mouse.x() * dpr), int(m_mouse.y() * dpr));
		p.setRenderHint(QPainter::Antialiasing, false);
		for (int y = 0; y < cells; ++y) {
			for (int x = 0; x < cells; ++x) {
				const QPoint sp(src.x() + x - cells / 2, src.y() + y - cells / 2);
				p.fillRect(lens.left() + x * cell, lens.top() + y * cell, cell, cell, img.rect().contains(sp) ? img.pixelColor(sp) : Qt::black);
			}
		}
		p.setPen(QPen(Qt::white, 2));
		p.drawRect(lens.left() + (cells / 2) * cell, lens.top() + (cells / 2) * cell, cell, cell);
		p.setPen(QPen(QColor(0, 0, 0, 160), 1));
		p.drawRect(lens.adjusted(0, 0, -1, -1));
		const QRect label(lens.left(), lens.bottom() + 4, lens.width(), 22);
		p.fillRect(label, QColor(0, 0, 0, 200));
		p.setPen(Qt::white);
		p.drawText(label, Qt::AlignCenter, c.name().toUpper());
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		m_mouse = e->position().toPoint();
		update();
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		if (e->button() == Qt::LeftButton && picked) {
			picked(colorAt(e->position().toPoint()));
		}
		closeAll();
	}
	void keyPressEvent(QKeyEvent *e) override
	{
		if (e->key() == Qt::Key_Escape) {
			closeAll();
		}
	}

private:
	QColor colorAt(const QPoint &pos) const
	{
		const qreal dpr = m_shot.devicePixelRatio();
		const QImage img = m_shot.toImage();
		const QPoint sp(int(pos.x() * dpr), int(pos.y() * dpr));
		return img.rect().contains(sp) ? img.pixelColor(sp) : QColor();
	}
	void closeAll()
	{
		for (QWidget *w : QApplication::topLevelWidgets()) {
			if (dynamic_cast<ScreenPicker *>(w)) {
				w->close();
			}
		}
	}

	QScreen *m_screen;
	QPixmap m_shot;
	QPoint m_mouse{ -1, -1 };
};

} // namespace ColorPickerParts

using namespace ColorPickerParts;

ColorPicker::ColorPicker(const QColor &initial, QWidget *parent)
	: QDialog(parent)
	, m_initial(initial.isValid() ? initial : QColor(Qt::white))
	, m_color(m_initial)
{
	setObjectName(QStringLiteral("ColorPicker"));
	setWindowTitle(tr("Choose Color"));
	const Theme &t = RYTE_THEME.theme();
	setStyleSheet(QStringLiteral("QDialog#ColorPicker { background: %1; }").arg(t.color("elevated").name(QColor::HexArgb)));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(18, 16, 18, 16);
	root->setSpacing(14);

	auto *top = new QHBoxLayout;
	top->setSpacing(10);
	m_plane = new SatValPlane(this);
	m_hueStrip = new Strip(Strip::Hue, this);
	m_hueStrip->setToolTip(tr("Hue"));
	m_alphaStrip = new Strip(Strip::Alpha, this);
	m_alphaStrip->setToolTip(tr("Opacity"));
	top->addWidget(m_plane, 1);
	top->addWidget(m_hueStrip);
	top->addWidget(m_alphaStrip);
	root->addLayout(top);

	// Preview (original | new), hex, eyedropper.
	auto *row = new QHBoxLayout;
	row->setSpacing(8);
	m_preview = new Swatch(m_color, 0, this);
	m_preview->previous = m_initial;
	m_preview->setFixedSize(64, 30);
	m_preview->setToolTip(tr("Original | New"));
	m_hex = new QLineEdit(this);
	m_hex->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("#?[0-9A-Fa-f]{0,8}")), m_hex));
	m_hex->setPlaceholderText(QStringLiteral("#RRGGBB / #AARRGGBB"));
	auto *eyedropper = new QToolButton(this);
	eyedropper->setIcon(RYTE_THEME.icon(QStringLiteral("pipette")));
	eyedropper->setToolTip(tr("Pick a color from the screen"));
	row->addWidget(m_preview);
	row->addWidget(m_hex, 1);
	row->addWidget(eyedropper);
	root->addLayout(row);

	// R G B A fields.
	auto *channels = new QHBoxLayout;
	channels->setSpacing(8);
	const auto channel = [this, channels](const QString &label) {
		auto *l = new QLabel(label, this);
		l->setObjectName(QStringLiteral("Muted"));
		auto *spin = new QSpinBox(this);
		spin->setRange(0, 255);
		spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
		spin->setAlignment(Qt::AlignCenter);
		spin->setMinimumWidth(52);
		channels->addWidget(l);
		channels->addWidget(spin, 1);
		return spin;
	};
	m_r = channel(QStringLiteral("R"));
	m_g = channel(QStringLiteral("G"));
	m_b = channel(QStringLiteral("B"));
	m_a = channel(QStringLiteral("A"));
	root->addLayout(channels);

	// Swatches from the active theme and recently used colors.
	const auto addSwatchRow = [this, root](const QString &title, QGridLayout **gridOut) {
		auto *label = new QLabel(title, this);
		label->setObjectName(QStringLiteral("Muted"));
		root->addWidget(label);
		auto *grid = new QGridLayout;
		grid->setSpacing(6);
		grid->setAlignment(Qt::AlignLeft);
		root->addLayout(grid);
		*gridOut = grid;
	};
	QGridLayout *themeGrid = nullptr;
	addSwatchRow(tr("Theme colors"), &themeGrid);
	int i = 0;
	for (const char *key : { "background", "surface", "surfaceAlt", "elevated", "border", "text", "textMuted", "accent",
			 "syntaxKeyword", "syntaxType", "syntaxFunction", "syntaxString", "syntaxNumber", "syntaxComment", "error", "warning", "success", "info" }) {
		auto *s = new Swatch(t.color(QString::fromLatin1(key)), 22, this);
		s->clicked = [this, s] { setColor(s->color); };
		themeGrid->addWidget(s, i / 18, i % 18);
		++i;
	}
	addSwatchRow(tr("Recent"), &m_recentGrid);
	buildRecent();

	// Buttons.
	auto *buttons = new QHBoxLayout;
	buttons->addStretch();
	auto *cancel = new QPushButton(tr("Cancel"), this);
	auto *ok = new QPushButton(tr("OK"), this);
	ok->setObjectName(QStringLiteral("Primary"));
	ok->setDefault(true);
	buttons->addWidget(cancel);
	buttons->addWidget(ok);
	root->addLayout(buttons);

	m_plane->changed = [this](qreal s, qreal v) {
		QColor c = QColor::fromHsvF(m_hue, s, v, m_color.alphaF());
		m_color = c;
		sync(m_plane);
	};
	m_hueStrip->changed = [this](qreal v) {
		m_hue = qBound(0.0, 1.0 - v, 0.9999);
		m_color = QColor::fromHsvF(m_hue, m_plane->sat, m_plane->val, m_color.alphaF());
		sync(m_hueStrip);
	};
	m_alphaStrip->changed = [this](qreal v) {
		m_color.setAlphaF(1.0 - v);
		sync(m_alphaStrip);
	};
	connect(m_hex, &QLineEdit::textEdited, this, [this](const QString &text) {
		QString hex = text.trimmed();
		if (!hex.startsWith(QLatin1Char('#'))) {
			hex.prepend(QLatin1Char('#'));
		}
		if (hex.size() == 7 || hex.size() == 9) {
			const QColor c = Theme::parseColor(hex);
			if (c.isValid()) {
				m_color = c;
				if (c.hsvHueF() >= 0) {
					m_hue = c.hsvHueF();
				}
				sync(m_hex);
			}
		}
	});
	for (QSpinBox *spin : { m_r, m_g, m_b, m_a }) {
		connect(spin, &QSpinBox::valueChanged, this, [this, spin] {
			if (m_syncing) {
				return;
			}
			m_color = QColor(m_r->value(), m_g->value(), m_b->value(), m_a->value());
			if (m_color.hsvHueF() >= 0) {
				m_hue = m_color.hsvHueF();
			}
			sync(spin);
		});
	}
	connect(eyedropper, &QToolButton::clicked, this, &ColorPicker::pickFromScreen);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(ok, &QPushButton::clicked, this, [this] {
		rememberRecent();
		accept();
	});

	setColor(m_color);
	resize(430, sizeHint().height());
}

void ColorPicker::setColor(const QColor &color)
{
	if (!color.isValid()) {
		return;
	}
	m_color = color;
	if (color.hsvHueF() >= 0) {
		m_hue = color.hsvHueF();
	}
	sync(nullptr);
}

void ColorPicker::sync(QObject *source)
{
	m_syncing = true;
	if (source != m_plane) {
		m_plane->sat = m_color.hsvSaturationF();
		m_plane->val = m_color.valueF();
	}
	m_plane->hue = m_hue;
	m_plane->update();
	if (source != m_hueStrip) {
		m_hueStrip->value = 1.0 - m_hue;
	}
	m_hueStrip->update();
	m_alphaStrip->color = m_color;
	if (source != m_alphaStrip) {
		m_alphaStrip->value = 1.0 - m_color.alphaF();
	}
	m_alphaStrip->update();
	m_preview->color = m_color;
	m_preview->update();
	if (source != m_hex) {
		m_hex->setText(m_color.alpha() == 255 ? m_color.name().toUpper() : m_color.name(QColor::HexArgb).toUpper());
	}
	if (source != m_r && source != m_g && source != m_b && source != m_a) {
		m_r->setValue(m_color.red());
		m_g->setValue(m_color.green());
		m_b->setValue(m_color.blue());
		m_a->setValue(m_color.alpha());
	}
	m_syncing = false;
	emit colorChanged(m_color);
}

void ColorPicker::buildRecent()
{
	while (QLayoutItem *item = m_recentGrid->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	const QStringList recent = QSettings().value(QStringLiteral("colorPicker/recent")).toStringList();
	int i = 0;
	for (const QString &name : recent) {
		const QColor c = Theme::parseColor(name);
		if (!c.isValid()) {
			continue;
		}
		auto *s = new Swatch(c, 22, this);
		s->clicked = [this, s] { setColor(s->color); };
		m_recentGrid->addWidget(s, 0, i++);
	}
	if (i == 0) {
		auto *none = new QLabel(QStringLiteral("—"), this);
		none->setObjectName(QStringLiteral("Muted"));
		m_recentGrid->addWidget(none, 0, 0);
	}
}

void ColorPicker::rememberRecent()
{
	QSettings s;
	QStringList recent = s.value(QStringLiteral("colorPicker/recent")).toStringList();
	const QString name = m_color.name(QColor::HexArgb);
	recent.removeAll(name);
	recent.prepend(name);
	while (recent.size() > 18) {
		recent.removeLast();
	}
	s.setValue(QStringLiteral("colorPicker/recent"), recent);
}

void ColorPicker::pickFromScreen()
{
	QPointer<ColorPicker> self(this);
	for (QScreen *screen : QGuiApplication::screens()) {
		auto *picker = new ScreenPicker(screen);
		picker->picked = [self](const QColor &c) {
			if (self && c.isValid()) {
				QColor withAlpha = c;
				withAlpha.setAlpha(self->m_color.alpha());
				self->setColor(withAlpha);
			}
		};
		picker->show();
		picker->activateWindow();
	}
}

void ColorPicker::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
		rememberRecent();
		accept();
		return;
	}
	QDialog::keyPressEvent(event);
}

QColor ColorPicker::getColor(const QColor &initial, QWidget *parent, const QString &title, std::function<void(const QColor &)> live)
{
	ColorPicker picker(initial, parent);
	if (!title.isEmpty()) {
		picker.setWindowTitle(title);
	}
	if (live) {
		connect(&picker, &ColorPicker::colorChanged, &picker, [live](const QColor &c) { live(c); });
	}
	return picker.exec() == QDialog::Accepted ? picker.color() : QColor();
}
