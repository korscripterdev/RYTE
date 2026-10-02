// Peek Definition (Alt+F12), Format Selection and Organize Imports.
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Closes the peek view on Escape and opens the definition on Enter.
class PeekKeys : public QObject
{
public:
	PeekKeys(QObject *parent, std::function<void()> close, std::function<void()> open)
		: QObject(parent)
		, m_close(std::move(close))
		, m_open(std::move(open))
	{
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() == QEvent::KeyPress) {
			auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_Escape) {
				m_close();
				return true;
			}
			if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
				m_open();
				return true;
			}
		}
		return false;
	}

private:
	std::function<void()> m_close;
	std::function<void()> m_open;
};

} // namespace

void CodeEditor::peekDefinition()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("This needs a running language server"));
		return;
	}
	syncLsp();
	const QTextCursor c = textCursor();
	QPointer<CodeEditor> self(this);
	m_lsp->requestDefinition(m_filePath, c.blockNumber(), c.positionInBlock(), [self](QList<LspLocation> locations) {
		if (!self) {
			return;
		}
		if (locations.isEmpty()) {
			emit self->statusMessage(tr("No results"));
			return;
		}
		self->showPeek(locations.first().path, locations.first().line, locations.first().character);
	});
}

void CodeEditor::closePeek()
{
	if (m_peek) {
		m_peek->deleteLater();
		m_peek = nullptr;
	}
	setFocus();
}

void CodeEditor::showPeek(const QString &path, int line, int column)
{
	closePeek();
	// The text: an open editor's (with unsaved edits), else the file on disk.
	QString text;
	const LanguageDef *language = nullptr;
	for (CodeEditor *other : openEditors()) {
		if (other != this && QFileInfo(other->filePath()) == QFileInfo(path)) {
			text = other->toPlainText();
			language = &other->language();
			break;
		}
	}
	if (QFileInfo(path) == QFileInfo(m_filePath)) {
		text = toPlainText();
		language = m_lang;
	}
	if (!language) {
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			emit statusMessage(tr("Could not read %1").arg(QFileInfo(path).fileName()));
			return;
		}
		text = QString::fromUtf8(f.read(8 * 1024 * 1024));
		language = &Languages::forFile(path);
	}
	const Theme &t = RYTE_THEME.theme();
	auto *frame = new QFrame(this);
	frame->setObjectName(QStringLiteral("PeekView"));
	frame->setStyleSheet(QStringLiteral("QFrame#PeekView { background: %1; border-top: 2px solid %2; border-bottom: 2px solid %2; }")
							 .arg(t.color("editorBackground").name(), t.color("accent").name()));
	auto *layout = new QVBoxLayout(frame);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	auto *header = new QWidget(frame);
	auto *row = new QHBoxLayout(header);
	row->setContentsMargins(10, 3, 6, 3);
	auto *title = new QLabel(QStringLiteral("<b>%1</b>  <span style='color:%2'>%3:%4</span>")
								 .arg(QFileInfo(path).fileName().toHtmlEscaped(), t.color("textMuted").name(),
									 QDir::toNativeSeparators(path).toHtmlEscaped())
								 .arg(line + 1),
		header);
	row->addWidget(title, 1);
	auto *openButton = new QToolButton(header);
	openButton->setText(tr("Open"));
	openButton->setToolTip(tr("Open the definition (Enter)"));
	openButton->setAutoRaise(true);
	auto *closeButton = new QToolButton(header);
	closeButton->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	closeButton->setToolTip(tr("Close (Escape)"));
	closeButton->setAutoRaise(true);
	row->addWidget(openButton);
	row->addWidget(closeButton);
	layout->addWidget(header);
	auto *view = new CodeEditor(frame);
	view->setFilePath(QString());
	view->setLanguage(*language);
	view->setPlainText(text);
	view->setReadOnly(true);
	view->setMinimapVisible(false);
	view->setDecorations({ { line, [&] {
								QColor c = t.color("accent");
								c.setAlpha(45);
								return c;
							}() } },
		{});
	layout->addWidget(view, 1);
	QPointer<CodeEditor> self(this);
	const auto open = [self, path, line, column] {
		if (self) {
			emit self->definitionRequested(path, line, column);
			self->closePeek();
		}
	};
	connect(openButton, &QToolButton::clicked, frame, open);
	connect(closeButton, &QToolButton::clicked, frame, [self] {
		if (self) {
			self->closePeek();
		}
	});
	view->installEventFilter(new PeekKeys(view, [self] {
		if (self) {
			self->closePeek();
		}
	}, open));
	// Below the caret line, across the text area.
	const QRect caret = cursorRect();
	const int lineHeight = fontMetrics().lineSpacing();
	const int height = qBound(lineHeight * 6, viewport()->height() / 2, lineHeight * 18);
	int y = viewport()->geometry().top() + caret.bottom() + 2;
	if (y + height > viewport()->geometry().bottom()) {
		y = qMax(viewport()->geometry().top(), viewport()->geometry().top() + caret.top() - height - 2);
	}
	frame->setGeometry(viewport()->geometry().left(), y, viewport()->width(), height);
	frame->show();
	m_peek = frame;
	view->goToLine(line + 1, column);
	view->centerCursor();
	view->setFocus();
}

void CodeEditor::formatSelection()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Formatting needs a running language server"));
		return;
	}
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		c.select(QTextCursor::LineUnderCursor);
	}
	if (!m_lsp->hasCapability(QStringLiteral("documentRangeFormattingProvider"))) {
		emit statusMessage(tr("This language server cannot format a selection; use Format Document."));
		return;
	}
	syncLsp();
	const QTextBlock a = document()->findBlock(c.selectionStart());
	const QTextBlock b = document()->findBlock(c.selectionEnd());
	QPointer<CodeEditor> self(this);
	m_lsp->requestRangeFormatting(m_filePath, a.blockNumber(), c.selectionStart() - a.position(), b.blockNumber(), c.selectionEnd() - b.position(),
		m_tabSize, m_insertSpaces, [self](QList<LspTextEdit> edits) {
			if (self && !edits.isEmpty()) {
				self->applyEdits(edits);
				emit self->statusMessage(tr("Selection formatted"));
			}
		});
}

void CodeEditor::organizeImports()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("This needs a running language server"));
		return;
	}
	syncLsp();
	const int last = document()->blockCount() - 1;
	QPointer<CodeEditor> self(this);
	m_lsp->requestCodeActions(m_filePath, 0, 0, last, document()->lastBlock().length() - 1, {}, [self](QList<LspCodeAction> actions) {
		if (!self) {
			return;
		}
		for (const LspCodeAction &a : actions) {
			if (a.kind.startsWith(QLatin1String("source.organizeImports"))) {
				if (!a.edit.isEmpty()) {
					emit self->workspaceEditReady(a.edit);
				}
				if (!a.command.isEmpty() && self->m_lsp) {
					self->m_lsp->executeCommand(a.command);
				}
				emit self->statusMessage(tr("Imports organized"));
				return;
			}
		}
		emit self->statusMessage(tr("The language server has nothing to organize."));
	});
}
