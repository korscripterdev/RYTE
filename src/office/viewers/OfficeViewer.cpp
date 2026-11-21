// Office documents read-only: text, tables, sheets and slides; export to Markdown, HTML or CSV.
#include "office/viewers/Viewers.h"

#include "office/viewers/ViewerKit.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

using namespace ViewerKit;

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
