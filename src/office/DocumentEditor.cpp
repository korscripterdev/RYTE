#include "office/DocumentEditor.h"

#include "office/DocxIO.h"
#include "office/EditorKit.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QLocale>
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

namespace {

QString styleLabel(const QString &id)
{
	if (id == QLatin1String("normal")) return QCoreApplication::translate("DocumentEditor", "Normal");
	if (id == QLatin1String("title")) return QCoreApplication::translate("DocumentEditor", "Title");
	if (id == QLatin1String("quote")) return QCoreApplication::translate("DocumentEditor", "Quote");
	if (id == QLatin1String("code")) return QCoreApplication::translate("DocumentEditor", "Code");
	if (id.startsWith(QLatin1Char('h'))) return QCoreApplication::translate("DocumentEditor", "Heading %1").arg(id.mid(1));
	return id;
}

// The editor writes the page margin into the root frame; files must not keep it.
void stripPageMargins(QTextDocument *doc)
{
	QTextFrameFormat f = doc->rootFrame()->frameFormat();
	f.setLeftMargin(0);
	f.setTopMargin(0);
	f.setBottomMargin(0);
	doc->rootFrame()->setFrameFormat(f);
}

} // namespace

bool DocumentEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("docx"), QStringLiteral("docm"), QStringLiteral("dotx"), QStringLiteral("doc"), QStringLiteral("hwp"),
		QStringLiteral("hwpx"), QStringLiteral("odt"), QStringLiteral("rtf") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

bool DocumentEditor::createEmpty(const QString &path, QString *error)
{
	QTextDocument doc;
	return DocxIO::save(doc, path, error);
}

DocumentEditor::DocumentEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_edit = new DocPageEdit(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	// Find and replace.
	m_findBar = new QWidget(this);
	auto *fb = new QHBoxLayout(m_findBar);
	fb->setContentsMargins(8, 4, 8, 4);
	m_find = new QLineEdit(m_findBar);
	m_find->setPlaceholderText(tr("Find"));
	m_replace = new QLineEdit(m_findBar);
	m_replace->setPlaceholderText(tr("Replace with"));
	auto *next = new QToolButton(m_findBar);
	next->setText(tr("Next"));
	auto *prev = new QToolButton(m_findBar);
	prev->setText(tr("Previous"));
	auto *one = new QToolButton(m_findBar);
	one->setText(tr("Replace"));
	auto *all = new QToolButton(m_findBar);
	all->setText(tr("Replace All"));
	auto *close = new QToolButton(m_findBar);
	close->setText(QStringLiteral("✕"));
	for (QToolButton *b : { next, prev, one, all, close }) {
		b->setAutoRaise(true);
	}
	fb->addWidget(m_find, 2);
	fb->addWidget(prev);
	fb->addWidget(next);
	fb->addWidget(m_replace, 2);
	fb->addWidget(one);
	fb->addWidget(all);
	fb->addWidget(close);
	m_findBar->hide();
	layout->addWidget(m_findBar);
	connect(next, &QToolButton::clicked, this, [this] { findNext(false); });
	connect(prev, &QToolButton::clicked, this, [this] { findNext(true); });
	connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(false); });
	connect(one, &QToolButton::clicked, this, &DocumentEditor::replaceOne);
	connect(all, &QToolButton::clicked, this, &DocumentEditor::replaceAll);
	connect(close, &QToolButton::clicked, m_findBar, &QWidget::hide);

	layout->addWidget(m_edit, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);

	connect(m_edit, &QTextEdit::cursorPositionChanged, this, &DocumentEditor::updateControls);
	connect(m_edit, &QTextEdit::currentCharFormatChanged, this, &DocumentEditor::updateControls);
	connect(m_edit->document(), &QTextDocument::contentsChanged, this, &DocumentEditor::updateStatus);
	connect(m_edit->document(), &QTextDocument::modificationChanged, this, &EditorTab::modificationChanged);

	auto *findAction = new QAction(this);
	findAction->setShortcut(QKeySequence::Find);
	findAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	connect(findAction, &QAction::triggered, this, [this] {
		m_findBar->show();
		m_find->setText(m_edit->textCursor().selectedText());
		m_find->setFocus();
		m_find->selectAll();
	});
	addAction(findAction);
	reload();
}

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
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] { m_edit->undo(); });
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] { m_edit->redo(); });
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
		EditorKit::button(bar, text, tip, [this, a] { m_edit->setAlignment(a); });
	};
	alignButton(QStringLiteral("⯇"), tr("Align left"), Qt::AlignLeft | Qt::AlignAbsolute);
	alignButton(QStringLiteral("≡"), tr("Centre"), Qt::AlignHCenter);
	alignButton(QStringLiteral("⯈"), tr("Align right"), Qt::AlignRight | Qt::AlignAbsolute);
	alignButton(QStringLiteral("☰"), tr("Justify"), Qt::AlignJustify);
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
	EditorKit::button(bar, QStringLiteral("⇤"), tr("Decrease indent"), [this] { indent(-1); });
	EditorKit::button(bar, QStringLiteral("⇥"), tr("Increase indent"), [this] { indent(1); });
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

