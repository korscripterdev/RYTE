// Language server decorations: semantic highlighting, inlay hints and code
// lenses. Part of CodeEditor.
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "editor/CodeHighlighter.h"
#include "theme/ThemeManager.h"

#include <QAbstractTextDocumentLayout>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QTextBlock>
#include <QTextLayout>
#include <QToolTip>

namespace {

// Theme color for a semantic token; an invalid color leaves the syntax color.
QTextCharFormat semanticFormat(const LspSemanticToken &token)
{
	const Theme &t = RYTE_THEME.theme();
	QTextCharFormat f;
	const QString &type = token.type;
	const bool readonly = token.modifiers.contains(QLatin1String("readonly"));
	if (type == QLatin1String("namespace") || type == QLatin1String("type") || type == QLatin1String("class") || type == QLatin1String("enum")
		|| type == QLatin1String("interface") || type == QLatin1String("struct") || type == QLatin1String("typeParameter") || type == QLatin1String("concept")) {
		f.setForeground(t.color("syntaxType"));
	} else if (type == QLatin1String("function") || type == QLatin1String("method")) {
		f.setForeground(t.color("syntaxFunction"));
	} else if (type == QLatin1String("macro")) {
		f.setForeground(t.color("syntaxPreprocessor"));
	} else if (type == QLatin1String("enumMember") || (type == QLatin1String("variable") && readonly && token.modifiers.contains(QLatin1String("static")))) {
		f.setForeground(t.color("syntaxConstant"));
	} else if (type == QLatin1String("parameter")) {
		f.setFontItalic(Settings::boolValue("editor.semanticHighlighting.italicParameters"));
	} else if (type == QLatin1String("property")) {
		f.setForeground(t.color("syntaxTag"));
	} else if (type == QLatin1String("decorator")) {
		f.setForeground(t.color("syntaxAnnotation"));
	} else if (type == QLatin1String("keyword") || type == QLatin1String("modifier")) {
		f.setForeground(t.color("syntaxKeyword"));
	} else if (type == QLatin1String("comment")) {
		f.setForeground(t.color("syntaxComment"));
	} else if (type == QLatin1String("string") || type == QLatin1String("regexp")) {
		f.setForeground(t.color("syntaxString"));
	} else if (type == QLatin1String("number")) {
		f.setForeground(t.color("syntaxNumber"));
	} else if (type == QLatin1String("operator")) {
		f.setForeground(t.color("syntaxOperator"));
	}
	if (token.modifiers.contains(QLatin1String("deprecated"))) {
		f.setFontStrikeOut(true);
	}
	return f;
}

QFont hintFont(const QFont &base)
{
	QFont f = base;
	if (f.pixelSize() > 0) {
		f.setPixelSize(qMax(8, int(f.pixelSize() * 0.88)));
	} else {
		f.setPointSizeF(qMax(6.0, f.pointSizeF() * 0.88));
	}
	f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
	return f;
}

} // namespace

void CodeEditor::scheduleLspDecorations()
{
	if (!m_decorationTimer.isActive()) {
		m_decorationTimer.start();
	}
}

void CodeEditor::refreshLspDecorations()
{
	if (!m_lsp || m_filePath.isEmpty()) {
		return;
	}
	requestSemanticTokens();
	requestInlayHints();
	requestCodeLenses();
}

void CodeEditor::scheduleServerHighlights()
{
	// Keep the current ones while the cursor stays inside one of them (moving within the word).
	const int pos = textCursor().position();
	for (const ServerHighlight &h : std::as_const(m_serverHighlights)) {
		if (pos >= h.range.selectionStart() && pos <= h.range.selectionEnd() && !textCursor().hasSelection()) {
			return;
		}
	}
	m_serverHighlights.clear();
	if (m_wordHighlight && m_lsp && !m_filePath.isEmpty() && m_lsp->hasCapability(QStringLiteral("documentHighlightProvider"))
		&& !textCursor().hasSelection() && m_extraCursors.isEmpty()) {
		m_highlightTimer.start();
	}
}

void CodeEditor::requestServerHighlights()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty() || textCursor().hasSelection()) {
		return;
	}
	if (m_changeTimer.isActive()) {
		// The server must have the text the positions refer to.
		m_changeTimer.stop();
		syncLsp();
	}
	const QTextCursor c = textCursor();
	const int position = c.position();
	const int serial = m_editSerial;
	QPointer<CodeEditor> self(this);
	m_lsp->requestDocumentHighlights(m_filePath, c.blockNumber(), c.positionInBlock(), [self, position, serial](QList<LspHighlight> highlights) {
		if (!self || self->m_editSerial != serial || self->textCursor().position() != position) {
			return; // the text or the cursor moved on
		}
		self->m_serverHighlights.clear();
		for (const LspHighlight &h : std::as_const(highlights)) {
			QTextCursor range(self->document());
			range.setPosition(self->positionFor(h.line, h.character));
			range.setPosition(self->positionFor(h.endLine, h.endCharacter), QTextCursor::KeepAnchor);
			if (range.hasSelection()) {
				self->m_serverHighlights << ServerHighlight { range, h.kind == 3 };
			}
		}
		self->updateExtraSelections();
	});
}

