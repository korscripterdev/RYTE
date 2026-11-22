// Presentation editor › the toolbar and its menus.
#include "office/slides/SlideEditor.h"

#include "office/common/EditorKit.h"
#include "office/slides/SlideEditorParts.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

#include <cmath>

using namespace Slides;
using namespace SlideParts;

void SlideEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	QMenu *exp = EditorKit::menuButton(bar, tr("Export"), tr("PDF, pictures, outline"));
	EditorKit::add(exp, tr("PDF…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export PDF"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".pdf"), tr("PDF (*.pdf)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	EditorKit::add(exp, tr("Slides as PNG Pictures…"), [this] { exportImages(); });
	EditorKit::add(exp, tr("Outline as Markdown…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Outline"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".md"), tr("Markdown (*.md)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	EditorKit::add(exp, tr("PowerPoint (.pptx)…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export PowerPoint"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".pptx"), tr("PowerPoint (*.pptx)"));
		QString error;
		if (!path.isEmpty() && !Slides::save(path, m_doc, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	QMenu *slide = EditorKit::menuButton(bar, tr("New Slide"), tr("A new slide after this one (Ctrl+M)"));
	for (const QString &id : layoutIds()) {
		EditorKit::add(slide, layoutLabel(id), [this, id] { addSlide(id); });
	}
	EditorKit::button(bar, tr("Text"), tr("A text box"), [this] {
		Element e;
		e.kind = Element::Text;
		e.rect = QRectF(m_doc.size.width() * 0.3, m_doc.size.height() * 0.4, m_doc.size.width() * 0.4, 80);
		e.setPlain(tr("Text"));
		addElement(e);
	});
	QMenu *shapes = EditorKit::menuButton(bar, tr("Shape"), tr("Rectangles, ellipses, arrows…"));
	for (const QString &id : { QStringLiteral("rect"), QStringLiteral("roundRect"), QStringLiteral("ellipse"), QStringLiteral("triangle"), QStringLiteral("diamond"),
			 QStringLiteral("hexagon"), QStringLiteral("rightArrow"), QStringLiteral("star5"), QStringLiteral("line") }) {
		EditorKit::add(shapes, shapeLabel(id), [this, id] {
			Element e;
			e.kind = Element::Shape;
			e.shape = id;
			e.rect = QRectF(m_doc.size.width() * 0.4, m_doc.size.height() * 0.35, 220, id == QLatin1String("line") ? 2 : 160);
			e.fill = id == QLatin1String("line") ? QColor() : QColor(0x43, 0x72, 0xc4);
			e.line = id == QLatin1String("line") ? QColor(0x40, 0x40, 0x40) : QColor();
			e.defaultColor = Qt::white;
			addElement(e);
		});
	}
	EditorKit::button(bar, tr("Picture"), tr("Insert a picture"), [this] {
		const QString file = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QFileInfo(m_path).absolutePath(), tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.webp)"));
		if (file.isEmpty()) return;
		QFile f(file);
		if (!f.open(QIODevice::ReadOnly) || f.size() > 64LL * 1024 * 1024) return;
		Element e;
		e.kind = Element::Image;
		e.image = f.readAll();
		QImage img;
		if (!img.loadFromData(e.image)) {
			EditorKit::showError(this, tr("Insert Picture"), tr("The picture could not be read"));
			return;
		}
		const double scale = qMin(1.0, qMin(m_doc.size.width() * 0.7 / img.width(), m_doc.size.height() * 0.7 / img.height()));
		e.rect = QRectF(0, 0, img.width() * scale, img.height() * scale);
		e.rect.moveCenter(QPointF(m_doc.size.width() / 2.0, m_doc.size.height() / 2.0));
		addElement(e);
	});
	bar->addSeparator();
	EditorKit::button(bar, tr("Background"), tr("This slide's background colour"), [this] {
		const QColor c = EditorKit::pickColor(this, m_doc.slides.value(m_current).background, tr("Background"));
		if (!c.isValid()) return;
		const int s = m_current;
		edit(tr("Background"), [s, c](Presentation &p) { p.slides[s].background = c; });
	});
	QMenu *theme = EditorKit::menuButton(bar, tr("Theme"), tr("Colours for every slide"));
	for (const Theme &t : themes()) {
		EditorKit::add(theme, themeLabel(t.id), [this, t] { edit(tr("Theme"), [t](Presentation &p) { applyTheme(p, t); }); });
	}
	bar->addSeparator();
	EditorKit::setThemeIcon(EditorKit::button(bar, tr("Present"), tr("Slide show from the start (F5); Shift+F5 from this slide"), [this] { present(0); }), QStringLiteral("play"), tr("Present"));
}
