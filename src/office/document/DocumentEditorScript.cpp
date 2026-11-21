// Document editor › extensions and the AI (Scriptable, kind "document").
#include "office/document/DocumentEditor.h"

#include "office/common/EditorKit.h"
#include "office/document/DocumentEditorParts.h"
#include "office/document/DocxIO.h"

#include <QJsonArray>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>

#include <cmath>
#include <memory>

using namespace DocParts;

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
