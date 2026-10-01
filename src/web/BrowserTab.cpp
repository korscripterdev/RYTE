#include "web/BrowserTab.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "web/NativeWebView.h"
#include "web/WebEngine.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QProgressBar>
#include <QShortcut>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton *barButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(16, 16));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	return b;
}

} // namespace

BrowserTab::BrowserTab(const QUrl &url, QWidget *parent)
	: EditorTab(parent)
{
	const Theme &t = RYTE_THEME.theme();
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Toolbar in the IDE's style.
	auto *bar = new QWidget(this);
	auto *barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(8, 6, 8, 6);
	barLayout->setSpacing(4);
	m_back = barButton(QStringLiteral("arrow-left"), tr("Back (Alt+Left)"), bar);
	m_forward = barButton(QStringLiteral("arrow-right"), tr("Forward (Alt+Right)"), bar);
	m_reload = barButton(QStringLiteral("refresh"), tr("Reload (Ctrl+R)"), bar);
	auto *home = barButton(QStringLiteral("home"), tr("Home"), bar);
	m_address = new QLineEdit(bar);
	m_address->setObjectName(QStringLiteral("AddressBar"));
	m_address->setPlaceholderText(tr("Search Google or type a URL"));
	m_address->setClearButtonEnabled(true);
	m_address->setStyleSheet(QStringLiteral("QLineEdit#AddressBar { border-radius: %1px; padding: 5px 12px; }").arg(t.radiusLarge));
	m_find = new QLineEdit(bar);
	m_find->setPlaceholderText(tr("Find in page"));
	m_find->setFixedWidth(200);
	m_find->hide();
	m_devButton = barButton(QStringLiteral("devtools"), tr("Developer Tools (F12)"), bar);
	auto *external = barButton(QStringLiteral("external"), tr("Open in System Browser"), bar);
	barLayout->addWidget(m_back);
	barLayout->addWidget(m_forward);
	barLayout->addWidget(m_reload);
	barLayout->addWidget(home);
	barLayout->addWidget(m_address, 1);
	barLayout->addWidget(m_find);
	barLayout->addWidget(m_devButton);
	barLayout->addWidget(external);
	layout->addWidget(bar);

	m_progress = new QProgressBar(this);
	m_progress->setFixedHeight(2);
	m_progress->setTextVisible(false);
	m_progress->setRange(0, 100);
	m_progress->setStyleSheet(QStringLiteral("QProgressBar { border: none; background: transparent; } QProgressBar::chunk { background: %1; }")
								  .arg(t.color("accent").name()));
	m_progress->hide();
	layout->addWidget(m_progress);

	m_split = new QSplitter(Qt::Horizontal, this);
	m_view = NativeWebView::create(m_split);
	m_view->setZoomFactor(Settings::intValue("browser.zoom") / 100.0);
	m_split->addWidget(m_view);
	layout->addWidget(m_split, 1);
	// Docked DevTools need the engine's support; otherwise they open in their own window.
	m_devButton->setCheckable(m_view->canDockDevTools());

	connect(m_back, &QToolButton::clicked, m_view, &NativeWebView::back);
	connect(m_forward, &QToolButton::clicked, m_view, &NativeWebView::forward);
	connect(m_reload, &QToolButton::clicked, this, [this] {
		m_loading ? m_view->stop() : reload();
	});
	connect(home, &QToolButton::clicked, this, &BrowserTab::showStartPage);
	connect(m_address, &QLineEdit::returnPressed, this, &BrowserTab::navigateFromAddressBar);
	connect(m_find, &QLineEdit::returnPressed, this, [this] { findInPage(false); });
	connect(m_devButton, &QToolButton::clicked, this, [this](bool checked) {
		toggleDevTools(m_devButton->isCheckable() ? checked : true);
	});
	connect(external, &QToolButton::clicked, this, [this] {
		if (!m_onStartPage) {
			QDesktopServices::openUrl(m_view->url());
		}
	});
	connect(m_view, &NativeWebView::urlChanged, this, [this](const QUrl &u) {
		m_onStartPage = isStartPage(u);
		if (!m_address->hasFocus()) {
			m_address->setText(m_onStartPage ? QString() : u.toString());
		}
		updateButtons();
		emit titleChanged();
	});
	connect(m_view, &NativeWebView::titleChanged, this, &EditorTab::titleChanged);
	connect(m_view, &NativeWebView::historyChanged, this, &BrowserTab::updateButtons);
	connect(m_view, &NativeWebView::loadStarted, this, [this] {
		m_loading = true;
		m_progress->setValue(5);
		m_progress->show();
		updateButtons();
	});
	connect(m_view, &NativeWebView::loadProgress, m_progress, &QProgressBar::setValue);
	connect(m_view, &NativeWebView::loadFinished, this, [this] {
		m_loading = false;
		m_progress->hide();
		updateButtons();
	});
	connect(m_view, &NativeWebView::newWindowRequested, this, [](const QUrl &u) { RyteWeb::openNewWindow(u); });
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		m_view->applySettings();
		if (m_onStartPage) {
			showStartPage();
		}
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("browser.zoom")) {
			m_view->setZoomFactor(Settings::intValue("browser.zoom") / 100.0);
		} else if (key.startsWith(QLatin1String("browser."))) {
			m_view->applySettings();
		}
	});

	// The page takes the keyboard, so these are shortcuts scoped to this tab
	// (native web views hand them back through NativeWebView).
	const auto shortcut = [this](const QKeySequence &keys, std::function<void()> fn) {
		auto *s = new QShortcut(keys, this);
		s->setContext(Qt::WidgetWithChildrenShortcut);
		connect(s, &QShortcut::activated, this, fn);
	};
	shortcut(QKeySequence(Qt::CTRL | Qt::Key_R), [this] { reload(); });
	shortcut(QKeySequence(Qt::Key_F12), [this] { toggleDevTools(m_devButton->isCheckable() ? !m_devButton->isChecked() : true); });
	shortcut(QKeySequence(Qt::CTRL | Qt::Key_L), [this] { focusAddressBar(); });
	shortcut(QKeySequence(Qt::ALT | Qt::Key_Left), [this] { m_view->back(); });
	shortcut(QKeySequence(Qt::ALT | Qt::Key_Right), [this] { m_view->forward(); });
	m_find->installEventFilter(this);

	if (url.isValid() && !url.isEmpty()) {
		load(url);
	} else {
		showStartPage();
	}
	updateButtons();
}

