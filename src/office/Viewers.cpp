#include "office/Viewers.h"

#include "core/Env.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QSaveFile>
#include <QSplitter>
#include <QStackedWidget>
#include <QSvgGenerator>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

QToolButton *toolButton(QWidget *parent, QHBoxLayout *bar, const QString &text, const QString &tip = QString())
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolTip(tip);
	b->setAutoRaise(true);
	bar->addWidget(b);
	return b;
}

bool saveText(QWidget *parent, const QString &path, const QByteArray &data)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Export"),
			QCoreApplication::translate("Viewers", "Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	return true;
}

QString suffixOf(const QString &path)
{
	return QFileInfo(path).suffix().toLower();
}

} // namespace

// ---------------------------------------------------------------------------
// Office documents
// ---------------------------------------------------------------------------

bool OfficeViewer::handles(const QString &path)
{
	return QStringList { QStringLiteral("docx"), QStringLiteral("hwpx"), QStringLiteral("hwp"), QStringLiteral("xlsx"), QStringLiteral("pptx") }.contains(suffixOf(path));
}

OfficeViewer::OfficeViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteViewOnly", true);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	connect(toolButton(this, bar, tr("Export…"), tr("Save the contents as Markdown, HTML or CSV")), &QToolButton::clicked, this, &OfficeViewer::exportAs);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	bar->addWidget(m_info, 1);
	layout->addLayout(bar);
	m_stack = new QStackedWidget(this);
	m_text = new QTextBrowser(m_stack);
	m_text->setOpenLinks(false);
	m_sheetTabs = new QTabWidget(m_stack);
	m_sheetTabs->setDocumentMode(true);
	auto *slides = new QSplitter(m_stack);
	m_slideList = new QListWidget(slides);
	m_slideView = new QTextBrowser(slides);
	slides->setSizes({ 220, 700 });
	m_stack->addWidget(m_text);
	m_stack->addWidget(m_sheetTabs);
	m_stack->addWidget(slides);
	layout->addWidget(m_stack, 1);
	connect(m_slideList, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row < 0 || row >= m_slides.size()) {
			return;
		}
		QString html = QStringLiteral("<div style='font-family:system-ui;padding:24px'>");
		const QStringList &p = m_slides.at(row).paragraphs;
		for (int i = 0; i < p.size(); ++i) {
			html += i == 0 ? QStringLiteral("<h2>%1</h2>").arg(p.at(i).toHtmlEscaped()) : QStringLiteral("<p>%1</p>").arg(p.at(i).toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")));
		}
		m_slideView->setHtml(html + QStringLiteral("</div>"));
	});
	reload();
}

QString OfficeViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void OfficeViewer::reload()
{
	const QString suffix = suffixOf(m_path);
	QString error;
	bool ok = false;
	QStringList notes;
	if (suffix == QLatin1String("xlsx")) {
		ok = Office::readXlsx(m_path, &m_sheets, &error);
		while (m_sheetTabs->count() > 0) {
			delete m_sheetTabs->widget(0);
		}
		for (const Office::Sheet &s : std::as_const(m_sheets)) {
			int columns = 0;
			for (const QStringList &r : s.rows) {
				columns = qMax(columns, int(r.size()));
			}
			auto *table = new QTableWidget(int(s.rows.size()), columns, m_sheetTabs);
			table->setEditTriggers(QAbstractItemView::NoEditTriggers);
			for (int r = 0; r < s.rows.size(); ++r) {
				for (int c = 0; c < s.rows.at(r).size(); ++c) {
					table->setItem(r, c, new QTableWidgetItem(s.rows.at(r).at(c)));
				}
			}
			m_sheetTabs->addTab(table, s.name);
			if (s.truncated) {
				notes << tr("%1: only the first 5000 rows and 200 columns are shown").arg(s.name);
			}
		}
		notes << tr("Values as stored: formulas show their last result, dates show as numbers.");
		m_stack->setCurrentIndex(1);
	} else if (suffix == QLatin1String("pptx")) {
		ok = Office::readPptx(m_path, &m_slides, &error);
		m_slideList->clear();
		for (int i = 0; i < m_slides.size(); ++i) {
			m_slideList->addItem(QStringLiteral("%1. %2").arg(i + 1).arg(m_slides.at(i).paragraphs.value(0, tr("(no text)"))));
		}
		m_slideList->setCurrentRow(0);
		notes << tr("Slide text only: layout, pictures and animations are not shown.");
		m_stack->setCurrentIndex(2);
	} else {
		ok = suffix == QLatin1String("docx") ? Office::readDocx(m_path, &m_doc, &error)
			: suffix == QLatin1String("hwpx")  ? Office::readHwpx(m_path, &m_doc, &error)
											   : Office::readHwp(m_path, &m_doc, &error);
		m_text->setHtml(Office::toHtml(m_doc));
		notes << m_doc.warnings;
		m_stack->setCurrentIndex(0);
	}
	m_info->setText(ok ? tr("Read-only view. %1").arg(notes.join(QStringLiteral(" "))) : tr("Could not read the file: %1").arg(error));
}