QString DocumentEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool DocumentEditor::isModified() const
{
	return m_edit->document()->isModified();
}

void DocumentEditor::reload()
{
	QStringList warnings;
	QString error;
	m_updating = true;
	QTextDocument *doc = m_edit->document();
	// Documents use the system's text font (the editor's own font is the code font).
	QFont base = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
	base.setPointSizeF(11);
	doc->setDefaultFont(base);
	m_edit->setFont(base);
	const bool exists = QFileInfo::exists(m_path);
	if (exists && !DocxIO::open(m_path, doc, &warnings, &m_nativeSave, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
		doc->clear();
	} else {
		QStringList notes = warnings;
		if (!m_nativeSave) {
			notes.prepend(tr("RYTE cannot write .%1 files: saving asks for a new file (DOCX keeps the most).").arg(QFileInfo(m_path).suffix().toLower()));
		}
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	doc->setModified(false);
	doc->clearUndoRedoStacks();
	m_updating = false;
	updateControls();
	updateStatus();
}

bool DocumentEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Document"), QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName()
				+ QStringLiteral(".docx"),
			tr("Word Document (*.docx);;OpenDocument Text (*.odt);;HTML (*.html);;Markdown (*.md);;Text (*.txt)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool DocumentEditor::saveAs(const QString &path)
{
	std::unique_ptr<QTextDocument> copy(m_edit->document()->clone());
	stripPageMargins(copy.get());
	QString error;
	if (!DocxIO::saveAs(*copy, path, &error)) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix != QLatin1String("pdf")) {
		m_path = path;
		m_nativeSave = suffix != QLatin1String("odt"); // ODT is written by Qt but read back as text only
		m_edit->document()->setModified(false);
		m_notice->hide();
		emit titleChanged();
	}
	return true;
}

void DocumentEditor::exportAs()
{
	const QString path = EditorKit::saveFileName(this, tr("Export Document"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".docx"),
		tr("Word Document (*.docx);;PDF (*.pdf);;OpenDocument Text (*.odt);;HTML (*.html);;Markdown (*.md);;Text (*.txt)"));
	if (path.isEmpty()) {
		return;
	}
	std::unique_ptr<QTextDocument> copy(m_edit->document()->clone());
	stripPageMargins(copy.get());
	QString error;
	if (!DocxIO::saveAs(*copy, path, &error)) {
		EditorKit::showError(this, tr("Export"), error);
	}
}

void DocumentEditor::mergeFormat(const QTextCharFormat &format)
{
	QTextCursor c = m_edit->textCursor();
	if (!c.hasSelection()) {
		c.select(QTextCursor::WordUnderCursor);
	}
	c.mergeCharFormat(format);
	m_edit->mergeCurrentCharFormat(format);
	m_edit->setFocus();
}

void DocumentEditor::updateControls()
{
	if (m_updating) {
		return;
	}
	m_updating = true;
	const QTextCharFormat f = m_edit->currentCharFormat();
	m_bold->setChecked(f.fontWeight() >= QFont::DemiBold);
	m_italic->setChecked(f.fontItalic());
	m_underline->setChecked(f.fontUnderline());
	m_strike->setChecked(f.fontStrikeOut());
	const QStringList families = f.fontFamilies().toStringList();
	m_font->setCurrentFont(QFont(families.isEmpty() ? m_edit->document()->defaultFont().family() : families.first()));
	const double pt = f.fontPointSize() > 0 ? f.fontPointSize() : m_edit->document()->defaultFont().pointSizeF();
	m_size->setEditText(QString::number(pt, 'g', 4));
	const int s = m_style->findData(DocxIO::styleOf(m_edit->document(), m_edit->textCursor().position()));
	m_style->setCurrentIndex(qMax(0, s));
	EditorKit::setSwatch(m_color, f.foreground().style() == Qt::NoBrush ? QColor(Qt::black) : f.foreground().color());
	m_updating = false;
}

void DocumentEditor::updateStatus()
{
	const QString text = m_edit->document()->toPlainText();
	static const QRegularExpression words(QStringLiteral("[\\p{L}\\p{N}]+(?:['’][\\p{L}]+)?"));
	int count = 0;
	auto it = words.globalMatch(text);
	while (it.hasNext()) {
		it.next();
		++count;
	}
	// Pages: the laid-out height over the text height of an A4 page (297 mm less margins).
	const double pageText = 1123 - 2 * DocPageEdit::kMargin;
	const int pages = qMax(1, int(std::ceil((m_edit->document()->size().height() - 2 * DocPageEdit::kMargin) / pageText)));
	m_status->setText(tr("%n word(s)", nullptr, count) + QStringLiteral(" · ") + tr("%n character(s)", nullptr, int(text.size())) + QStringLiteral(" · ")
		+ tr("about %n page(s)", nullptr, pages));
}

void DocumentEditor::setList(int style)
{
	QTextCursor c = m_edit->textCursor();
	c.beginEditBlock();
	if (style == 0) {
		if (QTextList *list = c.currentList()) {
			QTextBlock b = m_edit->document()->findBlock(c.selectionStart());
			const QTextBlock last = m_edit->document()->findBlock(c.selectionEnd());
			while (b.isValid()) {
				list->remove(b);
				QTextCursor bc(b);
				QTextBlockFormat f = bc.blockFormat();
				f.setIndent(0);
				bc.setBlockFormat(f);
				if (b == last) {
					break;
				}
				b = b.next();
			}
		}
	} else if (QTextList *list = c.currentList()) {
		QTextListFormat f = list->format();
		f.setStyle(QTextListFormat::Style(style));
		list->setFormat(f);
	} else {
		QTextListFormat f;
		f.setStyle(QTextListFormat::Style(style));
		f.setIndent(1);
		c.createList(f);
	}
	c.endEditBlock();
}

void DocumentEditor::indent(int delta)
{
	QTextCursor c = m_edit->textCursor();
	if (QTextList *list = c.currentList()) {
		QTextListFormat f = list->format();
		const int level = qBound(1, f.indent() + delta, 9);
		if (level == f.indent()) {
			return;
		}
		// A deeper level is a list of its own, as in Word.
		f.setIndent(level);
		const QTextListFormat::Style styles[3] = { QTextListFormat::ListDisc, QTextListFormat::ListCircle, QTextListFormat::ListSquare };
		if (f.style() == QTextListFormat::ListDisc || f.style() == QTextListFormat::ListCircle || f.style() == QTextListFormat::ListSquare) {
			f.setStyle(styles[(level - 1) % 3]);
		}
		c.beginEditBlock();
		list->remove(c.block());
		c.createList(f);
		c.endEditBlock();
		return;
	}
	QTextBlockFormat f = c.blockFormat();
	f.setLeftMargin(qMax(0.0, f.leftMargin() + delta * 48));
	c.setBlockFormat(f);
}

void DocumentEditor::insertTable()
{
	QList<EditorKit::Field> fields { { tr("Rows"), 3, 1, 500 }, { tr("Columns"), 3, 1, 63 } };
	if (!EditorKit::askNumbers(this, tr("Insert Table"), fields)) {
		return;
	}
	QTextTableFormat tf;
	tf.setBorder(1);
	tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
	tf.setBorderBrush(QColor(0x99, 0x99, 0x99));
	tf.setBorderCollapse(true);
	tf.setCellPadding(4);
	tf.setCellSpacing(0);
	tf.setWidth(QTextLength(QTextLength::PercentageLength, 100));
	m_edit->textCursor().insertTable(int(fields[0].value), int(fields[1].value), tf);
}

void DocumentEditor::insertImage()
{
	const QString file = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QFileInfo(m_path).absolutePath(), tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.svg)"));
	if (file.isEmpty()) {
		return;
	}
	QImageReader reader(file);
	const QImage image = reader.read();
	if (image.isNull()) {
		EditorKit::showError(this, tr("Insert Picture"), reader.errorString());
		return;
	}
	const QString name = QStringLiteral("docx-media/%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(QFileInfo(file).fileName());
	m_edit->document()->addResource(QTextDocument::ImageResource, QUrl(name), image);
	QTextImageFormat f;
	f.setName(name);
	const double maxWidth = DocPageEdit::kPageWidth - 2 * DocPageEdit::kMargin;
	const double scale = image.width() > maxWidth ? maxWidth / image.width() : 1.0;
	f.setWidth(image.width() * scale);
	f.setHeight(image.height() * scale);
	m_edit->textCursor().insertImage(f);
}

void DocumentEditor::insertLink()
{
	QTextCursor c = m_edit->textCursor();
	bool ok = false;
	const QString url = QInputDialog::getText(this, tr("Insert Link"), tr("Address (https://…)"), QLineEdit::Normal, c.charFormat().anchorHref(), &ok).trimmed();
	if (!ok) {
		return;
	}
	QTextCharFormat f;
	if (url.isEmpty()) {
		f.setAnchor(false);
		f.setAnchorHref(QString());
		f.setFontUnderline(false);
		f.setForeground(QBrush());
	} else {
		f.setAnchor(true);
		f.setAnchorHref(url);
		f.setFontUnderline(true);
		f.setForeground(QColor(0x05, 0x63, 0xc1));
	}
	if (!c.hasSelection()) {
		c.insertText(url, f);
		return;
	}
	c.mergeCharFormat(f);
}

void DocumentEditor::tableCommand(const QString &command)
{
	QTextCursor c = m_edit->textCursor();
	QTextTable *table = c.currentTable();
	if (!table) {
		m_status->setText(tr("Put the cursor in a table first"));
		return;
	}
	const QTextTableCell cell = table->cellAt(c);
	if (command == QLatin1String("rowAbove")) {
		table->insertRows(cell.row(), 1);
	} else if (command == QLatin1String("rowBelow")) {
		table->insertRows(cell.row() + cell.rowSpan(), 1);
	} else if (command == QLatin1String("colLeft")) {
		table->insertColumns(cell.column(), 1);
	} else if (command == QLatin1String("colRight")) {
		table->insertColumns(cell.column() + cell.columnSpan(), 1);
	} else if (command == QLatin1String("deleteRow")) {
		table->rows() > 1 ? table->removeRows(cell.row(), 1) : table->removeRows(0, table->rows());
	} else if (command == QLatin1String("deleteCol")) {
		table->columns() > 1 ? table->removeColumns(cell.column(), 1) : table->removeColumns(0, table->columns());
	} else if (command == QLatin1String("deleteTable")) {
		table->removeRows(0, table->rows());
	} else if (command == QLatin1String("merge")) {
		table->mergeCells(c);
	} else if (command == QLatin1String("split")) {
		table->splitCell(cell.row(), cell.column(), 1, 1);
	} else if (command == QLatin1String("color")) {
		const QColor color = EditorKit::pickColor(this, cell.format().background().color(), tr("Cell Colour"));
		if (color.isValid()) {
			int r0, c0, nr, nc;
			c.selectedTableCells(&r0, &nr, &c0, &nc);
			if (nr <= 0) {
				r0 = cell.row();
				c0 = cell.column();
				nr = nc = 1;
			}
			for (int r = r0; r < r0 + nr; ++r) {
				for (int col = c0; col < c0 + nc; ++col) {
					QTextTableCell tc = table->cellAt(r, col);
					QTextCharFormat f = tc.format();
					f.setBackground(color);
					tc.setFormat(f);
				}
			}
		}
	}
}

void DocumentEditor::findNext(bool backwards)
{
	if (m_find->text().isEmpty()) {
		return;
	}
	QTextDocument::FindFlags flags;
	if (backwards) {
		flags |= QTextDocument::FindBackward;
	}
	if (!m_edit->find(m_find->text(), flags)) {
		QTextCursor c = m_edit->textCursor();
		c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
		m_edit->setTextCursor(c);
		if (!m_edit->find(m_find->text(), flags)) {
			m_status->setText(tr("\"%1\" was not found").arg(m_find->text()));
		}
	}
}

void DocumentEditor::replaceOne()
{
	QTextCursor c = m_edit->textCursor();
	if (c.hasSelection() && c.selectedText() == m_find->text()) {
		c.insertText(m_replace->text());
	}
	findNext(false);
}

void DocumentEditor::replaceAll()
{
	if (m_find->text().isEmpty()) {
		return;
	}
	QTextCursor c(m_edit->document());
	c.beginEditBlock();
	int n = 0;
	QTextCursor hit = m_edit->document()->find(m_find->text(), 0);
	while (!hit.isNull()) {
		hit.insertText(m_replace->text());
		++n;
		hit = m_edit->document()->find(m_find->text(), hit);
	}
	c.endEditBlock();
	m_status->setText(tr("Replaced %n time(s)", nullptr, n));
}

// ---- Scripting -------------------------------------------------------------------------------

QJsonObject DocumentEditor::scriptState(const QJsonObject &query) const
{
	const QTextDocument *doc = m_edit->document();
	QJsonObject out { { "kind", scriptKind() }, { "path", m_path }, { "paragraphs", doc->blockCount() }, { "characters", int(doc->characterCount()) } };
	const QString format = query.value(QStringLiteral("format")).toString(QStringLiteral("text"));
	if (format == QLatin1String("html")) {
		out.insert(QStringLiteral("html"), doc->toHtml());
	} else if (format == QLatin1String("markdown")) {
		out.insert(QStringLiteral("markdown"), doc->toMarkdown());
	} else {
		out.insert(QStringLiteral("text"), doc->toPlainText());
	}
	const QTextCursor c = m_edit->textCursor();
	out.insert(QStringLiteral("selection"), QJsonObject { { "start", c.selectionStart() }, { "end", c.selectionEnd() }, { "text", c.selectedText() } });
	return out;
}

// Operations: [{ "op": "insertText", "text", "at"? }, { "op": "replace", "find", "with", "all"? },
// { "op": "appendParagraph", "text", "style"? }, { "op": "setHtml", "html" }, { "op": "setMarkdown", "markdown" },
// { "op": "style", "paragraph", "style" }, { "op": "format", "start", "end", "bold"?, "italic"?, "underline"?, "color"?, "size"? }]
bool DocumentEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	const QJsonArray ops = operations.value(QStringLiteral("operations")).toArray();
	QTextDocument *doc = m_edit->document();
	// Check everything first, so a bad operation changes nothing.
	for (const QJsonValue &v : ops) {
		const QString op = v.toObject().value(QStringLiteral("op")).toString();
		static const QStringList known { QStringLiteral("insertText"), QStringLiteral("replace"), QStringLiteral("appendParagraph"), QStringLiteral("setHtml"),
			QStringLiteral("setMarkdown"), QStringLiteral("style"), QStringLiteral("format") };
		if (!known.contains(op)) {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
	}
	QTextCursor c(doc);
	c.beginEditBlock();
	int changed = 0;
	for (const QJsonValue &v : ops) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		if (op == QLatin1String("insertText")) {
			QTextCursor at(doc);
			at.setPosition(qBound(0, o.value(QStringLiteral("at")).toInt(doc->characterCount() - 1), doc->characterCount() - 1));
			at.insertText(o.value(QStringLiteral("text")).toString());
		} else if (op == QLatin1String("replace")) {
			const QString find = o.value(QStringLiteral("find")).toString();
			if (find.isEmpty()) {
				continue;
			}
			QTextCursor hit = doc->find(find, 0);
			while (!hit.isNull()) {
				hit.insertText(o.value(QStringLiteral("with")).toString());
				++changed;
				if (!o.value(QStringLiteral("all")).toBool(true)) {
					break;
				}
				hit = doc->find(find, hit);
			}
		} else if (op == QLatin1String("appendParagraph")) {
			QTextCursor end(doc);
			end.movePosition(QTextCursor::End);
			if (!doc->toPlainText().isEmpty()) {
				end.insertBlock();
			}
			end.insertText(o.value(QStringLiteral("text")).toString());
			const QString style = o.value(QStringLiteral("style")).toString();
			if (DocxIO::styleIds().contains(style)) {
				DocxIO::applyStyle(doc, end.position(), style);
			}
		} else if (op == QLatin1String("setHtml")) {
			c.select(QTextCursor::Document);
			c.insertFragment(QTextDocumentFragment::fromHtml(o.value(QStringLiteral("html")).toString(), doc));
		} else if (op == QLatin1String("setMarkdown")) {
			c.select(QTextCursor::Document);
			c.insertFragment(QTextDocumentFragment::fromMarkdown(o.value(QStringLiteral("markdown")).toString()));
		} else if (op == QLatin1String("style")) {
			const QTextBlock b = doc->findBlockByNumber(o.value(QStringLiteral("paragraph")).toInt());
			if (b.isValid() && DocxIO::styleIds().contains(o.value(QStringLiteral("style")).toString())) {
				DocxIO::applyStyle(doc, b.position(), o.value(QStringLiteral("style")).toString());
			}
		} else if (op == QLatin1String("format")) {
			QTextCursor r(doc);
			r.setPosition(qBound(0, o.value(QStringLiteral("start")).toInt(), doc->characterCount() - 1));
			r.setPosition(qBound(0, o.value(QStringLiteral("end")).toInt(), doc->characterCount() - 1), QTextCursor::KeepAnchor);
			QTextCharFormat f;
			if (o.contains(QStringLiteral("bold"))) f.setFontWeight(o.value(QStringLiteral("bold")).toBool() ? QFont::Bold : QFont::Normal);
			if (o.contains(QStringLiteral("italic"))) f.setFontItalic(o.value(QStringLiteral("italic")).toBool());
			if (o.contains(QStringLiteral("underline"))) f.setFontUnderline(o.value(QStringLiteral("underline")).toBool());
			if (o.contains(QStringLiteral("size"))) f.setFontPointSize(qBound(1.0, o.value(QStringLiteral("size")).toDouble(), 400.0));
			if (QColor(o.value(QStringLiteral("color")).toString()).isValid()) f.setForeground(QColor(o.value(QStringLiteral("color")).toString()));
			r.mergeCharFormat(f);
		}
		++changed;
	}
	c.endEditBlock();
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