QString BrowserTab::title() const
{
	const QString t = m_view ? m_view->title() : QString();
	return t.isEmpty() || m_onStartPage || isStartPage(QUrl(t)) ? tr("New Tab") : t;
}

bool BrowserTab::isStartPage(const QUrl &url) const
{
	return url.isEmpty() || url.scheme() == QLatin1String("data") || url.scheme() == QLatin1String("ryte")
		|| url.toString() == QLatin1String("about:blank");
}

void BrowserTab::load(const QUrl &url)
{
	m_onStartPage = false;
	m_address->setText(url.toString());
	m_view->load(url);
}

void BrowserTab::reload()
{
	if (m_onStartPage) {
		showStartPage();
	} else {
		m_view->reload();
	}
}

void BrowserTab::showStartPage()
{
	const QString home = Settings::stringValue("browser.homePage").trimmed();
	if (!home.isEmpty()) {
		load(RyteWeb::urlFromInput(home));
		return;
	}
	m_onStartPage = true;
	m_address->clear();
	m_view->setHtml(RyteWeb::startPageHtml(m_view->fontUrl()));
	emit titleChanged();
}

void BrowserTab::focusAddressBar()
{
	m_address->setFocus();
	m_address->selectAll();
}

void BrowserTab::navigateFromAddressBar()
{
	const QUrl url = RyteWeb::urlFromInput(m_address->text());
	if (url.isValid() && !url.isEmpty()) {
		load(url);
		m_view->setFocus();
	}
}

void BrowserTab::toggleDevTools(bool on)
{
	if (m_view->canDockDevTools()) {
		if (on && !m_devTools) {
			m_devTools = m_view->createDockedDevTools(m_split);
			m_split->addWidget(m_devTools);
			m_split->setSizes({ 640, 420 });
		}
		if (m_devTools) {
			m_devTools->setVisible(on);
		}
		if (m_devButton->isChecked() != on) {
			m_devButton->setChecked(on);
		}
	}
	m_view->setDevToolsVisible(on);
}

void BrowserTab::updateButtons()
{
	m_back->setEnabled(m_view->canGoBack());
	m_forward->setEnabled(m_view->canGoForward());
	m_reload->setIcon(RYTE_THEME.icon(m_loading ? QStringLiteral("close") : QStringLiteral("refresh")));
	m_reload->setToolTip(m_loading ? tr("Stop") : tr("Reload (Ctrl+R)"));
}

void BrowserTab::findInPage(bool backwards)
{
	m_view->findText(m_find->text(), backwards);
}

void BrowserTab::showFind()
{
	m_find->show();
	m_find->setFocus();
	m_find->selectAll();
}

bool BrowserTab::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_find && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->key() == Qt::Key_Escape) {
			m_view->findText(QString(), false);
			m_find->hide();
			m_view->setFocus();
			return true;
		}
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ShiftModifier)) {
			findInPage(true);
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}
