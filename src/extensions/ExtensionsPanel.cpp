#include "extensions/ExtensionsPanel.h"

#include "core/Settings.h"
#include "extensions/ExtensionManager.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QScrollBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kIconSize = 36;

QPixmap extensionPixmap(const QString &iconPath)
{
	if (!iconPath.isEmpty() && QFileInfo::exists(iconPath)) {
		if (iconPath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
			return RYTE_THEME.pixmap(iconPath, kIconSize);
		}
		QPixmap pm(iconPath);
		if (!pm.isNull()) {
			const qreal dpr = qApp->devicePixelRatio();
			pm = pm.scaled(QSize(kIconSize, kIconSize) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			pm.setDevicePixelRatio(dpr);
			return pm;
		}
	}
	return RYTE_THEME.pixmap(QStringLiteral("extensions"), kIconSize, RYTE_THEME.theme().color("textMuted"));
}

QString compactNumber(qint64 n)
{
	if (n >= 1000000) {
		return QString::number(n / 1000000.0, 'f', 1) + QLatin1Char('M');
	}
	if (n >= 1000) {
		return QString::number(n / 1000.0, 'f', 1) + QLatin1Char('K');
	}
	return QString::number(n);
}

// One row: icon, name and version, description, publisher, and buttons on the right.
class Row : public QWidget
{
public:
	Row(const QPixmap &icon, const QString &name, const QString &version, const QString &description, const QString &footer, QWidget *parent)
		: QWidget(parent)
	{
		auto *h = new QHBoxLayout(this);
		h->setContentsMargins(8, 6, 6, 6);
		h->setSpacing(10);
		iconLabel = new QLabel(this);
		iconLabel->setFixedSize(kIconSize, kIconSize);
		iconLabel->setPixmap(icon);
		iconLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
		h->addWidget(iconLabel, 0, Qt::AlignTop);
		auto *v = new QVBoxLayout;
		v->setSpacing(1);
		auto *title = new QLabel(QStringLiteral("<b>%1</b> <span style='color:%3'>%2</span>")
									 .arg(name.toHtmlEscaped(), version.toHtmlEscaped(), RYTE_THEME.theme().color("textMuted").name()),
			this);
		title->setTextFormat(Qt::RichText);
		auto *desc = new QLabel(this);
		desc->setObjectName(QStringLiteral("Muted"));
		desc->setText(desc->fontMetrics().elidedText(description, Qt::ElideRight, 230));
		desc->setToolTip(description);
		footerLabel = new QLabel(footer, this);
		footerLabel->setObjectName(QStringLiteral("Muted"));
		v->addWidget(title);
		v->addWidget(desc);
		v->addWidget(footerLabel);
		h->addLayout(v, 1);
		buttons = new QHBoxLayout;
		buttons->setSpacing(2);
		h->addLayout(buttons);
	}

	QToolButton *addButton(const QString &text, const QString &tooltip = QString())
	{
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tooltip);
		b->setObjectName(QStringLiteral("SmallButton"));
		b->setAutoRaise(false);
		buttons->addWidget(b, 0, Qt::AlignTop);
		return b;
	}

	QToolButton *addIconButton(const QString &icon, const QString &tooltip)
	{
		auto *b = new QToolButton(this);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tooltip);
		b->setAutoRaise(true);
		buttons->addWidget(b, 0, Qt::AlignTop);
		return b;
	}

	QLabel *iconLabel;
	QLabel *footerLabel;
	QHBoxLayout *buttons;
};

} // namespace

int ExtensionsPanel::compareVersions(const QString &a, const QString &b)
{
	const QStringList pa = a.section(QLatin1Char('-'), 0, 0).split(QLatin1Char('.'));
	const QStringList pb = b.section(QLatin1Char('-'), 0, 0).split(QLatin1Char('.'));
	for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
		const int x = pa.value(i).toInt();
		const int y = pb.value(i).toInt();
		if (x != y) {
			return x < y ? -1 : 1;
		}
	}
	return 0;
}

