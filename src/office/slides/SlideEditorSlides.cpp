// Presentation editor › slides and elements: the thumbnails, properties, adding, the slide show and
// pictures of the slides.
#include "office/slides/SlideEditor.h"

#include "office/common/EditorKit.h"
#include "office/slides/SlideEditorParts.h"

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScreen>

#include <cmath>

using namespace Slides;
using namespace SlideParts;

void SlideEditor::refreshThumbnails()
{
	m_updating = true;
	if (m_thumbs->count() != m_doc.slides.size()) {
		m_thumbs->clear();
		for (int i = 0; i < m_doc.slides.size(); ++i) {
			m_thumbs->addItem(QString::number(i + 1));
		}
	}
	for (int i = 0; i < m_doc.slides.size(); ++i) {
		m_thumbs->item(i)->setIcon(QIcon(QPixmap::fromImage(Slides::render(m_doc.slides[i], m_doc.size, 176))));
		m_thumbs->item(i)->setText(QString::number(i + 1));
	}
	m_thumbs->setCurrentRow(m_current);
	m_status->setText(tr("Slide %1 of %2").arg(m_current + 1).arg(m_doc.slides.size()));
	m_updating = false;
}

void SlideEditor::setCurrent(int slide)
{
	m_canvas->finishText();
	m_current = qBound(0, slide, int(m_doc.slides.size()) - 1);
	m_canvas->selected = -1;
	m_updating = true;
	m_thumbs->setCurrentRow(m_current);
	m_notes->setPlainText(m_doc.slides[m_current].notes);
	m_transition->setCurrentIndex(qMax(0, m_transition->findData(m_doc.slides[m_current].transition)));
	m_updating = false;
	m_status->setText(tr("Slide %1 of %2").arg(m_current + 1).arg(m_doc.slides.size()));
	m_canvas->update();
	refreshProperties();
}

void SlideEditor::selectionChanged()
{
	refreshProperties();
}

void SlideEditor::refreshProperties()
{
	m_updating = true;
	const int i = m_canvas->selected;
	const bool has = i >= 0 && m_current < m_doc.slides.size() && i < m_doc.slides[m_current].elements.size();
	for (QDoubleSpinBox *b : { m_x, m_y, m_w, m_h, m_rot, m_size }) {
		b->setEnabled(has);
	}
	if (has) {
		const Element &e = m_doc.slides[m_current].elements[i];
		m_x->setValue(e.rect.x());
		m_y->setValue(e.rect.y());
		m_w->setValue(e.rect.width());
		m_h->setValue(e.rect.height());
		m_rot->setValue(e.rotation);
		m_size->setValue(e.defaultSize);
	}
	m_updating = false;
}

void SlideEditor::addSlide(const QString &layout)
{
	const int at = m_current + 1;
	const QSize size = m_doc.size;
	const QColor bg = m_doc.slides.value(m_current).background;
	edit(tr("New Slide"), [at, layout, size, bg](Presentation &p) {
		Slide s = makeSlide(layout, size);
		s.background = bg;
		p.slides.insert(qMin(at, int(p.slides.size())), s);
	});
	setCurrent(at);
}

void SlideEditor::addElement(Element element)
{
	const int s = m_current;
	edit(tr("Insert"), [s, element](Presentation &p) { p.slides[s].elements << element; });
	m_canvas->selected = int(m_doc.slides[s].elements.size()) - 1;
	m_canvas->update();
	refreshProperties();
}

void SlideEditor::present(int from)
{
	m_canvas->finishText();
	auto *show = new SlideShow(m_doc, from);
	QScreen *screen = window()->screen();
	show->setGeometry(screen ? screen->geometry() : QRect(0, 0, 1280, 720));
	show->showFullScreen();
	show->activateWindow();
	show->setFocus();
}

void SlideEditor::exportImages()
{
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Export Slides as Pictures"), QFileInfo(m_path).absolutePath());
	if (folder.isEmpty()) {
		return;
	}
	const QString base = QFileInfo(m_path).completeBaseName();
	for (int i = 0; i < m_doc.slides.size(); ++i) {
		Slides::render(m_doc.slides[i], m_doc.size, 1920).save(QDir(folder).filePath(QStringLiteral("%1-%2.png").arg(base).arg(i + 1, 2, 10, QLatin1Char('0'))));
	}
	m_status->setText(tr("%n slide(s) saved as pictures", nullptr, int(m_doc.slides.size())));
}