void OfficeViewer::exportAs()
{
	const QString suffix = suffixOf(m_path);
	const QString base = QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName();
	if (suffix == QLatin1String("xlsx")) {
		const int i = m_sheetTabs->currentIndex();
		if (i < 0 || i >= m_sheets.size()) {
			return;
		}
		const QString path = QFileDialog::getSaveFileName(this, tr("Export Sheet"), base + QStringLiteral(" - ") + m_sheets.at(i).name + QStringLiteral(".csv"), tr("CSV (*.csv)"));
		if (!path.isEmpty()) {
			saveText(this, path, Office::toCsv(m_sheets.at(i)).toUtf8());
		}
		return;
	}
	if (suffix == QLatin1String("pptx")) {
		const QString path = QFileDialog::getSaveFileName(this, tr("Export Slides"), base + QStringLiteral(".md"), tr("Markdown (*.md)"));
		if (!path.isEmpty()) {
			saveText(this, path, Office::slidesToMarkdown(m_slides).toUtf8());
		}
		return;
	}
	QString filter;
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Document"), base + QStringLiteral(".md"), tr("Markdown (*.md);;HTML (*.html)"), &filter);
	if (!path.isEmpty()) {
		const bool html = path.endsWith(QLatin1String(".html"), Qt::CaseInsensitive) || filter.contains(QLatin1String("html"));
		saveText(this, path, (html ? Office::toHtml(m_doc) : Office::toMarkdown(m_doc)).toUtf8());
	}
}

// ---------------------------------------------------------------------------
// 3D models
// ---------------------------------------------------------------------------

namespace {

class ModelCanvas : public QWidget
{
public:
	explicit ModelCanvas(const Mesh::Model *model, QWidget *parent)
		: QWidget(parent)
		, m_model(model)
	{
		setMinimumSize(200, 200);
		setCursor(Qt::OpenHandCursor);
	}
	Mesh::View view;
	void resetView()
	{
		view = Mesh::View();
		m_dirty = true;
		update();
	}
	void changed()
	{
		m_dirty = true;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		// Half resolution while turning keeps big models smooth; full again on release.
		const qreal factor = m_dragging ? 0.5 : 1.0;
		const QSize size = (QSizeF(this->size()) * devicePixelRatioF() * factor).toSize();
		if (m_dirty || m_image.size() != size) {
			m_image = Mesh::render(*m_model, size, view, QColor(0x9e, 0xb8, 0xe6), palette().color(QPalette::Base));
			m_dirty = false;
		}
		QPainter p(this);
		p.drawImage(rect(), m_image);
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_last = e->position();
		m_dragging = true;
		setCursor(Qt::ClosedHandCursor);
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!m_dragging) {
			return;
		}
		const QPointF d = e->position() - m_last;
		m_last = e->position();
		view.yaw += float(d.x() * 0.5);
		view.pitch = qBound(-89.0f, view.pitch + float(d.y() * 0.5), 89.0f);
		changed();
	}
	void mouseReleaseEvent(QMouseEvent *) override
	{
		m_dragging = false;
		setCursor(Qt::OpenHandCursor);
		changed();
	}
	void wheelEvent(QWheelEvent *e) override
	{
		view.zoom = qBound(0.1f, view.zoom * (e->angleDelta().y() > 0 ? 1.15f : 1 / 1.15f), 50.0f);
		changed();
	}
	void mouseDoubleClickEvent(QMouseEvent *) override { resetView(); }

private:
	const Mesh::Model *m_model;
	QImage m_image;
	QPointF m_last;
	bool m_dragging = false;
	bool m_dirty = true;
};

} // namespace

