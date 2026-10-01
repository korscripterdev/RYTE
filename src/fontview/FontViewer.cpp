#include "fontview/FontViewer.h"

#include "core/Settings.h"
#include "ui/FileActions.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QMenu>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGlyphRun>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QVBoxLayout>

namespace {

void drawRawText(QPainter &p, const QRawFont &font, const QString &text, const QPointF &baseline)
{
	const QList<quint32> glyphs = font.glyphIndexesForString(text);
	if (glyphs.isEmpty()) {
		return;
	}
	const QList<QPointF> advances = font.advancesForGlyphIndexes(glyphs, QRawFont::KernedAdvances);
	QList<QPointF> positions;
	positions.reserve(glyphs.size());
	QPointF cursor(0, 0);
	for (const QPointF &a : advances) {
		positions << cursor;
		cursor += a;
	}
	QGlyphRun run;
	run.setRawFont(font);
	run.setGlyphIndexes(glyphs);
	run.setPositions(positions);
	p.drawGlyphRun(baseline, run);
}

QString codepointLabel(uint cp)
{
	return QStringLiteral("U+%1").arg(cp, cp > 0xFFFF ? 5 : 4, 16, QLatin1Char('0')).toUpper();
}

QString charFor(uint cp)
{
	const char32_t c = cp;
	return QString::fromUcs4(&c, 1);
}

const QList<QPair<QString, QString>> &presets()
{
	static const QList<QPair<QString, QString>> list = {
		{ QStringLiteral(QT_TRANSLATE_NOOP("FontViewer", "Pangram")), QStringLiteral("The quick brown fox jumps over the lazy dog") },
		{ QStringLiteral("한국어"), QStringLiteral("다람쥐 헌 쳇바퀴에 타고파. 키스의 고유조건은 입술끼리 만나야 하고 특별한 기술은 필요치 않다.") },
		{ QStringLiteral("日本語"), QStringLiteral("いろはにほへと ちりぬるを わかよたれそ つねならむ 色は匂へど") },
		{ QStringLiteral(QT_TRANSLATE_NOOP("FontViewer", "Alphabet")), QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz") },
		{ QStringLiteral(QT_TRANSLATE_NOOP("FontViewer", "Numbers")), QStringLiteral("0123456789 ½ ¾ ⅓ € $ £ ¥ ₩ % ‰ ± × ÷") },
		{ QStringLiteral(QT_TRANSLATE_NOOP("FontViewer", "Code")), QStringLiteral("fn main() { let x = 0xFF; } // -> => != <= >= === || && ::") },
		{ QStringLiteral(QT_TRANSLATE_NOOP("FontViewer", "Symbols")), QStringLiteral("!@#$%^&*()[]{}<>+-=/\\|~`'\" ← ↑ → ↓ ✓ ★ ♥") },
	};
	return list;
}

} // namespace

// ---------------------------------------------------------------------------
// GlyphGrid
// ---------------------------------------------------------------------------

GlyphGrid::GlyphGrid(QWidget *parent)
	: QAbstractScrollArea(parent)
{
	setFrameShape(QFrame::NoFrame);
	viewport()->setMouseTracking(true);
	viewport()->setAutoFillBackground(false);
	verticalScrollBar()->setSingleStep(24);
}

void GlyphGrid::setFont(const QRawFont &font, const QList<uint> &codepoints)
{
	m_font = font;
	m_font.setPixelSize(m_cell * 0.46);
	m_all = codepoints;
	m_visible = codepoints;
	m_selected = -1;
	updateScrollBar();
	viewport()->update();
}

void GlyphGrid::setFilter(const QString &filter)
{
	const QString f = filter.trimmed();
	m_visible.clear();
	if (f.isEmpty()) {
		m_visible = m_all;
	} else {
		QString hex = f.toUpper();
		if (hex.startsWith(QLatin1String("U+"))) {
			hex = hex.mid(2);
		}
		bool isHex = false;
		hex.toUInt(&isHex, 16);
		const QList<uint> chars = f.toUcs4();
		for (uint cp : m_all) {
			if ((isHex && QString::number(cp, 16).toUpper().contains(hex)) || chars.contains(cp)) {
				m_visible << cp;
			}
		}
	}
	m_selected = -1;
	verticalScrollBar()->setValue(0);
	updateScrollBar();
	viewport()->update();
}

int GlyphGrid::columns() const
{
	return qMax(1, viewport()->width() / m_cell);
}

void GlyphGrid::updateScrollBar()
{
	const int rows = (m_visible.size() + columns() - 1) / columns();
	verticalScrollBar()->setRange(0, qMax(0, rows * m_cell - viewport()->height()));
	verticalScrollBar()->setPageStep(viewport()->height());
}

void GlyphGrid::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	updateScrollBar();
}

