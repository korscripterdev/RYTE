#include "extensions/ExtensionDetails.h"

#include "extensions/ExtensionManager.h"
#include "extensions/ExtensionsPanel.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QTextBrowser>
#include "ui/ReadableBrowser.h"
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString readText(const QString &folder, const QStringList &names)
{
	for (const QString &name : names) {
		QFile f(QDir(folder).filePath(name));
		if (f.open(QIODevice::ReadOnly)) {
			return QString::fromUtf8(f.readAll());
		}
	}
	return QString();
}

QString escape(const QString &s)
{
	return s.toHtmlEscaped();
}

QString table(const QStringList &headers, const QList<QStringList> &rows)
{
	if (rows.isEmpty()) {
		return QString();
	}
	QString html = QStringLiteral("<table cellspacing='0' cellpadding='4' width='100%'><tr>");
	for (const QString &h : headers) {
		html += QStringLiteral("<th align='left'>%1</th>").arg(escape(h));
	}
	html += QStringLiteral("</tr>");
	for (const QStringList &row : rows) {
		html += QStringLiteral("<tr>");
		for (const QString &cell : row) {
			html += QStringLiteral("<td>%1</td>").arg(escape(cell));
		}
		html += QStringLiteral("</tr>");
	}
	return html + QStringLiteral("</table>");
}

} // namespace

ExtensionDetails::ExtensionDetails(const QString &extensionId, QWidget *parent)
	: EditorTab(parent)
	, m_id(extensionId)
{
	build();
	connect(&ExtensionManager::instance(), &ExtensionManager::extensionsChanged, this, &ExtensionDetails::refresh);
	refresh();
}

QString ExtensionDetails::title() const
{
	if (const ExtensionInfo *e = ExtensionManager::instance().find(m_id)) {
		return tr("Extension: %1").arg(e->manifest.displayName);
	}
	return tr("Extension: %1").arg(m_id);
}

void ExtensionDetails::build()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(28, 22, 28, 8);
	outer->setSpacing(10);
	auto *header = new QHBoxLayout;
	header->setSpacing(18);
	m_icon = new QLabel(this);
	m_icon->setFixedSize(96, 96);
	m_icon->setAlignment(Qt::AlignCenter);
	header->addWidget(m_icon, 0, Qt::AlignTop);
	auto *text = new QVBoxLayout;
	text->setSpacing(4);
	m_name = new QLabel(this);
	m_name->setObjectName(QStringLiteral("Heading"));
	m_meta = new QLabel(this);
	m_meta->setObjectName(QStringLiteral("Muted"));
	m_meta->setTextInteractionFlags(Qt::TextBrowserInteraction);
	m_meta->setOpenExternalLinks(true);
	m_description = new QLabel(this);
	m_description->setWordWrap(true);
	m_buttons = new QHBoxLayout;
	m_buttons->setSpacing(6);
	text->addWidget(m_name);
	text->addWidget(m_meta);
	text->addWidget(m_description);
	text->addLayout(m_buttons);
	text->addStretch();
	header->addLayout(text, 1);
	outer->addLayout(header);

	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	const auto browser = [this] {
		auto *b = new ReadableBrowser(m_tabs);
		b->setOpenExternalLinks(true);
		b->setMaxContentWidth(860);
		return b;
	};
	m_readme = browser();
	m_contributions = browser();
	m_changelog = browser();
	m_info = browser();
	m_tabs->addTab(m_readme, tr("Details"));
	m_tabs->addTab(m_contributions, tr("Features"));
	m_tabs->addTab(m_changelog, tr("Changelog"));
	m_tabs->addTab(m_info, tr("Runtime Status"));
	outer->addWidget(m_tabs, 1);
}

void ExtensionDetails::showMarkdown(QTextBrowser *view, const QString &markdown, const QString &baseFolder)
{
	if (!baseFolder.isEmpty()) {
		view->setSearchPaths({ baseFolder });
	}
	view->setMarkdown(markdown);
	if (auto *readable = qobject_cast<ReadableBrowser *>(view)) {
		readable->applyReadableFormat();
	}
	const Theme &t = RYTE_THEME.theme();
	ReadableBrowser::styleMarkdown(view->document(), t.color("surfaceAlt"), t.color("border"), t.color("textMuted"));
}