ExtensionsPanel::ExtensionsPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(8, 8, 8, 4);
	outer->setSpacing(6);

	auto *header = new QHBoxLayout;
	auto *title = new QLabel(tr("EXTENSIONS"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	header->addWidget(title);
	header->addStretch();
	auto *reload = new QToolButton(this);
	reload->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	reload->setToolTip(tr("Reload Extensions"));
	reload->setAutoRaise(true);
	auto *add = new QToolButton(this);
	add->setIcon(RYTE_THEME.icon(QStringLiteral("plus")));
	add->setToolTip(tr("New Extension…"));
	add->setAutoRaise(true);
	auto *more = new QToolButton(this);
	more->setText(QStringLiteral("⋯"));
	more->setToolTip(tr("More Actions"));
	more->setAutoRaise(true);
	more->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(more);
	const auto action = [this, menu](const QString &text, const QString &id, const QString &icon = QString()) {
		QAction *a = menu->addAction(icon.isEmpty() ? QIcon() : RYTE_THEME.icon(icon), text);
		connect(a, &QAction::triggered, this, [this, id] { emit actionRequested(id); });
	};
	action(tr("New Extension…"), QStringLiteral("new"), QStringLiteral("plus"));
	action(tr("Install from File (.rytex, .vsix)…"), QStringLiteral("installFile"), QStringLiteral("download"));
	action(tr("Install from Folder…"), QStringLiteral("installFolder"), QStringLiteral("folder"));
	menu->addSeparator();
	action(tr("Add Development Folder…"), QStringLiteral("addDevelopmentFolder"), QStringLiteral("folder-open"));
	action(tr("Package Extension…"), QStringLiteral("package"), QStringLiteral("package"));
	menu->addSeparator();
	action(tr("Reload Extensions"), QStringLiteral("reload"), QStringLiteral("refresh"));
	action(tr("Show Extension Host Log"), QStringLiteral("log"), QStringLiteral("info"));
	action(tr("Open Extensions Folder"), QStringLiteral("openFolder"), QStringLiteral("folder"));
	more->setMenu(menu);
	header->addWidget(reload);
	header->addWidget(add);
	header->addWidget(more);
	outer->addLayout(header);
	connect(reload, &QToolButton::clicked, this, [this] { emit actionRequested(QStringLiteral("reload")); });
	connect(add, &QToolButton::clicked, this, [this] { emit actionRequested(QStringLiteral("new")); });

	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search extensions (@installed, @enabled, @disabled, @dev, @updates)"));
	m_search->setClearButtonEnabled(true);
	outer->addWidget(m_search);

	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	m_status->hide();
	outer->addWidget(m_status);

	m_list = new QListWidget(this);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
	outer->addWidget(m_list, 1);

	m_searchTimer.setSingleShot(true);
	m_searchTimer.setInterval(350);
	connect(&m_searchTimer, &QTimer::timeout, this, &ExtensionsPanel::runSearch);
	connect(m_search, &QLineEdit::textChanged, this, [this] {
		rebuild();
		m_searchTimer.start();
	});
	connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
		const QString id = item->data(Qt::UserRole).toString();
		if (id.isEmpty()) {
			return;
		}
		if (item->data(Qt::UserRole + 1).toBool()) {
			const QString source = item->data(Qt::UserRole + 2).toString();
			for (const GalleryItem &g : source == QLatin1String("ryte") ? m_ryteResults : m_openVsxResults) {
				if (g.id == id) {
					emit galleryDetailsRequested(g);
					return;
				}
			}
		} else {
			emit detailsRequested(id);
		}
	});
	connect(m_list, &QListWidget::itemClicked, m_list, &QListWidget::itemActivated);
	connect(&ExtensionManager::instance(), &ExtensionManager::extensionsChanged, this, &ExtensionsPanel::rebuild);
	rebuild();
}

void ExtensionsPanel::focusSearch()
{
	m_search->setFocus();
	m_search->selectAll();
	if (!m_updatesChecked && Settings::boolValue("extensions.checkUpdates")) {
		checkUpdates();
	}
}

void ExtensionsPanel::setSearch(const QString &text)
{
	m_search->setText(text);
}

void ExtensionsPanel::refresh()
{
	rebuild();
}