int GlyphGrid::indexAt(const QPoint &pos) const
{
	const int cols = columns();
	const int gridWidth = cols * m_cell;
	const int left = (viewport()->width() - gridWidth) / 2;
	const int x = pos.x() - left;
	if (x < 0 || x >= gridWidth) {
		return -1;
	}
	const int row = (pos.y() + verticalScrollBar()->value()) / m_cell;
	const int index = row * cols + x / m_cell;
	return index < m_visible.size() ? index : -1;
}

void GlyphGrid::mousePressEvent(QMouseEvent *event)
{
	const int index = indexAt(event->position().toPoint());
	if (index >= 0) {
		m_selected = index;
		viewport()->update();
		emit glyphSelected(m_visible.at(index));
	}
}

void GlyphGrid::mouseMoveEvent(QMouseEvent *event)
{
	const int index = indexAt(event->position().toPoint());
	if (index != m_hover) {
		m_hover = index;
		viewport()->update();
	}
}

void GlyphGrid::leaveEvent(QEvent *event)
{
	QAbstractScrollArea::leaveEvent(event);
	m_hover = -1;
	viewport()->update();
}

void GlyphGrid::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(viewport());
	p.setRenderHint(QPainter::Antialiasing);

	if (m_visible.isEmpty()) {
		p.setPen(t.color("textMuted"));
		p.drawText(viewport()->rect(), Qt::AlignCenter, tr("No glyphs"));
		return;
	}

	const int cols = columns();
	const int left = (viewport()->width() - cols * m_cell) / 2;
	const int scroll = verticalScrollBar()->value();
	const int firstRow = scroll / m_cell;
	const int lastRow = (scroll + viewport()->height()) / m_cell;
	QFont labelFont = font();
	labelFont.setPixelSize(9);

	for (int row = firstRow; row <= lastRow; ++row) {
		for (int col = 0; col < cols; ++col) {
			const int index = row * cols + col;
			if (index >= m_visible.size()) {
				return;
			}
			const QRectF cell(left + col * m_cell + 3, row * m_cell - scroll + 3, m_cell - 6, m_cell - 6);
			QColor bg = t.color("surfaceAlt");
			if (index == m_hover) {
				bg = t.color("hover");
			}
			p.setPen(index == m_selected ? QPen(t.color("accent"), 1.5) : Qt::NoPen);
			p.setBrush(bg);
			p.drawRoundedRect(cell, t.radiusSmall, t.radiusSmall);

			const uint cp = m_visible.at(index);
			const QList<quint32> glyphs = m_font.glyphIndexesForString(charFor(cp));
			if (!glyphs.isEmpty()) {
				QPainterPath path = m_font.pathForGlyph(glyphs.first());
				const qreal advance = m_font.advancesForGlyphIndexes(glyphs).value(0).x();
				path.translate(cell.center().x() - advance / 2.0, cell.top() + cell.height() * 0.62);
				p.setPen(Qt::NoPen);
				p.setBrush(t.color("text"));
				p.drawPath(path);
			}
			p.setFont(labelFont);
			if (Settings::boolValue("fontViewer.showCodepoints")) {
				p.setPen(t.color("textMuted"));
				p.drawText(cell.adjusted(0, 0, 0, -3), Qt::AlignHCenter | Qt::AlignBottom, codepointLabel(cp));
			}
		}
	}
}

// ---------------------------------------------------------------------------
// WaterfallView
// ---------------------------------------------------------------------------

WaterfallView::WaterfallView(QWidget *parent)
	: QWidget(parent)
{
}

void WaterfallView::setFont(const QByteArray &sfnt)
{
	m_sfnt = sfnt;
	updateGeometry();
	update();
}