bool ModelViewer::handles(const QString &path)
{
	return QStringList { QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply") }.contains(suffixOf(path));
}

ModelViewer::ModelViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new ModelCanvas(&m_model, this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Reset View"), tr("Back to the first view (double-click)")), &QToolButton::clicked, this, [canvas] { canvas->resetView(); });
	QToolButton *wire = toolButton(this, bar, tr("Wireframe"), tr("Show the triangles' edges"));
	wire->setCheckable(true);
	connect(wire, &QToolButton::toggled, this, [canvas](bool on) {
		canvas->view.wireframe = on;
		canvas->changed();
	});
	connect(toolButton(this, bar, tr("Export PNG…"), tr("Save this view as a picture")), &QToolButton::clicked, this, [this, canvas] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Export PNG"), QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".png"),
			tr("PNG image (*.png)"));
		if (!path.isEmpty() && !Mesh::render(m_model, QSize(1600, 1200), canvas->view, QColor(0x9e, 0xb8, 0xe6), Qt::white).save(path, "PNG")) {
			QMessageBox::warning(this, tr("Export PNG"), tr("Could not save %1").arg(QDir::toNativeSeparators(path)));
		}
	});
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	bar->addStretch(1);
	bar->addWidget(m_info);
	layout->addLayout(bar);
	layout->addWidget(m_canvas, 1);
	reload();
}

QString ModelViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void ModelViewer::reload()
{
	QString error;
	if (!Mesh::load(m_path, &m_model, &error)) {
		m_model = Mesh::Model();
		m_info->setText(tr("Could not read the model: %1").arg(error));
	} else {
		const QVector3D size = m_model.max - m_model.min;
		m_info->setText(tr("%n triangle(s)", nullptr, int(m_model.triangles.size())) + QStringLiteral(" · ") + tr("%n vertex(es)", nullptr, int(m_model.vertices.size()))
			+ QStringLiteral(" · %1 × %2 × %3 · ").arg(size.x(), 0, 'g', 4).arg(size.y(), 0, 'g', 4).arg(size.z(), 0, 'g', 4)
			+ tr("shape only: materials and textures are not shown"));
	}
	static_cast<ModelCanvas *>(m_canvas)->changed();
}

// ---------------------------------------------------------------------------
// DXF drawings
// ---------------------------------------------------------------------------

namespace {

class DrawingCanvas : public QWidget
{
public:
	DrawingCanvas(const Dxf::Drawing *d, QWidget *parent)
		: QWidget(parent)
		, m_d(d)
	{
		setMinimumSize(200, 200);
		setCursor(Qt::OpenHandCursor);
	}
	QSet<QString> hidden;
	void fit()
	{
		m_scale = 0;
		update();
	}
	// Drawing units → widget pixels, y up.
	QTransform transform()
	{
		if (m_scale <= 0) {
			const QRectF b = m_d->bounds.isValid() ? m_d->bounds : QRectF(0, 0, 1, 1);
			m_scale = 0.92 * qMin(width() / qMax(1e-9, b.width()), height() / qMax(1e-9, b.height()));
			m_center = b.center();
		}
		QTransform t;
		t.translate(width() / 2.0, height() / 2.0);
		t.scale(m_scale, -m_scale);
		t.translate(-m_center.x(), -m_center.y());
		return t;
	}
	void paintTo(QPainter &p, const QTransform &t, const QColor &background, const QColor &foreground)
	{
		p.fillRect(p.viewport(), background);
		p.setRenderHint(QPainter::Antialiasing);
		p.setTransform(t);
		Dxf::paint(p, *m_d, hidden, foreground, 1.0 / t.m11());
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		paintTo(p, transform(), palette().color(QPalette::Base), palette().color(QPalette::Text));
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_last = e->position();
		setCursor(Qt::ClosedHandCursor);
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!(e->buttons() & Qt::LeftButton)) {
			return;
		}
		const QPointF d = e->position() - m_last;
		m_last = e->position();
		m_center -= QPointF(d.x() / m_scale, -d.y() / m_scale);
		update();
	}
	void mouseReleaseEvent(QMouseEvent *) override { setCursor(Qt::OpenHandCursor); }
	void mouseDoubleClickEvent(QMouseEvent *) override { fit(); }
	void wheelEvent(QWheelEvent *e) override
	{
		// Zoom about the mouse: the point under it stays put.
		const QTransform before = transform();
		const QPointF at = before.inverted().map(e->position());
		m_scale *= e->angleDelta().y() > 0 ? 1.2 : 1 / 1.2;
		const QPointF moved = transform().map(at);
		m_center += QPointF((moved.x() - e->position().x()) / m_scale, -(moved.y() - e->position().y()) / m_scale);
		update();
	}
	void resizeEvent(QResizeEvent *) override { fit(); }

private:
	const Dxf::Drawing *m_d;
	double m_scale = 0;
	QPointF m_center;
	QPointF m_last;
};

} // namespace

