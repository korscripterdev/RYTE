// Document editor › the toolbar and its menus.
#include "office/document/DocumentEditor.h"

#include "office/common/EditorKit.h"
#include "office/document/DocumentEditorParts.h"
#include "office/document/DocxIO.h"

#include <QAction>
#include <QComboBox>
#include <QDateTime>
#include <QFileInfo>
#include <QFontComboBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextList>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>
#include <memory>

using namespace DocParts;

void DocumentEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	QMenu *exportMenu = EditorKit::menuButton(bar, tr("Export"), tr("Save a copy as another format"));
	EditorKit::add(exportMenu, tr("Word Document (.docx)…"), [this] { exportAs(); });
	EditorKit::add(exportMenu, tr("PDF…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export PDF"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".pdf"), tr("PDF (*.pdf)"));
		QString error;
		if (!path.isEmpty() && !DocxIO::saveAs(*m_edit->document(), path, &error)) {
			EditorKit::showError(this, tr("Export"), error);
		}
	});
	EditorKit::add(exportMenu, tr("Other Formats…"), [this] { exportAs(); });
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_edit->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] { m_edit->redo(); });
	bar->addSeparator();

	m_style = new QComboBox(bar);
	for (const QString &id : DocxIO::styleIds()) {
		m_style->addItem(styleLabel(id), id);
	}
	m_style->setToolTip(tr("Paragraph style"));
	bar->addWidget(m_style);
	connect(m_style, &QComboBox::activated, this, [this](int i) {
		if (m_updating) {
			return;
		}
		QTextCursor c = m_edit->textCursor();
		const int start = c.selectionStart(), end = c.selectionEnd();
		c.beginEditBlock();
		QTextBlock b = m_edit->document()->findBlock(start);
		const QTextBlock last = m_edit->document()->findBlock(end);
		while (b.isValid()) {
			DocxIO::applyStyle(m_edit->document(), b.position(), m_style->itemData(i).toString());
			if (b == last) {
				break;
			}
			b = b.next();
		}
		c.endEditBlock();
		m_edit->setFocus();
	});

	m_font = new QFontComboBox(bar);
	m_font->setMaximumWidth(170);
	m_font->setToolTip(tr("Font"));
	bar->addWidget(m_font);
	connect(m_font, &QFontComboBox::textActivated, this, [this](const QString &family) {
		QTextCharFormat f;
		f.setFontFamilies({ family });
		mergeFormat(f);
	});
	m_size = new QComboBox(bar);
	m_size->setEditable(true);
	for (int s : { 8, 9, 10, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 72 }) {
		if (m_size->findText(QString::number(s)) < 0) {
			m_size->addItem(QString::number(s));
		}
	}
	m_size->setMaximumWidth(64);
	m_size->setToolTip(tr("Font size (points)"));
	bar->addWidget(m_size);
	connect(m_size, &QComboBox::textActivated, this, [this](const QString &text) {
		const double pt = text.toDouble();
		if (pt > 0 && pt <= 400) {
			QTextCharFormat f;
			f.setFontPointSize(pt);
			mergeFormat(f);
		}
	});
	bar->addSeparator();

	const auto fontButton = [&](const QString &text, const QString &tip, auto apply) {
		QToolButton *b = EditorKit::button(bar, text, tip, nullptr, true);
		connect(b, &QToolButton::clicked, this, [this, apply](bool on) {
			QTextCharFormat f;
			apply(f, on);
			mergeFormat(f);
		});
		return b;
	};
	m_bold = fontButton(QStringLiteral("B"), tr("Bold (Ctrl+B)"), [](QTextCharFormat &f, bool on) { f.setFontWeight(on ? QFont::Bold : QFont::Normal); });
	m_italic = fontButton(QStringLiteral("I"), tr("Italic (Ctrl+I)"), [](QTextCharFormat &f, bool on) { f.setFontItalic(on); });
	m_underline = fontButton(QStringLiteral("U"), tr("Underline (Ctrl+U)"), [](QTextCharFormat &f, bool on) { f.setFontUnderline(on); });
	m_strike = fontButton(QStringLiteral("S"), tr("Strikethrough"), [](QTextCharFormat &f, bool on) { f.setFontStrikeOut(on); });
	QFont bf = m_bold->font();
	bf.setBold(true);
	m_bold->setFont(bf);
	QFont itf = m_italic->font();
	itf.setItalic(true);
	m_italic->setFont(itf);
	QFont uf = m_underline->font();
	uf.setUnderline(true);
	m_underline->setFont(uf);
	QFont sf = m_strike->font();
	sf.setStrikeOut(true);
	m_strike->setFont(sf);
	for (auto pair : { qMakePair(m_bold, QKeySequence::Bold), qMakePair(m_italic, QKeySequence::Italic), qMakePair(m_underline, QKeySequence::Underline) }) {
		auto *a = new QAction(this);
		a->setShortcut(pair.second);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		QToolButton *b = pair.first;
		connect(a, &QAction::triggered, b, [b] { b->click(); });
		addAction(a);
	}
	m_color = EditorKit::button(bar, tr("Color"), tr("Text colour"), [this] {
		const QColor c = EditorKit::pickColor(this, m_edit->currentCharFormat().foreground().color(), tr("Text Colour"));
		if (c.isValid()) {
			QTextCharFormat f;
			f.setForeground(c);
			mergeFormat(f);
			EditorKit::setSwatch(m_color, c);
		}
	});
	EditorKit::setSwatch(m_color, Qt::black);
	m_highlight = EditorKit::button(bar, tr("Highlight"), tr("Highlight colour (cancel to remove)"), [this] {
		const QColor c = EditorKit::pickColor(this, QColor(255, 240, 120), tr("Highlight"));
		QTextCharFormat f;
		if (c.isValid()) {
			f.setBackground(c);
		} else {
			f.setBackground(Qt::NoBrush);
		}
		mergeFormat(f);
	});
	QMenu *more = EditorKit::menuButton(bar, tr("Aa"), tr("More text formatting"));
	EditorKit::add(more, tr("Superscript"), [this] {
		QTextCharFormat f;
		f.setVerticalAlignment(m_edit->currentCharFormat().verticalAlignment() == QTextCharFormat::AlignSuperScript ? QTextCharFormat::AlignNormal : QTextCharFormat::AlignSuperScript);
		mergeFormat(f);
	});
	EditorKit::add(more, tr("Subscript"), [this] {
		QTextCharFormat f;
		f.setVerticalAlignment(m_edit->currentCharFormat().verticalAlignment() == QTextCharFormat::AlignSubScript ? QTextCharFormat::AlignNormal : QTextCharFormat::AlignSubScript);
		mergeFormat(f);
	});
	EditorKit::add(more, tr("UPPERCASE"), [this] {
		QTextCursor c = m_edit->textCursor();
		if (c.hasSelection()) {
			c.insertText(c.selectedText().toUpper());
		}
	});
	EditorKit::add(more, tr("lowercase"), [this] {
		QTextCursor c = m_edit->textCursor();
		if (c.hasSelection()) {
			c.insertText(c.selectedText().toLower());
		}
	});
	EditorKit::add(more, tr("Clear Formatting"), [this] {
		QTextCursor c = m_edit->textCursor();
		if (!c.hasSelection()) {
			c.select(QTextCursor::BlockUnderCursor);
		}
		c.setCharFormat(QTextCharFormat());
	});
	bar->addSeparator();

	const auto alignButton = [&](const QString &text, const QString &tip, Qt::Alignment a) {
		EditorKit::iconButton(bar, text, tip, [this, a] { m_edit->setAlignment(a); });
	};
	alignButton(QStringLiteral("align-left"), tr("Align left"), Qt::AlignLeft | Qt::AlignAbsolute);
	alignButton(QStringLiteral("align-center"), tr("Centre"), Qt::AlignHCenter);
	alignButton(QStringLiteral("align-right"), tr("Align right"), Qt::AlignRight | Qt::AlignAbsolute);
	alignButton(QStringLiteral("align-justify"), tr("Justify"), Qt::AlignJustify);
	QMenu *lists = EditorKit::menuButton(bar, tr("Lists"), tr("Bulleted and numbered lists"));
	EditorKit::add(lists, tr("Bullets •"), [this] { setList(QTextListFormat::ListDisc); });
	EditorKit::add(lists, tr("Bullets ◦"), [this] { setList(QTextListFormat::ListCircle); });
	EditorKit::add(lists, tr("Bullets ▪"), [this] { setList(QTextListFormat::ListSquare); });
	EditorKit::add(lists, tr("Numbers 1. 2. 3."), [this] { setList(QTextListFormat::ListDecimal); });
	EditorKit::add(lists, tr("Letters a. b. c."), [this] { setList(QTextListFormat::ListLowerAlpha); });
	EditorKit::add(lists, tr("Letters A. B. C."), [this] { setList(QTextListFormat::ListUpperAlpha); });
	EditorKit::add(lists, tr("Roman i. ii. iii."), [this] { setList(QTextListFormat::ListLowerRoman); });
	lists->addSeparator();
	EditorKit::add(lists, tr("No List"), [this] { setList(0); });
	EditorKit::iconButton(bar, QStringLiteral("indent-decrease"), tr("Decrease indent"), [this] { indent(-1); });
	EditorKit::iconButton(bar, QStringLiteral("indent-increase"), tr("Increase indent"), [this] { indent(1); });
	QMenu *spacing = EditorKit::menuButton(bar, tr("Spacing"), tr("Line spacing"));
	for (const auto &v : { qMakePair(QStringLiteral("1.0"), 100.0), qMakePair(QStringLiteral("1.15"), 115.0), qMakePair(QStringLiteral("1.5"), 150.0),
			 qMakePair(QStringLiteral("2.0"), 200.0), qMakePair(QStringLiteral("3.0"), 300.0) }) {
		const double h = v.second;
		EditorKit::add(spacing, v.first, [this, h] {
			QTextCursor c = m_edit->textCursor();
			QTextBlockFormat f;
			f.setLineHeight(h, QTextBlockFormat::ProportionalHeight);
			c.mergeBlockFormat(f);
		});
	}
	spacing->addSeparator();
	EditorKit::add(spacing, tr("Space Before and After…"), [this] {
		QTextBlockFormat cur = m_edit->textCursor().blockFormat();
		QList<EditorKit::Field> fields { { tr("Before"), cur.topMargin(), 0, 200, 0, tr(" px") }, { tr("After"), cur.bottomMargin(), 0, 200, 0, tr(" px") } };
		if (EditorKit::askNumbers(this, tr("Paragraph Spacing"), fields)) {
			QTextBlockFormat f;
			f.setTopMargin(fields[0].value);
			f.setBottomMargin(fields[1].value);
			m_edit->textCursor().mergeBlockFormat(f);
		}
	});
	bar->addSeparator();

	QMenu *insert = EditorKit::menuButton(bar, tr("Insert"), tr("Insert a table, picture, link…"));
	EditorKit::add(insert, tr("Table…"), [this] { insertTable(); });
	EditorKit::add(insert, tr("Picture…"), [this] { insertImage(); });
	EditorKit::add(insert, tr("Link…"), [this] { insertLink(); }, QKeySequence(QStringLiteral("Ctrl+K")), this);
	EditorKit::add(insert, tr("Page Break"), [this] {
		QTextCursor c = m_edit->textCursor();
		QTextBlockFormat f = c.blockFormat();
		f.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
		c.insertBlock(f);
	}, QKeySequence(QStringLiteral("Ctrl+Return")), this);
	EditorKit::add(insert, tr("Horizontal Line"), [this] { m_edit->textCursor().insertHtml(QStringLiteral("<hr>")); });
	EditorKit::add(insert, tr("Date and Time"), [this] { m_edit->textCursor().insertText(QLocale().toString(QDateTime::currentDateTime(), QLocale::LongFormat)); });
	EditorKit::add(insert, tr("Special Character…"), [this] {
		bool ok = false;
		const QStringList chars { QStringLiteral("©"), QStringLiteral("®"), QStringLiteral("™"), QStringLiteral("§"), QStringLiteral("¶"), QStringLiteral("†"),
			QStringLiteral("‡"), QStringLiteral("•"), QStringLiteral("…"), QStringLiteral("—"), QStringLiteral("–"), QStringLiteral("±"), QStringLiteral("×"),
			QStringLiteral("÷"), QStringLiteral("≠"), QStringLiteral("≤"), QStringLiteral("≥"), QStringLiteral("∞"), QStringLiteral("°"), QStringLiteral("€"),
			QStringLiteral("£"), QStringLiteral("¥"), QStringLiteral("₩"), QStringLiteral("→"), QStringLiteral("←"), QStringLiteral("✓"), QStringLiteral("★") };
		const QString c = QInputDialog::getItem(this, tr("Special Character"), tr("Character"), chars, 0, false, &ok);
		if (ok) {
			m_edit->textCursor().insertText(c);
		}
	});
	QMenu *table = EditorKit::menuButton(bar, tr("Table"), tr("Rows, columns and cells of the table at the cursor"));
	EditorKit::add(table, tr("Insert Row Above"), [this] { tableCommand(QStringLiteral("rowAbove")); });
	EditorKit::add(table, tr("Insert Row Below"), [this] { tableCommand(QStringLiteral("rowBelow")); });
	EditorKit::add(table, tr("Insert Column Left"), [this] { tableCommand(QStringLiteral("colLeft")); });
	EditorKit::add(table, tr("Insert Column Right"), [this] { tableCommand(QStringLiteral("colRight")); });
	table->addSeparator();
	EditorKit::add(table, tr("Delete Row"), [this] { tableCommand(QStringLiteral("deleteRow")); });
	EditorKit::add(table, tr("Delete Column"), [this] { tableCommand(QStringLiteral("deleteCol")); });
	EditorKit::add(table, tr("Delete Table"), [this] { tableCommand(QStringLiteral("deleteTable")); });
	table->addSeparator();
	EditorKit::add(table, tr("Merge Cells"), [this] { tableCommand(QStringLiteral("merge")); });
	EditorKit::add(table, tr("Split Cell"), [this] { tableCommand(QStringLiteral("split")); });
	EditorKit::add(table, tr("Cell Colour…"), [this] { tableCommand(QStringLiteral("color")); });
	bar->addSeparator();
	EditorKit::button(bar, tr("Find"), tr("Find and replace (Ctrl+F)"), [this] {
		m_findBar->setVisible(!m_findBar->isVisible());
		if (m_findBar->isVisible()) {
			m_find->setFocus();
		}
	});
}