void WaterfallView::setText(const QString &text)
{
	m_text = text;
	update();
}

QSize WaterfallView::sizeHint() const
{
	int h = 20;
	for (int size : m_sizes) {
		h += int(size * 1.35) + 16;
	}
	return QSize(600, h);
}

void WaterfallView::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	qreal y = 16;
	QFont label = font();
	label.setPixelSize(11);
	for (int size : m_sizes) {
		QRawFont raw(m_sfnt, size);
		if (!raw.isValid()) {
			return;
		}
		const qreal ascent = raw.ascent();
		const qreal descent = raw.descent();
		p.setFont(label);
		p.setPen(t.color("textMuted"));
		p.drawText(QRectF(8, y, 56, ascent + descent), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1px").arg(size));
		p.setPen(t.color("text"));
		p.save();
		p.setClipRect(QRectF(76, y - 4, width() - 84, ascent + descent + 8));
		drawRawText(p, raw, m_text, QPointF(76, y + ascent));
		p.restore();
		y += ascent + descent + 16;
	}
}

// ---------------------------------------------------------------------------
// GlyphDetail
// ---------------------------------------------------------------------------

GlyphDetail::GlyphDetail(QWidget *parent)
	: QWidget(parent)
{
	setMinimumWidth(240);
}

void GlyphDetail::setGlyph(const QRawFont &font, uint codepoint)
{
	m_font = font;
	m_font.setPixelSize(150);
	m_codepoint = codepoint;
	m_has = true;
	update();
}

void GlyphDetail::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF box(12, 12, width() - 24, 240);
	p.setPen(QPen(t.color("border"), 1));
	p.setBrush(t.color("surfaceAlt"));
	p.drawRoundedRect(box, t.radiusMedium, t.radiusMedium);
	if (!m_has) {
		p.setPen(t.color("textMuted"));
		p.drawText(box, Qt::AlignCenter, tr("Select a glyph"));
		return;
	}
	const QList<quint32> glyphs = m_font.glyphIndexesForString(charFor(m_codepoint));
	const qreal baseline = box.top() + box.height() * 0.68;
	// Metric guides.
	QColor guide = t.color("accent");
	guide.setAlpha(70);
	p.setPen(QPen(guide, 1, Qt::DashLine));
	p.drawLine(QPointF(box.left() + 8, baseline), QPointF(box.right() - 8, baseline));
	p.drawLine(QPointF(box.left() + 8, baseline - m_font.ascent()), QPointF(box.right() - 8, baseline - m_font.ascent()));
	p.drawLine(QPointF(box.left() + 8, baseline + m_font.descent()), QPointF(box.right() - 8, baseline + m_font.descent()));
	qreal advance = 0;
	if (!glyphs.isEmpty()) {
		QPainterPath path = m_font.pathForGlyph(glyphs.first());
		advance = m_font.advancesForGlyphIndexes(glyphs).value(0).x();
		path.translate(box.center().x() - advance / 2.0, baseline);
		p.setPen(Qt::NoPen);
		p.setBrush(t.color("text"));
		p.drawPath(path);
	}
	p.setPen(t.color("text"));
	QFont big = font();
	big.setPixelSize(16);
	big.setBold(true);
	p.setFont(big);
	p.drawText(QRectF(12, box.bottom() + 12, width() - 24, 24), Qt::AlignLeft, codepointLabel(m_codepoint));
	QFont small = font();
	small.setPixelSize(12);
	p.setFont(small);
	p.setPen(t.color("textMuted"));
	const QString details = tr("Glyph index: %1\nAdvance: %2 px @150px\nDecimal: %3")
		.arg(glyphs.isEmpty() ? 0 : glyphs.first())
		.arg(advance, 0, 'f', 1)
		.arg(m_codepoint);
	p.drawText(QRectF(12, box.bottom() + 40, width() - 24, 80), Qt::AlignLeft | Qt::TextWordWrap, details);
}

// ---------------------------------------------------------------------------
// FontViewer
// ---------------------------------------------------------------------------

FontViewer::FontViewer(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	build();
	reload();
}

FontViewer::~FontViewer()
{
	if (m_appFontId >= 0) {
		QFontDatabase::removeApplicationFont(m_appFontId);
	}
}