void ExtensionDetails::refresh()
{
	auto &manager = ExtensionManager::instance();
	const ExtensionInfo *e = manager.find(m_id);
	// Buttons
	while (QLayoutItem *item = m_buttons->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	const auto button = [this](const QString &text, bool primary = false) {
		auto *b = new QPushButton(text, this);
		if (primary) {
			b->setObjectName(QStringLiteral("Primary"));
		}
		m_buttons->addWidget(b);
		return b;
	};
	if (e) {
		const ExtensionManifest &m = e->manifest;
		m_name->setText(m.displayName);
		QStringList meta { m.publisher, QStringLiteral("v") + m.version, m.id };
		if (!m.license.isEmpty()) {
			meta << m.license;
		}
		if (!m.repository.isEmpty()) {
			meta << QStringLiteral("<a href='%1'>%2</a>").arg(m.repository.toHtmlEscaped(), tr("Repository"));
		}
		m_meta->setText(meta.join(QStringLiteral("  ·  ")));
		m_description->setText(m.description);
		QPixmap pm(m.icon);
		if (!m.icon.isEmpty() && m.icon.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
			pm = RYTE_THEME.pixmap(m.icon, 88);
		}
		if (pm.isNull()) {
			pm = RYTE_THEME.pixmap(QStringLiteral("extensions"), 72, RYTE_THEME.theme().color("textMuted"));
		} else {
			const qreal dpr = qApp->devicePixelRatio();
			pm = pm.scaled(QSize(88, 88) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			pm.setDevicePixelRatio(dpr);
		}
		m_icon->setPixmap(pm);

		const QString id = m_id;
		if (e->error.isEmpty()) {
			QPushButton *toggle = button(e->enabled ? tr("Disable") : tr("Enable"), !e->enabled);
			connect(toggle, &QPushButton::clicked, this, [id, enabled = e->enabled] { ExtensionManager::instance().setEnabled(id, !enabled); });
		}
		if (e->location == ExtensionInfo::User) {
			QPushButton *remove = button(tr("Uninstall"));
			connect(remove, &QPushButton::clicked, this, [this, id] {
				QString error;
				if (!ExtensionManager::instance().uninstall(id, &error)) {
					emit message(error, true);
				}
			});
		}
		QPushButton *reload = button(tr("Reload"));
		connect(reload, &QPushButton::clicked, this, [id] { ExtensionManager::instance().reloadExtension(id); });
		if (!m.configuration.isEmpty()) {
			QPushButton *settings = button(tr("Settings"));
			connect(settings, &QPushButton::clicked, this, [this, id] { emit settingsRequested(id); });
		}
		QPushButton *folder = button(tr("Open Folder"));
		connect(folder, &QPushButton::clicked, this, [path = e->path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
		m_buttons->addStretch();

		// README and changelog from the extension folder.
		QString readme = readText(e->path, { QStringLiteral("README.md"), QStringLiteral("readme.md"), QStringLiteral("README") });
		if (readme.isEmpty()) {
			readme = tr("This extension has no README.");
		}
		showMarkdown(m_readme, readme, e->path);
		const QString changelog = readText(e->path, { QStringLiteral("CHANGELOG.md"), QStringLiteral("changelog.md") });
		showMarkdown(m_changelog, changelog.isEmpty() ? tr("No changelog.") : changelog, e->path);

		// Contributions
		QString html;
		const auto section = [&html](const QString &title, const QString &body) {
			if (!body.isEmpty()) {
				html += QStringLiteral("<h3>%1</h3>").arg(title.toHtmlEscaped()) + body;
			}
		};
		QList<QStringList> rows;
		for (const ExtensionCommand &c : m.commands) {
			rows << QStringList { c.command, c.category.isEmpty() ? c.title : c.category + QStringLiteral(": ") + c.title };
		}
		section(tr("Commands"), table({ tr("ID"), tr("Title") }, rows));
		rows.clear();
		for (const ExtensionKeybinding &k : m.keybindings) {
			rows << QStringList { k.command, k.key, k.mac, k.when };
		}
		section(tr("Keyboard Shortcuts"), table({ tr("Command"), tr("Key"), tr("macOS"), tr("When") }, rows));
		rows.clear();
		for (const QJsonValue &v : m.configuration) {
			const QJsonObject props = v.toObject().value(QStringLiteral("properties")).toObject();
			for (auto it = props.constBegin(); it != props.constEnd(); ++it) {
				const QJsonObject p = it.value().toObject();
				rows << QStringList { it.key(), p.value(QStringLiteral("description")).toString(p.value(QStringLiteral("markdownDescription")).toString()) };
			}
		}
		section(tr("Settings"), table({ tr("Key"), tr("Description") }, rows));
		rows.clear();
		for (const QJsonValue &v : m.themes) {
			rows << QStringList { v.toObject().value(QStringLiteral("label")).toString(), v.toObject().value(QStringLiteral("uiTheme")).toString() };
		}
		section(tr("Color Themes"), table({ tr("Name"), tr("Base") }, rows));
		rows.clear();
		for (const QJsonValue &v : m.languages) {
			const QJsonObject l = v.toObject();
			QStringList exts;
			for (const QJsonValue &x : l.value(QStringLiteral("extensions")).toArray()) {
				exts << x.toString();
			}
			rows << QStringList { l.value(QStringLiteral("id")).toString(), exts.join(QStringLiteral(", ")) };
		}
		section(tr("Languages"), table({ tr("ID"), tr("File Extensions") }, rows));
		rows.clear();
		for (const QJsonValue &v : m.snippets) {
			rows << QStringList { v.toObject().value(QStringLiteral("language")).toString(), v.toObject().value(QStringLiteral("path")).toString() };
		}
		section(tr("Snippets"), table({ tr("Language"), tr("File") }, rows));
		rows.clear();
		for (const ExtensionView &view : m.views) {
			rows << QStringList { view.id, view.name, view.container };
		}
		section(tr("Views"), table({ tr("ID"), tr("Name"), tr("Container") }, rows));
		rows.clear();
		for (const ExtensionLanguageServer &s : m.languageServers) {
			rows << QStringList { s.languages.join(QStringLiteral(", ")), s.command };
		}
		section(tr("Language Servers"), table({ tr("Languages"), tr("Command") }, rows));
		if (html.isEmpty()) {
			html = tr("This extension contributes nothing declaratively; everything it adds comes from its code.").toHtmlEscaped();
		}
		m_contributions->setHtml(html);

		// Runtime status
		QStringList info;
		const QString location = e->location == ExtensionInfo::Development ? tr("Development folder")
			: e->location == ExtensionInfo::Workspace					   ? tr("Workspace")
																		   : tr("Installed");
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Location:"), escape(location));
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Folder:"), escape(QDir::toNativeSeparators(e->path)));
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Status:"),
			escape(!e->error.isEmpty()		  ? tr("Error")
					: !e->enabled			  ? tr("Disabled")
					: !e->activationError.isEmpty() ? tr("Failed to activate")
					: e->active				  ? (m.hasCode() ? tr("Running") : tr("Active"))
											  : tr("Not activated yet")));
		if (!e->error.isEmpty()) {
			info << QStringLiteral("<b>%1</b> %2").arg(tr("Error:"), escape(e->error));
		}
		if (!e->activationError.isEmpty()) {
			info << QStringLiteral("<b>%1</b><pre>%2</pre>").arg(tr("Activation error:"), escape(e->activationError));
		}
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Entry script:"), m.main.isEmpty() ? tr("none (declarative extension)") : escape(m.main));
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Activation events:"), escape(m.activationEvents.join(QStringLiteral(", "))));
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Requested permissions:"), m.permissions.isEmpty() ? tr("none") : escape(m.permissions.join(QStringLiteral(", "))));
		info << QStringLiteral("<b>%1</b> %2").arg(tr("Granted permissions:"),
			e->grantedPermissions.isEmpty() ? tr("none") : escape(e->grantedPermissions.join(QStringLiteral(", "))));
		if (m.vscode) {
			info << tr("This is a VS Code extension. RYTE runs its code with the RYTE API, which has the same names as VS Code's; parts that need Node.js modules are not available.").toHtmlEscaped();
		}
		QStringList log;
		for (const QString &line : manager.hostLog().split(QLatin1Char('\n'))) {
			if (line.contains(m.id + QStringLiteral(": "))) {
				log << line;
			}
		}
		if (!log.isEmpty()) {
			info << QStringLiteral("<h3>%1</h3><pre>%2</pre>").arg(tr("Log"), escape(log.mid(qMax(0, int(log.size()) - 200)).join(QLatin1Char('\n'))));
		}
		m_info->setHtml(info.join(QStringLiteral("<br>")));
		emit titleChanged();
		return;
	}

	// Uninstalled while this page was open.
	m_name->setText(m_id);
	m_meta->clear();
	m_description->setText(tr("This extension is not installed."));
	m_icon->setPixmap(RYTE_THEME.pixmap(QStringLiteral("extensions"), 72, RYTE_THEME.theme().color("textMuted")));
	m_buttons->addStretch();
	for (QTextBrowser *view : { m_readme, m_contributions, m_changelog, m_info }) {
		view->clear();
	}
	emit titleChanged();
}
