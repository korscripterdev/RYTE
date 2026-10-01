#include "pdf/PdfViewer.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/FileActions.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGraphicsEffect>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfSearchModel>
#include <QPdfView>
#include <QScrollBar>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

namespace {

constexpr int kThumbWidth = 116;

QToolButton *barButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(16, 16));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	return b;
}

// Dark pages: draws the view inverted. The view's background is set to the
// inverse of the theme color, so after inverting it matches the IDE again.
class InvertEffect : public QGraphicsEffect
{
public:
	using QGraphicsEffect::QGraphicsEffect;

protected:
	void draw(QPainter *painter) override
	{
		QPoint offset;
		const QPixmap source = sourcePixmap(Qt::DeviceCoordinates, &offset, QGraphicsEffect::NoPad);
		QImage image = source.toImage();
		image.invertPixels(QImage::InvertRgb);
		painter->save();
		painter->setWorldTransform(QTransform());
		painter->drawImage(offset, image);
		painter->restore();
	}
};

QColor inverted(const QColor &c)
{
	return QColor(255 - c.red(), 255 - c.green(), 255 - c.blue(), c.alpha());
}

} // namespace

PdfViewer::PdfViewer(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Toolbar.
	auto *bar = new QWidget(this);
	auto *barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(8, 6, 8, 6);
	barLayout->setSpacing(4);
	m_thumbButton = barButton(QStringLiteral("thumbnails"), tr("Page Thumbnails"), bar);
	m_thumbButton->setCheckable(true);
	m_thumbButton->setChecked(Settings::boolValue("pdf.showThumbnails"));
	m_prev = barButton(QStringLiteral("chevron-up"), tr("Previous Page (Page Up)"), bar);
	m_next = barButton(QStringLiteral("chevron-down"), tr("Next Page (Page Down)"), bar);
	m_pageField = new QLineEdit(bar);
	m_pageField->setFixedWidth(52);
	m_pageField->setAlignment(Qt::AlignCenter);
	m_pageField->setToolTip(tr("Go to page"));
	m_pageCount = new QLabel(bar);
	m_pageCount->setObjectName(QStringLiteral("Muted"));
	auto *zoomOut = barButton(QStringLiteral("zoom-out"), tr("Zoom Out (Ctrl+-)"), bar);
	m_zoomButton = new QToolButton(bar);
	m_zoomButton->setAutoRaise(true);
	m_zoomButton->setPopupMode(QToolButton::InstantPopup);
	m_zoomButton->setMinimumWidth(84);
	m_zoomButton->setToolTip(tr("Zoom"));
	auto *zoomIn = barButton(QStringLiteral("zoom-in"), tr("Zoom In (Ctrl++)"), bar);
	m_find = new QLineEdit(bar);
	m_find->setPlaceholderText(tr("Find in document"));
	m_find->setClearButtonEnabled(true);
	m_find->setFixedWidth(220);
	m_findCount = new QLabel(bar);
	m_findCount->setObjectName(QStringLiteral("Muted"));
	auto *findPrevButton = barButton(QStringLiteral("chevron-up"), tr("Previous Match (Shift+Enter)"), bar);
	auto *findNextButton = barButton(QStringLiteral("chevron-down"), tr("Next Match (Enter)"), bar);
	auto *external = barButton(QStringLiteral("external"), tr("Open in System Viewer"), bar);
	barLayout->addWidget(m_thumbButton);
	barLayout->addSpacing(6);
	barLayout->addWidget(m_prev);
	barLayout->addWidget(m_next);
	barLayout->addWidget(m_pageField);
	barLayout->addWidget(m_pageCount);
	barLayout->addStretch();
	barLayout->addWidget(zoomOut);
	barLayout->addWidget(m_zoomButton);
	barLayout->addWidget(zoomIn);
	barLayout->addStretch();
	barLayout->addWidget(m_find);
	barLayout->addWidget(m_findCount);
	barLayout->addWidget(findPrevButton);
	barLayout->addWidget(findNextButton);
	barLayout->addSpacing(6);
	barLayout->addWidget(external);
	layout->addWidget(bar);

	auto *zoomMenu = new QMenu(m_zoomButton);
	zoomMenu->addAction(RYTE_THEME.icon(QStringLiteral("fit-width")), tr("Fit Width"), this, [this] { applyZoomMode(QStringLiteral("fitWidth")); });
	zoomMenu->addAction(RYTE_THEME.icon(QStringLiteral("fit-page")), tr("Fit Page"), this, [this] { applyZoomMode(QStringLiteral("fitPage")); });
	zoomMenu->addSeparator();
	for (int percent : { 50, 75, 100, 125, 150, 200, 300, 400 }) {
		zoomMenu->addAction(QStringLiteral("%1%").arg(percent), this, [this, percent] {
			m_view->setZoomMode(QPdfView::ZoomMode::Custom);
			m_view->setZoomFactor(percent / 100.0);
		});
	}
	m_zoomButton->setMenu(zoomMenu);

	m_document = new QPdfDocument(this);
	m_search = new QPdfSearchModel(this);
	m_search->setDocument(m_document);

	m_split = new QSplitter(Qt::Horizontal, this);
	m_thumbnails = new QListWidget(m_split);
	m_thumbnails->setObjectName(QStringLiteral("PdfThumbnails"));
	m_thumbnails->setViewMode(QListView::IconMode);
	m_thumbnails->setFlow(QListView::TopToBottom);
	m_thumbnails->setWrapping(false);
	m_thumbnails->setMovement(QListView::Static);
	m_thumbnails->setResizeMode(QListView::Adjust);
	m_thumbnails->setIconSize(QSize(kThumbWidth, int(kThumbWidth * 1.42)));
	m_thumbnails->setSpacing(6);
	m_thumbnails->setUniformItemSizes(true);
	m_thumbnails->setFrameShape(QFrame::NoFrame);
	m_thumbnails->setMinimumWidth(kThumbWidth + 40);
	m_thumbnails->setMaximumWidth(kThumbWidth + 90);
	m_view = new QPdfView(m_split);
	m_view->setDocument(m_document);
	m_view->setSearchModel(m_search);
	m_view->setPageMode(QPdfView::PageMode::MultiPage);
	m_view->setFrameShape(QFrame::NoFrame);
	m_view->viewport()->installEventFilter(this);
	m_view->viewport()->setContextMenuPolicy(Qt::CustomContextMenu);
	m_split->addWidget(m_thumbnails);
	m_split->addWidget(m_view);
	m_split->setStretchFactor(1, 1);
	m_split->setSizes({ kThumbWidth + 50, 900 });
	m_thumbnails->setVisible(m_thumbButton->isChecked());
	layout->addWidget(m_split, 1);

	m_error = new QLabel(this);
	m_error->setAlignment(Qt::AlignCenter);
	m_error->setObjectName(QStringLiteral("Muted"));
	m_error->hide();
	layout->addWidget(m_error, 1);

	m_thumbnailTimer = new QTimer(this);
	m_thumbnailTimer->setInterval(0);
	connect(m_thumbnailTimer, &QTimer::timeout, this, &PdfViewer::renderSomeThumbnails);

	QPdfPageNavigator *nav = m_view->pageNavigator();
	connect(nav, &QPdfPageNavigator::currentPageChanged, this, [this](int page) {
		updatePageLabel();
		if (page >= 0 && page < m_thumbnails->count()) {
			const QSignalBlocker block(m_thumbnails);
			m_thumbnails->setCurrentRow(page);
		}
	});
	connect(m_thumbnails, &QListWidget::currentRowChanged, this, &PdfViewer::goToPage);
	connect(m_thumbButton, &QToolButton::toggled, m_thumbnails, &QWidget::setVisible);
	connect(m_prev, &QToolButton::clicked, this, [this] { goToPage(m_view->pageNavigator()->currentPage() - 1); });
	connect(m_next, &QToolButton::clicked, this, [this] { goToPage(m_view->pageNavigator()->currentPage() + 1); });
	connect(m_pageField, &QLineEdit::returnPressed, this, [this] {
		bool ok = false;
		const int page = m_pageField->text().trimmed().toInt(&ok);
		if (ok) {
			goToPage(page - 1);
		} else {
			// Printed page labels such as "iv".
			const int index = m_document->pageIndexForLabel(m_pageField->text().trimmed());
			if (index >= 0) {
				goToPage(index);
			}
		}
		m_view->setFocus();
	});
	connect(zoomOut, &QToolButton::clicked, this, [this] { zoomBy(1 / 1.2); });
	connect(zoomIn, &QToolButton::clicked, this, [this] { zoomBy(1.2); });
	connect(m_view, &QPdfView::zoomFactorChanged, this, &PdfViewer::updateZoomLabel);
	connect(m_view, &QPdfView::zoomModeChanged, this, &PdfViewer::updateZoomLabel);
	connect(m_find, &QLineEdit::textChanged, this, [this](const QString &text) {
		m_findIndex = -1;
		m_search->setSearchString(text);
		updateFindLabel();
	});
	connect(m_search, &QPdfSearchModel::countChanged, this, [this] {
		if (m_findIndex < 0 && m_search->count() > 0) {
			findNext(false); // jump to the first match as soon as there is one
		}
		updateFindLabel();
	});
	connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(false); });
	connect(findPrevButton, &QToolButton::clicked, this, [this] { findNext(true); });
	connect(findNextButton, &QToolButton::clicked, this, [this] { findNext(false); });
	m_find->installEventFilter(this);
	connect(external, &QToolButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_path)); });
	connect(m_view->viewport(), &QWidget::customContextMenuRequested, this, &PdfViewer::showContextMenu);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &PdfViewer::applyTheme);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("pdf."))) {
			applyTheme();
		}
	});

	applyTheme();
	if (load()) {
		applyZoomMode(Settings::stringValue("pdf.zoomMode"));
	}
}