QString FontViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void FontViewer::build()
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(24, 20, 24, 12);
	root->setSpacing(12);

	m_heading = new QLabel(this);
	m_heading->setWordWrap(true);
	m_meta = new QLabel(this);
	m_meta->setObjectName(QStringLiteral("Muted"));
	m_meta->setTextInteractionFlags(Qt::TextSelectableByMouse);
	root->addWidget(m_heading);
	root->addWidget(m_meta);

	auto *controls = new QHBoxLayout;
	controls->setSpacing(8);
	m_sample = new QLineEdit(this);
	m_sample->setPlaceholderText(tr("Type here to preview the font…"));
	m_presets = new QComboBox(this);
	for (const auto &preset : presets()) {
		m_presets->addItem(tr(preset.first.toUtf8().constData()), preset.second);
	}
	m_sizeSlider = new QSlider(Qt::Horizontal, this);
	m_sizeSlider->setRange(8, 240);
	m_sizeSlider->setFixedWidth(180);
	m_sizeSpin = new QSpinBox(this);
	m_sizeSpin->setRange(8, 240);
	m_sizeSpin->setSuffix(QStringLiteral(" px"));
	controls->addWidget(m_sample, 1);
	controls->addWidget(m_presets);
	controls->addWidget(m_sizeSlider);
	controls->addWidget(m_sizeSpin);
	root->addLayout(controls);

	m_tabs = new QTabWidget(this);
	m_tabs->setObjectName(QStringLiteral("PanelTabs"));
	m_tabs->setDocumentMode(true);

	m_tester = new QTextEdit(this);
	m_tester->setObjectName(QStringLiteral("FontTester"));
	m_tester->setAcceptRichText(false);
	m_tester->setFrameShape(QFrame::NoFrame);
	m_tester->setStyleSheet(QStringLiteral("QTextEdit#FontTester { background: transparent; border: none; }"));
	m_tabs->addTab(m_tester, tr("Type tester"));

	auto *waterfallScroll = new QScrollArea(this);
	waterfallScroll->setWidgetResizable(true);
	waterfallScroll->setFrameShape(QFrame::NoFrame);
	m_waterfall = new WaterfallView;
	waterfallScroll->setWidget(m_waterfall);
	m_tabs->addTab(waterfallScroll, tr("Waterfall"));

	auto *glyphPage = new QWidget(this);
	auto *glyphLayout = new QVBoxLayout(glyphPage);
	glyphLayout->setContentsMargins(0, 8, 0, 0);
	auto *glyphFilter = new QLineEdit(glyphPage);
	glyphFilter->setPlaceholderText(tr("Filter by characters or code point (e.g. U+AC00)"));
	m_glyphLabel = new QLabel(glyphPage);
	m_glyphLabel->setObjectName(QStringLiteral("Muted"));
	auto *filterRow = new QHBoxLayout;
	filterRow->addWidget(glyphFilter, 1);
	filterRow->addWidget(m_glyphLabel);
	glyphLayout->addLayout(filterRow);
	auto *split = new QSplitter(Qt::Horizontal, glyphPage);
	m_grid = new GlyphGrid(split);
	auto *detailColumn = new QWidget(split);
	auto *detailLayout = new QVBoxLayout(detailColumn);
	detailLayout->setContentsMargins(0, 0, 0, 0);
	m_detail = new GlyphDetail(detailColumn);
	auto *copy = new QPushButton(tr("Copy character"), detailColumn);
	detailLayout->addWidget(m_detail, 1);
	detailLayout->addWidget(copy);
	split->addWidget(m_grid);
	split->addWidget(detailColumn);
	split->setStretchFactor(0, 1);
	split->setSizes({ 700, 260 });
	glyphLayout->addWidget(split, 1);
	m_tabs->addTab(glyphPage, tr("Glyphs"));

	auto *info = new QTextBrowser(this);
	info->setObjectName(QStringLiteral("FontInfo"));
	info->setFrameShape(QFrame::NoFrame);
	info->setOpenExternalLinks(true);
	m_tabs->addTab(info, tr("Info"));

	root->addWidget(m_tabs, 1);

	connect(m_sample, &QLineEdit::textChanged, this, [this](const QString &text) {
		m_waterfall->setText(text.isEmpty() ? m_presets->currentData().toString() : text);
	});
	connect(m_presets, &QComboBox::currentIndexChanged, this, [this] { applySample(); });
	connect(m_sizeSlider, &QSlider::valueChanged, this, [this](int v) {
		m_sizeSpin->blockSignals(true);
		m_sizeSpin->setValue(v);
		m_sizeSpin->blockSignals(false);
		applySize(v);
	});
	connect(m_sizeSpin, &QSpinBox::valueChanged, m_sizeSlider, &QSlider::setValue);
	connect(glyphFilter, &QLineEdit::textChanged, m_grid, &GlyphGrid::setFilter);
	connect(m_grid, &GlyphGrid::glyphSelected, this, [this](uint cp) {
		m_detail->setGlyph(m_raw, cp);
		m_detail->setProperty("cp", cp);
	});
	connect(copy, &QPushButton::clicked, this, [this] {
		const uint cp = m_detail->property("cp").toUInt();
		if (cp) {
			QApplication::clipboard()->setText(charFor(cp));
		}
	});
	connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) { Anim::fadeIn(m_tabs->widget(index), 180); });
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] { update(); m_grid->viewport()->update(); });
}