DrawingViewer::DrawingViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new DrawingCanvas(&m_drawing, this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Fit"), tr("The whole drawing (double-click)")), &QToolButton::clicked, this, [canvas] { canvas->fit(); });
	connect(toolButton(this, bar, tr("Export…"), tr("Save as SVG or PNG")), &QToolButton::clicked, this, &DrawingViewer::exportAs);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	bar->addWidget(m_info, 1);
	layout->addLayout(bar);
	auto *split = new QSplitter(this);
	split->addWidget(m_canvas);
	m_layers = new QListWidget(split);
	m_layers->setToolTip(tr("Tick to show or hide a layer"));
	split->setSizes({ 900, 180 });
	layout->addWidget(split, 1);
	connect(m_layers, &QListWidget::itemChanged, this, [canvas](QListWidgetItem *item) {
		if (item->checkState() == Qt::Checked) {
			canvas->hidden.remove(item->text());
		} else {
			canvas->hidden.insert(item->text());
		}
		canvas->update();
	});
	reload();
}

QString DrawingViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void DrawingViewer::reload()
{
	QString error;
	if (!Dxf::load(m_path, &m_drawing, &error)) {
		m_drawing = Dxf::Drawing();
		m_info->setText(tr("Could not read the drawing: %1").arg(error));
	} else {
		QStringList skipped;
		for (auto it = m_drawing.skipped.cbegin(); it != m_drawing.skipped.cend(); ++it) {
			skipped << QStringLiteral("%1 %2").arg(it.value()).arg(it.key());
		}
		m_info->setText(tr("%n entity(ies)", nullptr, int(m_drawing.entities.size())) + QStringLiteral(" · %1 × %2").arg(m_drawing.bounds.width(), 0, 'g', 6).arg(m_drawing.bounds.height(), 0, 'g', 6)
			+ (skipped.isEmpty() ? QString() : QStringLiteral(" · ") + tr("not drawn: %1").arg(skipped.join(QStringLiteral(", ")))));
	}
	m_layers->clear();
	for (const QString &layer : std::as_const(m_drawing.layers)) {
		auto *item = new QListWidgetItem(layer, m_layers);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Checked);
	}
	static_cast<DrawingCanvas *>(m_canvas)->fit();
}

void DrawingViewer::exportAs()
{
	auto *canvas = static_cast<DrawingCanvas *>(m_canvas);
	QString filter;
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Drawing"), QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".svg"),
		tr("SVG (*.svg);;PNG image (*.png)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	// The whole drawing, 2000 pixels on its long side, black on white.
	const QRectF b = m_drawing.bounds.isValid() ? m_drawing.bounds : QRectF(0, 0, 1, 1);
	const double scale = 2000 / qMax(b.width(), b.height());
	const QSize size(qMax(1, int(b.width() * scale)) + 40, qMax(1, int(b.height() * scale)) + 40);
	QTransform t;
	t.translate(20, size.height() - 20);
	t.scale(scale, -scale);
	t.translate(-b.left(), -b.top());
	if (path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive) || filter.contains(QLatin1String("PNG"))) {
		QImage image(size, QImage::Format_RGB32);
		QPainter p(&image);
		p.setViewport(image.rect());
		canvas->paintTo(p, t, Qt::white, Qt::black);
		p.end();
		if (!image.save(path, "PNG")) {
			QMessageBox::warning(this, tr("Export"), tr("Could not save %1").arg(QDir::toNativeSeparators(path)));
		}
		return;
	}
	QSvgGenerator svg;
	svg.setFileName(path);
	svg.setSize(size);
	svg.setViewBox(QRect(QPoint(), size));
	svg.setTitle(QFileInfo(m_path).fileName());
	QPainter p(&svg);
	p.setViewport(QRect(QPoint(), size));
	canvas->paintTo(p, t, Qt::white, Qt::black);
}