QString PdfViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

bool PdfViewer::load()
{
	m_document->close();
	m_document->setPassword(m_password);
	QPdfDocument::Error error = m_document->load(m_path);
	// Protected documents: ask for the password until it is right or cancelled.
	while (error == QPdfDocument::Error::IncorrectPassword) {
		bool ok = false;
		const QString password = QInputDialog::getText(this, tr("Password Required"),
			tr("%1 is protected. Enter the password to open it:").arg(QFileInfo(m_path).fileName()), QLineEdit::Password, QString(), &ok);
		if (!ok) {
			break;
		}
		m_password = password;
		m_document->setPassword(password);
		error = m_document->load(m_path);
	}
	const bool ok = error == QPdfDocument::Error::None;
	m_split->setVisible(ok);
	m_error->setVisible(!ok);
	if (!ok) {
		m_error->setText(error == QPdfDocument::Error::IncorrectPassword ? tr("This PDF is protected with a password.")
																		  : tr("This PDF could not be opened."));
		return false;
	}
	m_pageCount->setText(QStringLiteral("/ %1").arg(m_document->pageCount()));
	buildThumbnails();
	updatePageLabel();
	return true;
}

void PdfViewer::reload()
{
	const int page = m_view->pageNavigator()->currentPage();
	if (load()) {
		goToPage(page);
	}
}