void FontViewer::applySample()
{
	const QString custom = Settings::stringValue("fontViewer.sampleText");
	const QString text = custom.isEmpty() || m_presets->currentIndex() > 0 ? m_presets->currentData().toString() : custom;
	m_tester->setPlainText(text);
	if (m_sample->text().isEmpty()) {
		m_waterfall->setText(text);
	}
}

void FontViewer::applySize(int size)
{
	QFont f = m_tester->font();
	f.setPixelSize(size);
	m_tester->setFont(f);
	m_tester->document()->setDefaultFont(f);
}

void FontViewer::reload()
{
	if (m_appFontId >= 0) {
		QFontDatabase::removeApplicationFont(m_appFontId);
		m_appFontId = -1;
	}
	m_info = FontFileInfo();
	QFile file(m_path);
	QByteArray raw;
	if (file.open(QIODevice::ReadOnly)) {
		raw = file.readAll();
	}
	m_fileSize = raw.size();

	if (!FontDecoder::decode(raw, &m_info)) {
		m_heading->setText(QStringLiteral("<span style='font-size:26px;font-weight:700'>%1</span>").arg(title().toHtmlEscaped()));
		m_meta->setText(tr("Cannot preview this font: %1").arg(m_info.error));
		m_tabs->setEnabled(false);
		return;
	}
	m_tabs->setEnabled(true);

	m_appFontId = QFontDatabase::addApplicationFontFromData(m_info.sfnt);
	const QStringList families = m_appFontId >= 0 ? QFontDatabase::applicationFontFamilies(m_appFontId) : QStringList();
	m_family = families.value(0, m_info.family());

	m_raw = QRawFont(m_info.sfnt, 48);

	QFont testerFont(m_family);
	const QString style = m_info.style();
	if (!style.isEmpty() && style.compare(QLatin1String("Regular"), Qt::CaseInsensitive) != 0) {
		testerFont.setStyleName(style);
	}
	testerFont.setPixelSize(48);
	m_tester->setFont(testerFont);
	m_tester->document()->setDefaultFont(testerFont);

	QFont headingFont(testerFont);
	headingFont.setPixelSize(38);
	m_heading->setFont(headingFont);
	m_heading->setText(m_info.family().isEmpty() ? title() : m_info.family() + QStringLiteral(" ") + style);

	const QString meta = QStringList {
		m_info.format,
		tr("%n glyph(s)", nullptr, m_info.glyphCount),
		tr("%1 units/em").arg(m_info.unitsPerEm),
		m_info.isVariable ? tr("Variable font") : QString(),
		QLocale().formattedDataSize(m_fileSize),
		m_info.name(5),
	}.filter(QRegularExpression(QStringLiteral("."))).join(QStringLiteral("  ·  "));
	m_meta->setText(meta);

	m_codepoints.clear();
	for (uint cp = 0x20; cp <= 0x2FFFF; ++cp) {
		if ((cp >= 0x7F && cp < 0xA0) || (cp >= 0xD800 && cp <= 0xDFFF)) {
			continue;
		}
		if (m_raw.supportsCharacter(cp)) {
			m_codepoints << cp;
		}
	}
	m_grid->setCellSize(qBound(40, Settings::intValue("fontViewer.glyphCellSize"), 200));
	m_grid->setFont(m_raw, m_codepoints);
	QList<int> sizes;
	for (const QString &s : Settings::listValue("fontViewer.waterfallSizes")) {
		const int v = s.trimmed().toInt();
		if (v >= 4 && v <= 512) {
			sizes << v;
		}
	}
	if (!sizes.isEmpty()) {
		m_waterfall->setSizes(sizes);
	}
	m_glyphLabel->setText(tr("%n mapped character(s)", nullptr, m_codepoints.size()));

	m_waterfall->setFont(m_info.sfnt);
	if (m_tester->toPlainText().isEmpty()) {
		applySample();
	}
	const int size = qBound(8, Settings::intValue("fontViewer.defaultSize"), 240);
	m_sizeSlider->setValue(size);
	m_sizeSpin->setValue(size);
	static const QStringList tabs = { QStringLiteral("tester"), QStringLiteral("waterfall"), QStringLiteral("glyphs"), QStringLiteral("info") };
	m_tabs->setCurrentIndex(qMax(0, int(tabs.indexOf(Settings::stringValue("fontViewer.defaultTab")))));
	static_cast<QTextBrowser *>(m_tabs->widget(3))->setHtml(infoHtml());
}

