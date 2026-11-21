#pragma once

// The document editor's pieces shared by its files: the page view and helpers.
#include "office/document/DocumentEditor.h"

#include "office/document/DocxIO.h"
#include "office/common/EditorKit.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextEdit>
#include <QTextList>
#include <QTextTable>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>
#include <memory>

// A text edit that looks like a page: the viewport is exactly an A4 page wide (at 96 dpi), white,
// centred on the editor background, with 1-inch margins inside it. Only viewport margins change on
// resize, so laying out the page never touches the document.
class DocPageEdit : public QTextEdit
{
public:
	explicit DocPageEdit(QWidget *parent) : QTextEdit(parent)
	{
		setLineWrapMode(QTextEdit::WidgetWidth);
		document()->setDocumentMargin(kMargin);
		setAcceptRichText(true);
		setTabStopDistance(48);
		setFrameShape(QFrame::NoFrame);
		setAutoFillBackground(true);
		QPalette pal = palette();
		const QColor around = pal.color(QPalette::Window);
		pal.setColor(QPalette::Window, around.darker(around.lightness() > 128 ? 108 : 60));
		setPalette(pal);
		QPalette page = viewport()->palette();
		page.setColor(QPalette::Base, Qt::white);
		page.setColor(QPalette::Text, QColor(0x1f, 0x1f, 0x1f));
		viewport()->setPalette(page);
		viewport()->setAutoFillBackground(true);
		viewport()->setBackgroundRole(QPalette::Base);
	}
	static constexpr int kPageWidth = 794; // 210 mm
	static constexpr int kMargin = 72;	   // 1 inch around the text

protected:
	void resizeEvent(QResizeEvent *e) override
	{
		const int bar = verticalScrollBar()->isVisible() ? verticalScrollBar()->width() : 0;
		const int free = width() - bar - kPageWidth;
		const int left = qMax(0, free / 2);
		const int right = qMax(0, free - left);
		setViewportMargins(left, 12, right, 0);
		QTextEdit::resizeEvent(e);
	}
};

namespace DocParts {

inline QString styleLabel(const QString &id)
{
	if (id == QLatin1String("normal")) return QCoreApplication::translate("DocumentEditor", "Normal");
	if (id == QLatin1String("title")) return QCoreApplication::translate("DocumentEditor", "Title");
	if (id == QLatin1String("quote")) return QCoreApplication::translate("DocumentEditor", "Quote");
	if (id == QLatin1String("code")) return QCoreApplication::translate("DocumentEditor", "Code");
	if (id.startsWith(QLatin1Char('h'))) return QCoreApplication::translate("DocumentEditor", "Heading %1").arg(id.mid(1));
	return id;
}

// The editor writes the page margin into the root frame; files must not keep it.
inline void stripPageMargins(QTextDocument *doc)
{
	QTextFrameFormat f = doc->rootFrame()->frameFormat();
	f.setLeftMargin(0);
	f.setTopMargin(0);
	f.setBottomMargin(0);
	doc->rootFrame()->setFrameFormat(f);
}

} // namespace DocParts
