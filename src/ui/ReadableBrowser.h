#pragma once

#include <QTextBrowser>

// QTextBrowser tuned for reading long documents: a centered column of limited
// width, generous line height and letter spacing, and space around headings.
class ReadableBrowser : public QTextBrowser
{
	Q_OBJECT

public:
	explicit ReadableBrowser(QWidget *parent = nullptr);

	void setMaxContentWidth(int pixels);
	// Call after setMarkdown()/setHtml(): applies line height and paragraph spacing.
	void applyReadableFormat();
	// Makes Markdown look like a rendered README: shaded code blocks and inline code, tables with
	// borders and padding, muted quotes. Call after setMarkdown().
	static void styleMarkdown(QTextDocument *document, const QColor &codeBackground, const QColor &border, const QColor &muted);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void updateMargins();
	int m_maxWidth = 920;
};
