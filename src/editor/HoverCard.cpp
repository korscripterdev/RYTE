#include "editor/HoverCard.h"

#include "theme/ThemeManager.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QTextDocument>

namespace HoverCard {

namespace {

QString escape(const QString &s)
{
	return s.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

QString markdownToHtml(const QString &markdown)
{
	QTextDocument doc;
	doc.setMarkdown(markdown);
	QString body = doc.toHtml();
	// Keep only the body: the tooltip supplies the font and colors.
	const qsizetype start = body.indexOf(QLatin1String("<body"));
	const qsizetype open = start < 0 ? -1 : body.indexOf(QLatin1Char('>'), start);
	const qsizetype end = body.lastIndexOf(QLatin1String("</body>"));
	if (open >= 0 && end > open) {
		body = body.mid(open + 1, end - open - 1);
	}
	return body;
}

} // namespace

void splitMarkdown(const QString &markdown, QString *signature, QString *documentation)
{
	static const QRegularExpression fence(QStringLiteral("^\\s*```[\\w+-]*\\n([\\s\\S]*?)\\n```\\s*"));
	const QRegularExpressionMatch m = fence.match(markdown);
	if (m.hasMatch()) {
		*signature = m.captured(1).trimmed();
		*documentation = markdown.mid(m.capturedEnd()).trimmed();
		// clangd and others put a rule between the signature and the docs.
		static const QRegularExpression rule(QStringLiteral("^(-{3,}|\\*{3,}|_{3,})\\s*"));
		documentation->remove(rule);
	} else {
		signature->clear();
		*documentation = markdown.trimmed();
	}
}

QString summarize(const QString &documentation, int maxChars)
{
	QString text = documentation.trimmed();
	// The first paragraph.
	const qsizetype blank = text.indexOf(QRegularExpression(QStringLiteral("\\n\\s*\\n")));
	if (blank > 0) {
		text = text.left(blank);
	}
	if (text.size() > maxChars) {
		// End at a sentence when one ends early enough.
		const qsizetype dot = text.lastIndexOf(QRegularExpression(QStringLiteral("[.!?。](\\s|$)")), maxChars);
		text = dot > maxChars / 3 ? text.left(dot + 1) : text.left(maxChars).trimmed() + QStringLiteral("…");
	}
	return text;
}

bool isEmpty(const Content &c)
{
	return c.problems.isEmpty() && c.signature.isEmpty() && c.documentation.trimmed().isEmpty() && c.extras.isEmpty();
}

QString html(const Content &c, bool summaryOnly, int maxDocChars)
{
	const Theme &t = RYTE_THEME.theme();
	QString out = QStringLiteral("<div style='max-width:560px'>");
	const auto color = [&t](int severity) {
		return t.color(severity == 1 ? "error" : severity == 2 ? "warning" : "info").name();
	};
	for (const Problem &p : c.problems) {
		const QString label = p.severity == 1 ? QCoreApplication::translate("HoverCard", "Error")
			: p.severity == 2				 ? QCoreApplication::translate("HoverCard", "Warning")
											 : QCoreApplication::translate("HoverCard", "Info");
		QString origin = p.source;
		if (!p.code.isEmpty()) {
			origin += (origin.isEmpty() ? QString() : QStringLiteral(" ")) + QStringLiteral("(%1)").arg(p.code);
		}
		out += QStringLiteral("<p style='margin:0 0 6px 0'><span style='color:%1; font-weight:600'>● %2</span> %3%4</p>")
				   .arg(color(p.severity), label, escape(p.message),
					   origin.isEmpty() ? QString() : QStringLiteral(" <span style='color:%1'>%2</span>").arg(t.color("textMuted").name(), escape(origin)));
	}
	if (c.quickFixHint && !c.problems.isEmpty()) {
		out += QStringLiteral("<p style='margin:0 0 6px 0; color:%1'>%2</p>").arg(t.color("textMuted").name(), QCoreApplication::translate("HoverCard", "Ctrl+. for quick fixes"));
	}
	if (!c.signature.isEmpty()) {
		if (!c.problems.isEmpty()) {
			out += QStringLiteral("<hr>");
		}
		QString code = c.signature;
		if (code.size() > 600) {
			code = code.left(600) + QStringLiteral("…");
		}
		out += QStringLiteral("<pre style='margin:0; font-family:\"%1\"; color:%2'>%3</pre>")
				   .arg(RYTE_THEME.editorFont().family(), t.color("editorText").name(), code.toHtmlEscaped());
	}
	QString doc = c.documentation.trimmed();
	if (!doc.isEmpty()) {
		if (summaryOnly) {
			doc = summarize(doc, maxDocChars);
		} else if (doc.size() > maxDocChars * 4) {
			doc = doc.left(maxDocChars * 4) + QStringLiteral("…");
		}
		if (!c.signature.isEmpty() || !c.problems.isEmpty()) {
			out += QStringLiteral("<hr>");
		}
		out += markdownToHtml(doc);
	}
	for (const QString &extra : c.extras) {
		if (out.size() > 40) {
			out += QStringLiteral("<hr>");
		}
		out += QStringLiteral("<p style='margin:0'>%1</p>").arg(escape(extra));
	}
	out += QStringLiteral("</div>");
	return out;
}

} // namespace HoverCard