void PdfViewer::goToPage(int page)
{
	if (m_document->pageCount() <= 0) {
		return;
	}
	page = qBound(0, page, m_document->pageCount() - 1);
	m_view->pageNavigator()->jump(page, QPointF(), m_view->pageNavigator()->currentZoom());
	updatePageLabel();
}

void PdfViewer::showFind()
{
	m_find->setFocus();
	m_find->selectAll();
}

void PdfViewer::resetZoom()
{
	applyZoomMode(QStringLiteral("fitWidth"));
}

void PdfViewer::applyZoomMode(const QString &mode)
{
	if (mode == QLatin1String("fitPage")) {
		m_view->setZoomMode(QPdfView::ZoomMode::FitInView);
	} else if (mode == QLatin1String("actual")) {
		m_view->setZoomMode(QPdfView::ZoomMode::Custom);
		m_view->setZoomFactor(1.0);
	} else {
		m_view->setZoomMode(QPdfView::ZoomMode::FitToWidth);
	}
	updateZoomLabel();
}

void PdfViewer::zoomBy(qreal factor)
{
	const qreal current = m_view->zoomFactor();
	m_view->setZoomMode(QPdfView::ZoomMode::Custom);
	m_view->setZoomFactor(qBound(0.1, current * factor, 8.0));
}

