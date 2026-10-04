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
#include <QPainter>
#include <QPointer>
#include <QPushButton>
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

// A one-line label that shortens its text with "…" to fit any width.
class ElidedLabel : public QLabel
{
public:
	ElidedLabel(const QString &text, QWidget *parent)
		: QLabel(parent)
		, m_full(text)
	{
		setToolTip(text);
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	}
	void setFullText(const QString &text)
	{
		m_full = text;
		setToolTip(text);
		update();
	}
	QSize sizeHint() const override { return QSize(fontMetrics().horizontalAdvance(m_full), fontMetrics().height()); }
	QSize minimumSizeHint() const override { return QSize(0, fontMetrics().height()); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setPen(palette().color(foregroundRole()));
		p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(m_full, Qt::ElideRight, width()));
	}

private:
	QString m_full;
};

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
		auto *title = new ElidedLabel(name + QStringLiteral("  ") + version, this);
		QFont bold = title->font();
		bold.setBold(true);
		title->setFont(bold);
		auto *desc = new ElidedLabel(description, this);
		desc->setObjectName(QStringLiteral("Muted"));
		footerLabel = new ElidedLabel(footer, this);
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
	const auto toolButton = [this](const QString &icon, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tip);
		b->setAutoRaise(true);
		return b;
	};
	QToolButton *install = toolButton(QStringLiteral("download"), tr("Install Extension"));
	install->setPopupMode(QToolButton::InstantPopup);
	auto *installMenu = new QMenu(install);
	QToolButton *add = toolButton(QStringLiteral("plus"), tr("New Extension…"));
	auto *more = new QToolButton(this);
	more->setToolTip(tr("More Actions"));
	more->setAutoRaise(true);
	more->setToolButtonStyle(Qt::ToolButtonTextOnly);
	more->setText(QStringLiteral("⋯"));
	more->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(more);
	const auto action = [this](QMenu *m, const QString &text, const QString &id, const QString &icon = QString()) {
		QAction *a = m->addAction(icon.isEmpty() ? QIcon() : RYTE_THEME.icon(icon), text);
		connect(a, &QAction::triggered, this, [this, id] { emit actionRequested(id); });
	};
	action(installMenu, tr("Install from File (.rytex, .vsix)…"), QStringLiteral("installFile"), QStringLiteral("file"));
	action(installMenu, tr("Install from Folder…"), QStringLiteral("installFolder"), QStringLiteral("folder"));
	action(installMenu, tr("Install from Download Link…"), QStringLiteral("installUrl"), QStringLiteral("download"));
	install->setMenu(installMenu);
	action(menu, tr("New Extension…"), QStringLiteral("new"), QStringLiteral("plus"));
	action(menu, tr("Add Development Folder…"), QStringLiteral("addDevelopmentFolder"), QStringLiteral("folder-open"));
	action(menu, tr("Package Extension…"), QStringLiteral("package"), QStringLiteral("package"));
	menu->addSeparator();
	action(menu, tr("Reload Extensions"), QStringLiteral("reload"), QStringLiteral("refresh"));
	action(menu, tr("Show Extension Host Log"), QStringLiteral("log"), QStringLiteral("info"));
	action(menu, tr("Open Extensions Folder"), QStringLiteral("openFolder"), QStringLiteral("folder"));
	more->setMenu(menu);
	header->addWidget(install);
	header->addWidget(add);
	header->addWidget(more);
	outer->addLayout(header);
	connect(add, &QToolButton::clicked, this, [this] { emit actionRequested(QStringLiteral("new")); });

	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Filter extensions (@enabled, @disabled, @dev)"));
	m_search->setClearButtonEnabled(true);
	outer->addWidget(m_search);

	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	m_status->hide();
	outer->addWidget(m_status);

	// Shown while nothing is installed.
	m_empty = new QWidget(this);
	auto *emptyLayout = new QVBoxLayout(m_empty);
	emptyLayout->setContentsMargins(4, 12, 4, 4);
	emptyLayout->setSpacing(8);
	auto *emptyText = new QLabel(tr("No extensions are installed. Install an extension you made from a .rytex file or a download link, or create one with New Extension."), m_empty);
	emptyText->setObjectName(QStringLiteral("Muted"));
	emptyText->setWordWrap(true);
	auto *fromFile = new QPushButton(RYTE_THEME.icon(QStringLiteral("file")), tr("Install from File…"), m_empty);
	auto *fromUrl = new QPushButton(RYTE_THEME.icon(QStringLiteral("download")), tr("Install from Download Link…"), m_empty);
	auto *create = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("New Extension…"), m_empty);
	emptyLayout->addWidget(emptyText);
	emptyLayout->addWidget(fromFile);
	emptyLayout->addWidget(fromUrl);
	emptyLayout->addWidget(create);
	emptyLayout->addStretch();
	connect(fromFile, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("installFile")); });
	connect(fromUrl, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("installUrl")); });
	connect(create, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("new")); });
	outer->addWidget(m_empty, 1);

	m_list = new QListWidget(this);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
	outer->addWidget(m_list, 1);

	connect(m_search, &QLineEdit::textChanged, this, &ExtensionsPanel::rebuild);
	connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
		const QString id = item->data(Qt::UserRole).toString();
		if (!id.isEmpty()) {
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
}

void ExtensionsPanel::setSearch(const QString &text)
{
	m_search->setText(text);
}

void ExtensionsPanel::refresh()
{
	rebuild();
}

void ExtensionsPanel::addHeader(const QString &title, int count)
{
	auto *item = new QListWidgetItem(m_list);
	item->setFlags(Qt::NoItemFlags);
	auto *label = new QLabel(QStringLiteral("%1  ·  %2").arg(title).arg(count), m_list);
	label->setObjectName(QStringLiteral("PanelTitle"));
	label->setContentsMargins(4, 10, 0, 2);
	item->setSizeHint(QSize(0, label->sizeHint().height()));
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
	item->setSizeHint(QSize(0, row->sizeHint().height()));
	m_list->setItemWidget(item, row);
}

void ExtensionsPanel::rebuild()
{
	const int scroll = m_list->verticalScrollBar()->value();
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
				|| (text == QLatin1String("@dev") && e.location != ExtensionInfo::Development)) {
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
	const auto section = [this](const QString &title, const QStringList &ids) {
		if (ids.isEmpty()) {
			return;
		}
		addHeader(title, int(ids.size()));
		for (const QString &id : ids) {
			addInstalled(id);
		}
	};
	section(tr("DEVELOPMENT"), dev);
	section(tr("INSTALLED"), installed);
	section(tr("WORKSPACE"), workspace);

	const bool none = manager.extensions().isEmpty();
	m_empty->setVisible(none);
	m_list->setVisible(!none);
	m_search->setVisible(!none);
	QStringList status;
	if (!none && !manager.isAvailable()) {
		status << tr("The extension host is not installed: only themes, snippets, languages and other declarative parts of extensions work.");
	} else if (!none && !Settings::boolValue("extensions.enabled")) {
		status << tr("Running extensions is turned off in Settings › Extensions.");
	}
	if (!none && m_list->count() == 0) {
		status << tr("No installed extension matches.");
	}
	m_status->setText(status.join(QLatin1Char('\n')));
	m_status->setVisible(!status.isEmpty());
	m_list->verticalScrollBar()->setValue(scroll);
}
