#include "office/document/DocumentEditor.h"
#include "office/document/DocumentEditorParts.h"

#include "office/document/DocxIO.h"
#include "office/common/EditorKit.h"

#include <QAction>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>
#include <memory>

using namespace DocParts;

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
	EditorKit::setThemeIcon(close, QStringLiteral("close"));
	close->setToolTip(tr("Close"));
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

// ---- Scripting -------------------------------------------------------------------------------