void PdfViewer::updateZoomLabel()
{
	switch (m_view->zoomMode()) {
	case QPdfView::ZoomMode::FitToWidth:
		m_zoomButton->setText(tr("Fit Width"));
		break;
	case QPdfView::ZoomMode::FitInView:
		m_zoomButton->setText(tr("Fit Page"));
		break;
	default:
		m_zoomButton->setText(QStringLiteral("%1%").arg(qRound(m_view->zoomFactor() * 100)));
		break;
	}
}

void PdfViewer::updatePageLabel()
{
	const int page = m_view->pageNavigator()->currentPage();
	if (!m_pageField->hasFocus()) {
		m_pageField->setText(QString::number(page + 1));
	}
	m_prev->setEnabled(page > 0);
	m_next->setEnabled(page + 1 < m_document->pageCount());
}

void PdfViewer::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	const bool dark = Settings::boolValue("pdf.darkPages") && t.dark;
	const QColor background = t.color("background");
	// QPdfView paints the space around pages with the palette's Dark role.
	QPalette palette = m_view->palette();
	palette.setColor(QPalette::Dark, dark ? inverted(background) : background);
	m_view->setPalette(palette);
	m_view->viewport()->setGraphicsEffect(dark ? new InvertEffect(m_view->viewport()) : nullptr);
	const int gap = Settings::intValue("pdf.pageGap");
	m_view->setPageSpacing(gap);
	m_view->setDocumentMargins(QMargins(gap, gap, gap, gap));
	m_thumbnails->setStyleSheet(QStringLiteral(
		"QListWidget#PdfThumbnails { background: %1; border: none; }"
		"QListWidget#PdfThumbnails::item { color: %2; border-radius: %4px; padding: 4px; }"
		"QListWidget#PdfThumbnails::item:selected { background: %3; color: %2; }")
									.arg(t.color("surface").name(), t.color("textMuted").name(), t.color("selection").name())
									.arg(t.radiusSmall));
	m_view->viewport()->update();
}

void PdfViewer::buildThumbnails()
{
	m_thumbnailTimer->stop();
	m_thumbnails->clear();
	QPixmap placeholder(m_thumbnails->iconSize());
	placeholder.fill(RYTE_THEME.theme().color("surfaceAlt"));
	for (int i = 0; i < m_document->pageCount(); ++i) {
		auto *item = new QListWidgetItem(QIcon(placeholder), m_document->pageLabel(i).isEmpty() ? QString::number(i + 1) : m_document->pageLabel(i));
		item->setTextAlignment(Qt::AlignHCenter);
		m_thumbnails->addItem(item);
	}
	// Render a few pages per event loop turn so big documents open at once.
	m_nextThumbnail = 0;
	m_thumbnailTimer->start();
}

