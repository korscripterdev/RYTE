#include "editor/MarkdownPreview.h"

#include "ui/ReadableBrowser.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

MarkdownPreview::MarkdownPreview(CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_view = new ReadableBrowser(this);
	m_view->setOpenLinks(false);
	m_view->setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; padding: 24px %1px; }").arg(Settings::intValue("markdown.preview.padding")));
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("markdown.preview."))) {
			m_view->setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; padding: 24px %1px; }").arg(Settings::intValue("markdown.preview.padding")));
			render();
		}
	});
	layout->addWidget(m_view);

	m_timer.setSingleShot(true);
	m_timer.setInterval(200);
	connect(&m_timer, &QTimer::timeout, this, &MarkdownPreview::render);
	connect(source->editor()->document(), &QTextDocument::contentsChanged, &m_timer, qOverload<>(&QTimer::start));
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &MarkdownPreview::render);
	connect(m_view, &QTextBrowser::anchorClicked, this, [](const QUrl &url) {
		if (url.scheme().startsWith(QLatin1String("http"))) {
			QDesktopServices::openUrl(url);
		}
	});
	render();
}

QString MarkdownPreview::title() const
{
	return tr("Preview %1").arg(m_source ? QFileInfo(m_source->filePath()).fileName() : QString());
}

void MarkdownPreview::render()
{
	if (!m_source) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	const int scroll = m_view->verticalScrollBar()->value();
	QTextDocument *doc = m_view->document();
	doc->setDefaultStyleSheet(QStringLiteral(
		"body { color: %1; } a { color: %2; } h1, h2, h3 { color: %1; } "
		"code { color: %3; background: %4; } pre { background: %4; padding: 10px; } "
		"blockquote { color: %5; } th { background: %4; }")
			.arg(t.color("text").name(), t.color("accent").name(), t.color("syntaxString").name(), t.color("surfaceAlt").name(), t.color("textMuted").name()));
	QFont f = font();
	const QString family = Settings::stringValue("markdown.preview.fontFamily");
	if (!family.isEmpty()) {
		f.setFamily(family);
	}
	f.setPixelSize(qMax(8, Settings::intValue("markdown.preview.fontSize")));
	doc->setDefaultFont(f);
	if (!m_source->filePath().isEmpty()) {
		doc->setBaseUrl(QUrl::fromLocalFile(QFileInfo(m_source->filePath()).absolutePath() + QLatin1Char('/')));
	}
	m_view->setMarkdown(m_source->editor()->toPlainText());
	m_view->applyReadableFormat();
	m_view->verticalScrollBar()->setValue(scroll);
}