QString FontViewer::infoHtml() const
{
	static const QMap<int, QString> labels = {
		{ 0, tr("Copyright") }, { 1, tr("Family") }, { 2, tr("Subfamily") },
		{ 3, tr("Unique ID") }, { 4, tr("Full name") }, { 5, tr("Version") },
		{ 6, tr("PostScript name") }, { 7, tr("Trademark") }, { 8, tr("Manufacturer") },
		{ 9, tr("Designer") }, { 10, tr("Description") }, { 11, tr("Vendor URL") },
		{ 12, tr("Designer URL") }, { 13, tr("License") }, { 14, tr("License URL") },
		{ 16, tr("Typographic family") }, { 17, tr("Typographic subfamily") },
		{ 19, tr("Sample text") }, { 21, tr("WWS family") }, { 22, tr("WWS subfamily") },
	};
	const Theme &t = RYTE_THEME.theme();
	QString html = QStringLiteral("<style>td{padding:6px 14px 6px 0;vertical-align:top;} td.k{color:%1;white-space:nowrap;}</style><table>")
		.arg(t.color("textMuted").name());
	auto row = [&](const QString &k, const QString &v) {
		QString value = v.toHtmlEscaped();
		if (v.startsWith(QLatin1String("http"))) {
			value = QStringLiteral("<a href='%1' style='color:%2'>%1</a>").arg(v.toHtmlEscaped(), t.color("accent").name());
		}
		html += QStringLiteral("<tr><td class='k'>%1</td><td>%2</td></tr>").arg(k.toHtmlEscaped(), value);
	};
	row(tr("File"), m_path);
	row(tr("Format"), m_info.format);
	row(tr("Glyphs"), QString::number(m_info.glyphCount));
	row(tr("Units per em"), QString::number(m_info.unitsPerEm));
	row(tr("Registered as"), m_family);
	for (auto it = m_info.names.constBegin(); it != m_info.names.constEnd(); ++it) {
		row(labels.value(it.key(), tr("Name ID %1").arg(it.key())), it.value());
	}
	row(tr("Tables"), m_info.tables.join(QStringLiteral(", ")));
	html += QStringLiteral("</table>");
	return html;
}

void FontViewer::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	const uint cp = m_detail ? m_detail->property("cp").toUInt() : 0;
	if (cp) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy character"), this, [cp] {
			const char32_t c = cp;
			QApplication::clipboard()->setText(QString::fromUcs4(&c, 1));
		});
	}
	if (!m_family.isEmpty()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Font Family Name"), this, [this] {
			QApplication::clipboard()->setText(m_family);
		});
	}
	menu.addAction(RYTE_THEME.icon(QStringLiteral("image")), tr("Copy Preview as Image"), this, [this] {
		QApplication::clipboard()->setImage(m_tabs->currentWidget()->grab().toImage());
	});
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(event->globalPos());
}