void PdfViewer::renderSomeThumbnails()
{
	const qreal dpr = devicePixelRatioF();
	for (int n = 0; n < 3 && m_nextThumbnail < m_document->pageCount(); ++n, ++m_nextThumbnail) {
		const QSizeF points = m_document->pagePointSize(m_nextThumbnail);
		if (points.isEmpty()) {
			continue;
		}
		const QSize size(int(kThumbWidth * dpr), int(kThumbWidth * dpr * points.height() / points.width()));
		// Pages render on a transparent background; put them on paper like the main view.
		QImage image(size, QImage::Format_RGB32);
		image.fill(Qt::white);
		{
			QPainter painter(&image);
			painter.drawImage(0, 0, m_document->render(m_nextThumbnail, size));
		}
		if (Settings::boolValue("pdf.darkPages") && RYTE_THEME.theme().dark) {
			image.invertPixels(QImage::InvertRgb);
		}
		image.setDevicePixelRatio(dpr);
		if (QListWidgetItem *item = m_thumbnails->item(m_nextThumbnail)) {
			item->setIcon(QIcon(QPixmap::fromImage(image)));
		}
	}
	if (m_nextThumbnail >= m_document->pageCount()) {
		m_thumbnailTimer->stop();
	}
}

void PdfViewer::findNext(bool backwards)
{
	const int count = m_search->count();
	if (count <= 0) {
		updateFindLabel();
		return;
	}
	m_findIndex = m_findIndex < 0 ? (backwards ? count - 1 : 0) : (m_findIndex + (backwards ? -1 : 1) + count) % count;
	m_view->setCurrentSearchResultIndex(m_findIndex);
	const QPdfLink link = m_search->resultAtIndex(m_findIndex);
	m_view->pageNavigator()->jump(link.page(), link.location(), m_view->pageNavigator()->currentZoom());
	updateFindLabel();
}

void PdfViewer::updateFindLabel()
{
	if (m_find->text().isEmpty()) {
		m_findCount->clear();
		return;
	}
	const int count = m_search->count();
	m_findCount->setText(count == 0 ? tr("No results") : QStringLiteral("%1/%2").arg(qMax(0, m_findIndex) + 1).arg(count));
}

void PdfViewer::showContextMenu(const QPoint &pos)
{
	QMenu menu(this);
	const int page = m_view->pageNavigator()->currentPage();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Page Text"), this, [this, page] {
		QApplication::clipboard()->setText(m_document->getAllText(page).text());
	});
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("fit-width")), tr("Fit Width") + QStringLiteral("\tCtrl+0"), this, [this] { applyZoomMode(QStringLiteral("fitWidth")); });
	menu.addAction(RYTE_THEME.icon(QStringLiteral("fit-page")), tr("Fit Page"), this, [this] { applyZoomMode(QStringLiteral("fitPage")); });
	menu.addAction(tr("Actual Size (100%)"), this, [this] { applyZoomMode(QStringLiteral("actual")); });
	QAction *dark = menu.addAction(tr("Dark Pages"));
	dark->setCheckable(true);
	dark->setChecked(Settings::boolValue("pdf.darkPages"));
	dark->setEnabled(RYTE_THEME.theme().dark);
	connect(dark, &QAction::toggled, this, [](bool on) { Settings::setValue(QStringLiteral("pdf.darkPages"), on); });
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(m_view->viewport()->mapToGlobal(pos));
}

bool PdfViewer::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_view->viewport() && event->type() == QEvent::Wheel) {
		auto *wheel = static_cast<QWheelEvent *>(event);
		if (wheel->modifiers() & Qt::ControlModifier) {
			const qreal steps = wheel->angleDelta().y() / 120.0;
			if (steps != 0) {
				zoomBy(std::pow(1.15, steps));
			}
			return true;
		}
	}
	if (watched == m_find && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ShiftModifier)) {
			findNext(true);
			return true;
		}
		if (key->key() == Qt::Key_Escape) {
			m_find->clear();
			m_view->setFocus();
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}