bool CodeEditor::hasServerHighlights() const
{
	return !m_serverHighlights.isEmpty();
}

void CodeEditor::clearLspDecorations()
{
	m_inlayHints.clear();
	m_codeLenses.clear();
	m_lensRects.clear();
	if (m_highlighter) {
		m_highlighter->setSemanticSpans({});
		m_highlighter->setInlayGaps({});
	}
	viewport()->update();
}

void CodeEditor::requestSemanticTokens()
{
	if (!Settings::boolValue("editor.semanticHighlighting.enabled") || !m_lsp->hasCapability(QStringLiteral("semanticTokensProvider"))) {
		if (m_highlighter) {
			m_highlighter->setSemanticSpans({});
		}
		return;
	}
	QPointer<CodeEditor> self(this);
	const int serial = m_editSerial;
	m_lsp->requestSemanticTokens(m_filePath, [self, serial](QList<LspSemanticToken> tokens) {
		if (!self || self->m_editSerial != serial || !self->m_highlighter) {
			return; // out of date: a newer request follows the edit
		}
		QHash<int, QList<CodeHighlighter::SemanticSpan>> byLine;
		for (const LspSemanticToken &t : std::as_const(tokens)) {
			const QTextCharFormat f = semanticFormat(t);
			if (f.properties().isEmpty()) {
				continue;
			}
			byLine[t.line] << CodeHighlighter::SemanticSpan { t.start, t.length, f };
		}
		self->m_highlighter->setSemanticSpans(byLine);
	});
}

void CodeEditor::requestInlayHints()
{
	if (Settings::stringValue("editor.inlayHints.enabled") == QLatin1String("off") || !m_lsp->hasCapability(QStringLiteral("inlayHintProvider"))) {
		if (!m_inlayHints.isEmpty()) {
			m_inlayHints.clear();
			m_highlighter->setInlayGaps({});
		}
		return;
	}
	QPointer<CodeEditor> self(this);
	const int serial = m_editSerial;
	m_lsp->requestInlayHints(m_filePath, 0, blockCount(), [self, serial](QList<LspInlayHint> hints) {
		if (!self || self->m_editSerial != serial || !self->m_highlighter) {
			return;
		}
		const bool types = Settings::boolValue("editor.inlayHints.types");
		const bool parameters = Settings::boolValue("editor.inlayHints.parameterNames");
		QList<LspInlayHint> kept;
		const QFontMetricsF fm(hintFont(self->font()));
		QHash<int, QList<CodeHighlighter::InlayGap>> gaps;
		for (LspInlayHint h : std::as_const(hints)) {
			if ((h.kind == 1 && !types) || (h.kind == 2 && !parameters) || h.character <= 0) {
				continue;
			}
			const QTextBlock block = self->document()->findBlockByNumber(h.line);
			if (!block.isValid() || h.character > block.length() - 1) {
				continue;
			}
			h.label = h.label.trimmed();
			const qreal width = fm.horizontalAdvance(h.label) + 8 + (h.paddingLeft ? 4 : 0) + (h.paddingRight ? 4 : 0);
			gaps[h.line] << CodeHighlighter::InlayGap { h.character, width };
			kept << h;
		}
		self->m_inlayHints = kept;
		self->m_highlighter->setInlayGaps(gaps);
		self->viewport()->update();
	});
}

void CodeEditor::requestCodeLenses()
{
	if (!Settings::boolValue("editor.codeLens") || !m_lsp->hasCapability(QStringLiteral("codeLensProvider"))) {
		if (!m_codeLenses.isEmpty()) {
			m_codeLenses.clear();
			viewport()->update();
		}
		return;
	}
	QPointer<CodeEditor> self(this);
	m_lsp->requestCodeLenses(m_filePath, [self](QList<LspCodeLens> lenses) {
		if (!self) {
			return;
		}
		self->m_codeLenses = lenses;
		self->viewport()->update();
	});
}

void CodeEditor::documentEdited(int position)
{
	m_serverHighlights.clear(); // positions from before the edit
	m_lastEdit = QTextCursor(document());
	m_lastEdit.setPosition(qBound(0, position, document()->characterCount() - 1));
	const int count = blockCount();
	if (m_highlighter && (m_lastBlockCount != count || !m_inlayHints.isEmpty())) {
		const int line = document()->findBlock(position).blockNumber();
		const int delta = count - m_lastBlockCount;
		m_highlighter->adjustForEdit(line, delta);
		// Hints and lenses follow their lines until the server answers again.
		for (int i = int(m_inlayHints.size()) - 1; i >= 0; --i) {
			LspInlayHint &h = m_inlayHints[i];
			if (h.line == line) {
				m_inlayHints.removeAt(i);
			} else if (h.line > line) {
				h.line += delta;
			}
		}
		for (LspCodeLens &lens : m_codeLenses) {
			if (lens.line > line) {
				lens.line += delta;
			}
		}
	}
	m_lastBlockCount = count;
}