void ExtensionsPanel::checkUpdates()
{
	m_updatesChecked = true;
	QStringList ids;
	for (const ExtensionInfo &e : ExtensionManager::instance().extensions()) {
		if (e.location == ExtensionInfo::User && e.error.isEmpty()) {
			ids << e.manifest.id;
		}
	}
	if (ids.isEmpty()) {
		return;
	}
	QPointer<ExtensionsPanel> self(this);
	ExtensionGallery::instance().latest(ids, [self](const QHash<QString, GalleryItem> &latest) {
		if (!self) {
			return;
		}
		self->m_updates.clear();
		for (const ExtensionInfo &e : ExtensionManager::instance().extensions()) {
			const auto it = latest.constFind(e.manifest.id);
			if (it != latest.constEnd() && compareVersions(e.manifest.version, it->version) < 0) {
				self->m_updates.insert(e.manifest.id, *it);
			}
		}
		self->rebuild();
	});
}

void ExtensionsPanel::addHeader(const QString &title, int count)
{
	auto *item = new QListWidgetItem(m_list);
	item->setFlags(Qt::NoItemFlags);
	auto *label = new QLabel(count >= 0 ? QStringLiteral("%1  ·  %2").arg(title).arg(count) : title, m_list);
	label->setObjectName(QStringLiteral("PanelTitle"));
	label->setContentsMargins(4, 10, 0, 2);
	item->setSizeHint(label->sizeHint());
	m_list->setItemWidget(item, label);
}