// ---------------------------------------------------------------------------
// Sound: waveform and trimming
// ---------------------------------------------------------------------------

namespace {

class WaveCanvas : public QWidget
{
public:
	explicit WaveCanvas(QWidget *parent)
		: QWidget(parent)
	{
		setMinimumHeight(160);
		setCursor(Qt::IBeamCursor);
	}
	QList<float> peaks;
	double seconds = 0;
	double from = 0, to = 0; // the chosen part
	std::function<void()> selectionChanged;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), palette().color(QPalette::Base));
		if (seconds > 0 && to > from) {
			p.fillRect(QRectF(from / seconds * width(), 0, (to - from) / seconds * width(), height()), QColor(61, 109, 242, 70));
		}
		const double mid = height() / 2.0;
		p.setPen(QColor(0x5c, 0xc8, 0x8f));
		for (int x = 0; x < width() && !peaks.isEmpty(); ++x) {
			const float v = peaks.at(qMin(int(peaks.size()) - 1, int(qint64(x) * peaks.size() / qMax(1, width()))));
			p.drawLine(QPointF(x + 0.5, mid - v * mid * 0.95), QPointF(x + 0.5, mid + v * mid * 0.95));
		}
		p.setPen(QColor(255, 255, 255, 40));
		p.drawLine(QPointF(0, mid), QPointF(width(), mid));
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_anchor = time(e->position().x());
		from = to = m_anchor;
		update();
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (e->buttons() & Qt::LeftButton) {
			const double t = time(e->position().x());
			from = qMin(m_anchor, t);
			to = qMax(m_anchor, t);
			update();
			if (selectionChanged) {
				selectionChanged();
			}
		}
	}

private:
	double time(double x) const { return qBound(0.0, x / qMax(1, width()) * seconds, seconds); }
	double m_anchor = 0;
};

} // namespace

WaveformView::WaveformView(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new WaveCanvas(this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Cut Out Selection…"), tr("Save the chosen part as a new file")), &QToolButton::clicked, this, [this, canvas] {
		MediaTools::trimDialog(this, m_path, canvas->from, canvas->to > canvas->from ? canvas->to : canvas->seconds);
	});
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_info, 1);
	layout->addLayout(bar);
	layout->addWidget(m_canvas, 1);
	canvas->selectionChanged = [this, canvas] {
		m_info->setText(tr("Selected %1 – %2 (%3)").arg(Audio::timeText(canvas->from), Audio::timeText(canvas->to), Audio::timeText(canvas->to - canvas->from)));
	};
	reload();
}

QString WaveformView::title() const
{
	return tr("%1 (waveform)").arg(QFileInfo(m_path).fileName());
}

void WaveformView::setPeaks(const QList<float> &peaks, double seconds)
{
	auto *canvas = static_cast<WaveCanvas *>(m_canvas);
	canvas->peaks = peaks;
	canvas->seconds = seconds;
	canvas->from = canvas->to = 0;
	canvas->update();
	m_info->setText(tr("%1 long · drag across the waveform to choose a part").arg(Audio::timeText(seconds)));
}

void WaveformView::reload()
{
	if (suffixOf(m_path) == QLatin1String("wav")) {
		QFile f(m_path);
		Audio::Wav wav;
		QString error;
		if (!f.open(QIODevice::ReadOnly) || f.size() > 2LL * 1024 * 1024 * 1024 || !Audio::readWav(f.readAll(), &wav, &error)) {
			m_info->setText(tr("Could not read the sound: %1").arg(error.isEmpty() ? f.errorString() : error));
			return;
		}
		setPeaks(Audio::peaks(wav, 4000), wav.seconds());
		return;
	}
	const QString ffmpeg = Env::findTool(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) {
		m_info->setText(tr("Other formats than WAV need ffmpeg (brew install ffmpeg, winget install ffmpeg, apt install ffmpeg)."));
		return;
	}
	m_info->setText(tr("Reading the sound with ffmpeg…"));
	auto *process = new QProcess(this);
	QPointer<WaveformView> self(this);
	connect(process, &QProcess::finished, this, [self, process](int code) {
		process->deleteLater();
		if (!self) {
			return;
		}
		const QByteArray pcm = process->readAllStandardOutput();
		if (code != 0 || pcm.isEmpty()) {
			self->m_info->setText(tr("ffmpeg could not read it: %1").arg(QString::fromUtf8(process->readAllStandardError()).trimmed().section(QLatin1Char('\n'), -1)));
			return;
		}
		self->setPeaks(Audio::peaksFromPcm16(pcm, 4000), pcm.size() / 2 / 8000.0);
	});
	process->start(ffmpeg, Audio::ffmpegDecodeArguments(m_path));
}

