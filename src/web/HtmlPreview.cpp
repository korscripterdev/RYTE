#include "web/HtmlPreview.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"
#include "web/WebEngine.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QShortcut>
#include <QSplitter>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantList>
#include <QWebEngineSettings>
#include <QWebEngineView>

namespace {

QToolButton *barButton(const QString &icon, const QString &tip, QWidget *parent, bool checkable = false)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(16, 16));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	b->setCheckable(checkable);
	return b;
}

} // namespace

HtmlPreview::HtmlPreview(const QString &filePath, CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *bar = new QWidget(this);
	auto *barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(8, 6, 8, 6);
	barLayout->setSpacing(4);
	m_live = barButton(QStringLiteral("live"), tr("Live: reload when the HTML, CSS, JavaScript or images change"), bar, true);
	m_live->setChecked(Settings::boolValue("htmlPreview.liveReload"));
	m_js = barButton(QStringLiteral("code-js"), tr("Run JavaScript"), bar, true);
	m_js->setChecked(Settings::boolValue("htmlPreview.javascript"));
	auto *reloadButton = barButton(QStringLiteral("refresh"), tr("Reload"), bar);
	m_devButton = barButton(QStringLiteral("devtools"), tr("Developer Tools (F12)"), bar, true);
	auto *browser = barButton(QStringLiteral("globe"), tr("Open in RYTE Browser"), bar);
	auto *external = barButton(QStringLiteral("external"), tr("Open in System Browser"), bar);
	auto *name = new QLabel(QFileInfo(m_path).fileName(), bar);
	name->setObjectName(QStringLiteral("Muted"));
	barLayout->addWidget(m_live);
	barLayout->addWidget(m_js);
	barLayout->addWidget(reloadButton);
	barLayout->addSpacing(8);
	barLayout->addWidget(name, 1);
	barLayout->addWidget(m_devButton);
	barLayout->addWidget(browser);
	barLayout->addWidget(external);
	layout->addWidget(bar);

	m_split = new QSplitter(Qt::Horizontal, this);
	m_view = new QWebEngineView(m_split);
	auto *page = new RyteWeb::WebPage(RyteWeb::previewProfile(), m_view);
	page->setBackgroundColor(Qt::white); // pages without a background are white, like in a browser
	m_view->setPage(page);
	m_split->addWidget(m_view);
	layout->addWidget(m_split, 1);

	m_timer.setSingleShot(true);
	connect(&m_timer, &QTimer::timeout, this, &HtmlPreview::render);
	connect(page, &RyteWeb::WebPage::consoleMessage, this, &HtmlPreview::consoleMessage);
	connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
		if (m_restoreScroll) {
			m_restoreScroll = false;
			m_view->page()->runJavaScript(QStringLiteral("window.scrollTo(%1,%2);").arg(m_scroll.x()).arg(m_scroll.y()));
		}
		if (ok) {
			watchResources();
		}
	});
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
		// Editors often replace files when saving; keep watching the new file.
		if (!m_watcher.files().contains(path) && QFileInfo::exists(path)) {
			m_watcher.addPath(path);
		}
		if (m_live->isChecked()) {
			scheduleReload();
		}
	});
	connect(m_live, &QToolButton::toggled, this, [this](bool on) {
		if (on) {
			scheduleReload();
		}
	});
	connect(m_js, &QToolButton::toggled, this, [this](bool on) {
		m_view->page()->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, on);
		render();
	});
	connect(reloadButton, &QToolButton::clicked, this, &HtmlPreview::render);
	connect(m_devButton, &QToolButton::toggled, this, &HtmlPreview::toggleDevTools);
	connect(browser, &QToolButton::clicked, this, [this] { emit openInBrowserRequested(QUrl::fromLocalFile(m_path)); });
	connect(external, &QToolButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_path)); });
	if (m_source) {
		connect(m_source->editor()->document(), &QTextDocument::contentsChanged, this, [this] {
			if (m_live->isChecked() && Settings::boolValue("htmlPreview.updateWhileTyping")) {
				scheduleReload();
			}
		});
	}

	auto *devShortcut = new QShortcut(QKeySequence(Qt::Key_F12), this);
	devShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(devShortcut, &QShortcut::activated, m_devButton, &QToolButton::toggle);
	auto *reloadShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_R), this);
	reloadShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(reloadShortcut, &QShortcut::activated, this, &HtmlPreview::render);

	m_view->page()->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, m_js->isChecked());
	render();
}

QString HtmlPreview::title() const
{
	return tr("Preview %1").arg(QFileInfo(m_path).fileName());
}

void HtmlPreview::reload()
{
	render();
}

void HtmlPreview::scheduleReload()
{
	m_timer.start(qMax(0, Settings::intValue("htmlPreview.liveReloadDelay")));
}

void HtmlPreview::render()
{
	// Keep the reading position across reloads.
	m_scroll = m_view->page()->scrollPosition();
	m_restoreScroll = true;
	const QUrl fileUrl = QUrl::fromLocalFile(m_path);
	if (m_source && m_source->isModified() && Settings::boolValue("htmlPreview.updateWhileTyping")) {
		// Unsaved edits: render the editor's text with the file's folder as base for relative links.
		m_view->setHtml(m_source->editor()->toPlainText(), fileUrl);
	} else {
		m_view->load(fileUrl);
	}
}

void HtmlPreview::watchResources()
{
	if (!m_watcher.files().contains(m_path)) {
		m_watcher.addPath(m_path);
	}
	// Watch every local stylesheet, script and image the page uses.
	static const QString collect = QStringLiteral(
		"Array.from(document.querySelectorAll('link[href],script[src],img[src],source[src],video[src],audio[src],iframe[src]'))"
		".map(function(e){return e.href||e.src;})");
	QPointer<HtmlPreview> self(this);
	m_view->page()->runJavaScript(collect, [self](const QVariant &result) {
		if (!self) {
			return;
		}
		for (const QVariant &v : result.toList()) {
			const QUrl url(v.toString());
			if (url.isLocalFile()) {
				const QString path = url.toLocalFile();
				if (QFileInfo::exists(path) && !self->m_watcher.files().contains(path)) {
					self->m_watcher.addPath(path);
				}
			}
		}
	});
}

void HtmlPreview::toggleDevTools(bool on)
{
	if (on) {
		if (!m_devTools) {
			m_devTools = new QWebEngineView(m_split);
			m_split->addWidget(m_devTools);
			m_split->setSizes({ 600, 420 });
		}
		m_view->page()->setDevToolsPage(m_devTools->page());
		m_devTools->show();
	} else if (m_devTools) {
		m_view->page()->setDevToolsPage(nullptr);
		m_devTools->hide();
	}
}