void ExtensionsPanel::addInstalled(const QString &id)
{
	auto &manager = ExtensionManager::instance();
	const ExtensionInfo *e = manager.find(id);
	if (!e) {
		return;
	}
	const ExtensionManifest &m = e->manifest;
	QString footer = m.publisher;
	if (!e->error.isEmpty()) {
		footer = tr("Error: %1").arg(e->error);
	} else if (!e->enabled) {
		footer += QStringLiteral("  ·  ") + tr("Disabled");
	} else if (!e->activationError.isEmpty()) {
		footer += QStringLiteral("  ·  ") + tr("Failed to activate");
	} else if (e->active && m.hasCode()) {
		footer += QStringLiteral("  ·  ") + tr("Running");
	}
	if (e->location == ExtensionInfo::Development) {
		footer += QStringLiteral("  ·  ") + tr("Development");
	} else if (e->location == ExtensionInfo::Workspace) {
		footer += QStringLiteral("  ·  ") + tr("Workspace");
	}
	auto *item = new QListWidgetItem(m_list);
	item->setData(Qt::UserRole, id);
	auto *row = new Row(extensionPixmap(m.icon), m.displayName, m.version, m.description, footer, m_list);
	if (!e->error.isEmpty() || !e->activationError.isEmpty()) {
		row->footerLabel->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
		row->footerLabel->setToolTip(e->error.isEmpty() ? e->activationError : e->error);
	}
	if (!e->enabled) {
		auto *fade = new QGraphicsOpacityEffect(row->iconLabel);
		fade->setOpacity(0.4);
		row->iconLabel->setGraphicsEffect(fade);
	}
	if (m_updates.contains(id)) {
		const GalleryItem update = m_updates.value(id);
		QToolButton *b = row->addButton(tr("Update to %1").arg(update.version));
		connect(b, &QToolButton::clicked, this, [this, update, b] { install(update, b); });
	}
	QToolButton *gear = row->addIconButton(QStringLiteral("settings"), tr("Manage"));
	connect(gear, &QToolButton::clicked, this, [this, id, gear] {
		auto &manager = ExtensionManager::instance();
		const ExtensionInfo *e = manager.find(id);
		if (!e) {
			return;
		}
		QMenu menu(this);
		const ExtensionInfo info = *e;
		if (info.error.isEmpty()) {
			menu.addAction(info.enabled ? tr("Disable") : tr("Enable"), this, [id, enabled = info.enabled] { ExtensionManager::instance().setEnabled(id, !enabled); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Reload Extension"), this, [id] { ExtensionManager::instance().reloadExtension(id); });
		}
		if (info.location == ExtensionInfo::User) {
			menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Uninstall"), this, [this, id] {
				QString error;
				if (!ExtensionManager::instance().uninstall(id, &error)) {
					emit message(error, true);
				} else {
					emit message(tr("Uninstalled %1.").arg(id), false);
				}
			});
		}
		if (info.location == ExtensionInfo::Development) {
			menu.addAction(RYTE_THEME.icon(QStringLiteral("package")), tr("Package Extension…"), this, [this, path = info.path] {
				emit actionRequested(QStringLiteral("package:") + path);
			});
			menu.addAction(tr("Remove Development Folder"), this, [path = info.path] { ExtensionManager::instance().removeDevelopmentFolder(path); });
		}
		menu.addSeparator();
		menu.addAction(tr("Extension Settings"), this, [this, id] { emit actionRequested(QStringLiteral("settings:") + id); });
		menu.addAction(tr("Copy Extension ID"), this, [id] { QApplication::clipboard()->setText(id); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("folder")), tr("Open Extension Folder"), this,
			[path = info.path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
		menu.exec(gear->mapToGlobal(QPoint(0, gear->height())));
	});
	item->setSizeHint(row->sizeHint());
	m_list->setItemWidget(item, row);
}

void ExtensionsPanel::addGallery(const GalleryItem &g)
{
	auto *item = new QListWidgetItem(m_list);
	item->setData(Qt::UserRole, g.id);
	item->setData(Qt::UserRole + 1, true);
	item->setData(Qt::UserRole + 2, g.source);
	QString footer = g.publisher;
	if (g.downloads > 0) {
		footer += QStringLiteral("  ·  ⤓ ") + compactNumber(g.downloads);
	}
	if (g.rating > 0) {
		footer += QStringLiteral("  ·  ★ ") + QString::number(g.rating, 'f', 1);
	}
	auto *row = new Row(RYTE_THEME.pixmap(QStringLiteral("extensions"), kIconSize, RYTE_THEME.theme().color("textMuted")), g.displayName, g.version,
		g.description, footer, m_list);
	QPointer<QLabel> icon(row->iconLabel);
	ExtensionGallery::instance().icon(g.icon, [icon](const QPixmap &pm) {
		if (icon && !pm.isNull()) {
			const qreal dpr = qApp->devicePixelRatio();
			QPixmap scaled = pm.scaled(QSize(kIconSize, kIconSize) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			scaled.setDevicePixelRatio(dpr);
			icon->setPixmap(scaled);
		}
	});
	const ExtensionInfo *installed = ExtensionManager::instance().find(g.id);
	QToolButton *button = nullptr;
	if (m_installing.contains(g.id)) {
		button = row->addButton(tr("Installing…"));
		button->setEnabled(false);
	} else if (!installed) {
		button = row->addButton(tr("Install"));
	} else if (compareVersions(installed->manifest.version, g.version) < 0) {
		button = row->addButton(tr("Update"));
	} else {
		button = row->addButton(tr("Installed"));
		button->setEnabled(false);
	}
	if (button->isEnabled()) {
		connect(button, &QToolButton::clicked, this, [this, g, button] { install(g, button); });
	}
	if (g.source == QLatin1String("openvsx") && g.hasCode) {
		row->footerLabel->setToolTip(tr("VS Code extension: its themes, snippets, languages and settings work in RYTE; code written for Node.js may not."));
	}
	item->setSizeHint(row->sizeHint());
	m_list->setItemWidget(item, row);
}

void ExtensionsPanel::install(const GalleryItem &item, QToolButton *button)
{
	if (m_installing.contains(item.id)) {
		return;
	}
	m_installing.insert(item.id);
	if (button) {
		button->setText(tr("Installing…"));
		button->setEnabled(false);
	}
	QPointer<ExtensionsPanel> self(this);
	const QString name = item.displayName;
	ExtensionManager::instance().installFromUrl(item.download, [self, id = item.id, name](bool ok, const QString &result) {
		if (!self) {
			return;
		}
		self->m_installing.remove(id);
		self->m_updates.remove(id);
		emit self->message(ok ? tr("Installed %1.").arg(name) : tr("Could not install %1: %2").arg(name, result), !ok);
		self->rebuild();
	});
}

void ExtensionsPanel::runSearch()
{
	const QString text = m_search->text().trimmed();
	if (text.isEmpty() || text.startsWith(QLatin1Char('@'))) {
		m_ryteResults.clear();
		m_openVsxResults.clear();
		if (text == QLatin1String("@updates") && !m_updatesChecked) {
			checkUpdates();
		}
		rebuild();
		return;
	}
	const int serial = ++m_searchSerial;
	m_searching = true;
	m_ryteError.clear();
	m_openVsxError.clear();
	rebuild();
	QPointer<ExtensionsPanel> self(this);
	ExtensionGallery::instance().search(text, [self, serial](const QList<GalleryItem> &items, const QString &source, const QString &error) {
		if (!self || serial != self->m_searchSerial) {
			return;
		}
		if (source == QLatin1String("ryte")) {
			self->m_ryteResults = items;
			self->m_ryteError = error;
		} else {
			self->m_openVsxResults = items;
			self->m_openVsxError = error;
		}
		self->m_searching = false;
		self->rebuild();
	});
}

void ExtensionsPanel::rebuild()
{
	const int scroll = m_list->verticalScrollBar() ? m_list->verticalScrollBar()->value() : 0;
	m_list->clear();
	auto &manager = ExtensionManager::instance();
	const QString text = m_search->text().trimmed().toLower();
	const bool filter = text.startsWith(QLatin1Char('@'));
	QStringList dev;
	QStringList installed;
	QStringList workspace;
	for (const ExtensionInfo &e : manager.extensions()) {
		const ExtensionManifest &m = e.manifest;
		if (filter) {
			if ((text == QLatin1String("@enabled") && !e.enabled) || (text == QLatin1String("@disabled") && e.enabled)
				|| (text == QLatin1String("@dev") && e.location != ExtensionInfo::Development) || (text == QLatin1String("@updates") && !m_updates.contains(m.id))) {
				continue;
			}
		} else if (!text.isEmpty()) {
			const QString haystack = (m.id + QLatin1Char(' ') + m.displayName + QLatin1Char(' ') + m.description + QLatin1Char(' ') + m.keywords.join(QLatin1Char(' '))).toLower();
			if (!haystack.contains(text)) {
				continue;
			}
		}
		(e.location == ExtensionInfo::Development ? dev : e.location == ExtensionInfo::Workspace ? workspace : installed) << m.id;
	}
	if (!dev.isEmpty()) {
		addHeader(tr("DEVELOPMENT"), int(dev.size()));
		for (const QString &id : std::as_const(dev)) {
			addInstalled(id);
		}
	}
	if (!installed.isEmpty() || text.isEmpty()) {
		addHeader(tr("INSTALLED"), int(installed.size()));
		for (const QString &id : std::as_const(installed)) {
			addInstalled(id);
		}
	}
	if (!workspace.isEmpty()) {
		addHeader(tr("WORKSPACE"), int(workspace.size()));
		for (const QString &id : std::as_const(workspace)) {
			addInstalled(id);
		}
	}
	if (!text.isEmpty() && !filter) {
		if (!m_ryteResults.isEmpty()) {
			addHeader(tr("RYTE REGISTRY"), int(m_ryteResults.size()));
			for (const GalleryItem &g : std::as_const(m_ryteResults)) {
				addGallery(g);
			}
		}
		if (!m_openVsxResults.isEmpty()) {
			addHeader(tr("OPEN VSX"), int(m_openVsxResults.size()));
			for (const GalleryItem &g : std::as_const(m_openVsxResults)) {
				addGallery(g);
			}
		}
	}
	QStringList status;
	if (!manager.isAvailable()) {
		status << tr("The extension host is not installed: only themes, snippets, languages and other declarative parts of extensions work.");
	} else if (!Settings::boolValue("extensions.enabled")) {
		status << tr("Running extensions is turned off in Settings › Extensions.");
	}
	if (m_searching) {
		status << tr("Searching…");
	} else if (!text.isEmpty() && !filter && m_ryteResults.isEmpty() && m_openVsxResults.isEmpty()) {
		status << tr("No extensions found in the registries.");
	}
	if (!m_ryteError.isEmpty()) {
		status << tr("RYTE registry: %1").arg(m_ryteError);
	}
	if (!m_openVsxError.isEmpty()) {
		status << tr("Open VSX: %1").arg(m_openVsxError);
	}
	m_status->setText(status.join(QLatin1Char('\n')));
	m_status->setVisible(!status.isEmpty());
	if (m_list->verticalScrollBar()) {
		m_list->verticalScrollBar()->setValue(scroll);
	}
}