void MediaTools::trimDialog(QWidget *parent, const QString &path, double from, double to)
{
	const bool wav = suffixOf(path) == QLatin1String("wav");
	const QString ffmpeg = Env::findTool(QStringLiteral("ffmpeg"));
	if (!wav && ffmpeg.isEmpty()) {
		QMessageBox::information(parent, QCoreApplication::translate("Viewers", "Trim"),
			QCoreApplication::translate("Viewers", "Cutting %1 needs ffmpeg (brew install ffmpeg, winget install ffmpeg, apt install ffmpeg). WAV files are cut by RYTE itself.")
				.arg(QFileInfo(path).fileName()));
		return;
	}
	QDialog dialog(parent);
	dialog.setWindowTitle(QCoreApplication::translate("Viewers", "Trim %1").arg(QFileInfo(path).fileName()));
	auto *form = new QFormLayout(&dialog);
	auto *start = new QLineEdit(Audio::timeText(from), &dialog);
	auto *end = new QLineEdit(to >= 0 ? Audio::timeText(to) : QString(), &dialog);
	end->setPlaceholderText(QCoreApplication::translate("Viewers", "to the end, like 1:30.5"));
	auto *exact = new QCheckBox(QCoreApplication::translate("Viewers", "Exact cut (re-encodes; slower). Off: cuts at the nearest keyframe without quality loss."), &dialog);
	form->addRow(QCoreApplication::translate("Viewers", "From"), start);
	form->addRow(QCoreApplication::translate("Viewers", "To"), end);
	if (!wav) {
		form->addRow(exact);
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	double a = 0, b = 1e12;
	if (!Audio::parseTime(start->text(), &a) || (!end->text().trimmed().isEmpty() && !Audio::parseTime(end->text(), &b)) || b <= a) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), QCoreApplication::translate("Viewers", "The times are not valid (use 62.5, 1:02.5 or 0:01:02.5; the end after the start)."));
		return;
	}
	const QFileInfo fi(path);
	const QString out = QFileDialog::getSaveFileName(parent, QCoreApplication::translate("Viewers", "Save the Part As"),
		fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(" (part).") + fi.suffix());
	if (out.isEmpty()) {
		return;
	}
	if (QFileInfo(out).absoluteFilePath() == fi.absoluteFilePath()) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), QCoreApplication::translate("Viewers", "Choose a different file: the original is kept."));
		return;
	}
	if (wav) {
		QFile f(path);
		Audio::Wav w;
		QString error;
		if (!f.open(QIODevice::ReadOnly) || !Audio::readWav(f.readAll(), &w, &error)) {
			QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), error);
			return;
		}
		saveText(parent, out, Audio::writeWav(Audio::cut(w, a, qMin(b, w.seconds()))));
		return;
	}
	QProcess process;
	QProgressDialog progress(QCoreApplication::translate("Viewers", "Cutting with ffmpeg…"), QCoreApplication::translate("Viewers", "Cancel"), 0, 0, parent);
	progress.setWindowModality(Qt::WindowModal);
	QObject::connect(&progress, &QProgressDialog::canceled, &process, &QProcess::kill);
	QObject::connect(&process, &QProcess::finished, &progress, &QProgressDialog::reset);
	process.start(ffmpeg, Audio::ffmpegTrimArguments(path, out, a, b >= 1e12 ? 1e9 : b, exact->isChecked()));
	progress.exec();
	process.waitForFinished(-1);
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"),
			QCoreApplication::translate("Viewers", "ffmpeg failed: %1").arg(QString::fromUtf8(process.readAllStandardError()).trimmed().right(400)));
	}
}