void CodeEditor::paintLspDecorations(QPainter &p)
{
	m_lensRects.clear();
	if (m_inlayHints.isEmpty() && m_codeLenses.isEmpty()) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	const QFont font = hintFont(this->font());
	const QFontMetricsF fm(font);
	const QPointF offset = contentOffset();
	const QRect area = viewport()->rect();
	p.save();
	p.setFont(font);
	p.setRenderHint(QPainter::Antialiasing);
	QColor hintBg = t.color("textMuted");
	hintBg.setAlpha(34);
	const QColor hintFg = t.color("textMuted");

	// Inlay hints in the gaps CodeHighlighter made.
	for (const LspInlayHint &h : std::as_const(m_inlayHints)) {
		const QTextBlock block = document()->findBlockByNumber(h.line);
		if (!block.isValid() || !block.isVisible() || !block.layout()) {
			continue;
		}
		const QRectF blockRect = blockBoundingGeometry(block).translated(offset);
		if (blockRect.bottom() < area.top() || blockRect.top() > area.bottom()) {
			continue;
		}
		QTextLayout *layout = block.layout();
		const QTextLine line = layout->lineForTextPosition(h.character);
		if (!line.isValid()) {
			continue;
		}
		const qreal width = fm.horizontalAdvance(h.label) + 8;
		const qreal gapEnd = line.cursorToX(h.character) - (h.paddingRight ? 4 : 0);
		const QRectF box(blockRect.left() + gapEnd - width, blockRect.top() + line.y() + 2, width, line.height() - 4);
		QPainterPath path;
		path.addRoundedRect(box, 3, 3);
		p.fillPath(path, hintBg);
		p.setPen(hintFg);
		p.drawText(box, Qt::AlignCenter, h.label);
	}

	// Code lenses after the end of their line.
	QHash<int, QList<int>> byLine;
	for (int i = 0; i < m_codeLenses.size(); ++i) {
		byLine[m_codeLenses.at(i).line] << i;
	}
	QColor lensColor = t.color("textMuted");
	for (auto it = byLine.constBegin(); it != byLine.constEnd(); ++it) {
		const QTextBlock block = document()->findBlockByNumber(it.key());
		if (!block.isValid() || !block.isVisible() || !block.layout() || block.layout()->lineCount() == 0) {
			continue;
		}
		const QRectF blockRect = blockBoundingGeometry(block).translated(offset);
		if (blockRect.bottom() < area.top() || blockRect.top() > area.bottom()) {
			continue;
		}
		const QTextLine first = block.layout()->lineAt(0);
		qreal x = blockRect.left() + first.naturalTextWidth() + fm.horizontalAdvance(QStringLiteral("    "));
		const qreal y = blockRect.top() + first.y();
		for (int n = 0; n < it.value().size(); ++n) {
			const LspCodeLens &lens = m_codeLenses.at(it.value().at(n));
			if (n > 0) {
				p.setPen(lensColor);
				p.drawText(QRectF(x, y, 20, first.height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral(" | "));
				x += fm.horizontalAdvance(QStringLiteral(" | "));
			}
			const qreal w = fm.horizontalAdvance(lens.title);
			const QRectF r(x, y, w, first.height());
			const bool hover = r.contains(m_hoverPos);
			p.setPen(hover ? t.color("accent") : lensColor);
			QFont f = font;
			f.setUnderline(hover);
			p.setFont(f);
			p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft, lens.title);
			p.setFont(font);
			m_lensRects << LensRect { r.toAlignedRect(), it.value().at(n) };
			x += w;
		}
	}
	p.restore();
}

bool CodeEditor::lspDecorationClicked(const QPoint &pos)
{
	for (const LensRect &r : std::as_const(m_lensRects)) {
		if (!r.rect.contains(pos) || r.index >= m_codeLenses.size()) {
			continue;
		}
		const QJsonObject command = m_codeLenses.at(r.index).command;
		const QJsonArray args = command.value(QStringLiteral("arguments")).toArray();
		// "Show references" lenses carry (uri, position, locations): show them ourselves.
		if (args.size() >= 3 && args.at(2).isArray()) {
			QList<LspLocation> locations;
			for (const QJsonValue &v : args.at(2).toArray()) {
				const QJsonObject o = v.toObject();
				LspLocation loc;
				loc.path = LspClient::toPath(o.value(QStringLiteral("uri")).toString());
				const QJsonObject start = o.value(QStringLiteral("range")).toObject().value(QStringLiteral("start")).toObject();
				loc.line = start.value(QStringLiteral("line")).toInt();
				loc.character = start.value(QStringLiteral("character")).toInt();
				locations << loc;
			}
			emit referencesFound(m_codeLenses.at(r.index).title, locations);
		} else if (m_lsp && !command.value(QStringLiteral("command")).toString().isEmpty()) {
			m_lsp->executeCommand(command);
		}
		return true;
	}
	return false;
}

bool CodeEditor::lspDecorationHovered(const QPoint &pos)
{
	for (const LensRect &r : std::as_const(m_lensRects)) {
		if (r.rect.contains(pos)) {
			return true;
		}
	}
	return false;
}
