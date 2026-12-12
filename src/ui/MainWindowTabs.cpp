// Tabs and editor groups: preview tabs, the tab menu, hover previews, labels for files
// with the same name, the editor limit, locked groups, tearing a tab off into its own
// window, the split layout saved with the session and reopening a closed group.
#include "ui/MainWindow.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/EditorTab.h"
#include "explorer/ExplorerPanel.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/DropOverlay.h"
#include "ui/EditorGroup.h"
#include "ui/EditorSplitter.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>

namespace {

constexpr int kExplorerSidePanel = 0; // SidePanels in MainWindow.cpp

QList<QPair<const char *, QColor>> tabColors()
{
	return {
		{ QT_TRANSLATE_NOOP("MainWindow", "Red"), QColor(0xef, 0x53, 0x50) },
		{ QT_TRANSLATE_NOOP("MainWindow", "Orange"), QColor(0xff, 0x98, 0x2e) },
		{ QT_TRANSLATE_NOOP("MainWindow", "Yellow"), QColor(0xf5, 0xc5, 0x18) },
		{ QT_TRANSLATE_NOOP("MainWindow", "Green"), QColor(0x4c, 0xc2, 0x6a) },
		{ QT_TRANSLATE_NOOP("MainWindow", "Blue"), QColor(0x42, 0x9b, 0xf5) },
		{ QT_TRANSLATE_NOOP("MainWindow", "Purple"), QColor(0xa8, 0x6b, 0xf0) },
	};
}

EditorGroup *asGroup(QTabWidget *group)
{
	return qobject_cast<EditorGroup *>(group);
}

} // namespace

// ---------------------------------------------------------------------------
// Preview tabs: a click in the explorer shows a file without piling up tabs
// ---------------------------------------------------------------------------

void MainWindow::openFilePreview(const QString &path)
{
	if (!Settings::boolValue("workbench.editor.enablePreview")) {
		openFile(path);
		return;
	}
	bool open = false;
	for (EditorTab *tab : allTabs()) {
		open = open || (!tab->filePath().isEmpty() && CodeEditorTab::samePath(tab->filePath(), path));
	}
	// The group's current preview tab makes room for the new one.
	if (!open) {
		QTabWidget *group = groupForNewEditor();
		for (int i = 0; i < group->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(group->widget(i));
			if (tab && tab->property("ryteTransient").toBool() && !tab->isModified()) {
				closeTab(tab);
				break;
			}
		}
	}
	m_openTransient = true;
	openFile(path);
	m_openTransient = false;
}

void MainWindow::keepTab(EditorTab *tab)
{
	if (tab && tab->property("ryteTransient").toBool()) {
		tab->setProperty("ryteTransient", false);
		if (QTabWidget *g = groupOf(tab)) {
			g->tabBar()->update();
			if (auto *group = asGroup(g)) {
				group->relayoutStrip();
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Tab menu
// ---------------------------------------------------------------------------

void MainWindow::showTabMenu(QTabWidget *group, int index, const QPoint &globalPos)
{
	auto *tab = qobject_cast<EditorTab *>(group->widget(index));
	if (!tab) {
		return;
	}
	auto *editorGroup = asGroup(group);
	QList<EditorTab *> selected;
	if (editorGroup && editorGroup->decoratedTabBar()->isSelected(tab)) {
		selected = tabsToDrag(tab);
	}
	QMenu menu(this);
	if (selected.size() > 1) {
		menu.addAction(tr("Close %n Selected Editor(s)", nullptr, int(selected.size())), this, [this, selected] {
			for (EditorTab *t : selected) {
				if (allTabs().contains(t) && !closeTab(t)) {
					break;
				}
			}
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("split")), tr("Move Selected to New Group"), this, [this, group, selected] {
			QTabWidget *target = splitGroup(group, int(DropZone::Right));
			for (EditorTab *t : selected) {
				moveTabToGroup(t, target);
			}
		});
		menu.addSeparator();
	}
	menu.addAction(tr("Close"), this, [this, tab] { closeTab(tab); });
	menu.addAction(tr("Close Others"), this, [this, group, tab] {
		setActiveGroup(group);
		group->setCurrentWidget(tab);
		closeOtherTabs();
	});
	if (tab->property("ryteTransient").toBool()) {
		menu.addAction(tr("Keep Open"), this, [this, tab] { keepTab(tab); });
	}
	menu.addAction(isPinned(tab) ? tr("Unpin") : tr("Pin"), this, [this, tab] { togglePinned(tab); });
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("split")), tr("Split Right"), this, [this, group, tab] {
		setActiveGroup(group);
		group->setCurrentWidget(tab);
		splitEditor();
	});
	menu.addAction(RYTE_THEME.icon(QStringLiteral("split")), tr("Split Down"), this, [this, group, tab] {
		setActiveGroup(group);
		group->setCurrentWidget(tab);
		splitEditorTo(int(DropZone::Bottom));
	});
	if (!tab->filePath().isEmpty()) {
		menu.addAction(tr("Open in New Window"), this, [this, tab] { tearOffTabs({ tab }); });
	}
	// Color marks tell "working on" from "just reading" at a glance.
	QMenu *colors = menu.addMenu(tr("Tab Color"));
	const QColor current = tab->property("ryteTabColor").value<QColor>();
	const QList<EditorTab *> targets = selected.size() > 1 ? selected : QList<EditorTab *> { tab };
	QAction *none = colors->addAction(tr("None"), this, [this, targets] {
		for (EditorTab *t : targets) {
			t->setProperty("ryteTabColor", QVariant());
			updateTabTitle(t);
		}
	});
	none->setCheckable(true);
	none->setChecked(!current.isValid());
	for (const auto &c : tabColors()) {
		QPixmap dot(12, 12);
		dot.fill(c.second);
		QAction *a = colors->addAction(QIcon(dot), tr(c.first), this, [this, targets, color = c.second] {
			for (EditorTab *t : targets) {
				t->setProperty("ryteTabColor", color);
				updateTabTitle(t);
			}
		});
		a->setCheckable(true);
		a->setChecked(current == c.second);
	}
	menu.addSeparator();
	const bool locked = editorGroup && editorGroup->isLocked();
	menu.addAction(locked ? tr("Unlock Group") : tr("Lock Group"), this, [this, group, locked] { setGroupLocked(group, !locked); });
	if (!tab->filePath().isEmpty()) {
		menu.addSeparator();
		menu.addAction(tr("Copy Path"), this, [tab] { QApplication::clipboard()->setText(QDir::toNativeSeparators(tab->filePath())); });
		menu.addAction(tr("Reveal in Explorer"), this, [this, tab] {
			showSidePanel(kExplorerSidePanel);
			m_explorer->revealFile(tab->filePath());
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Open in Terminal"), this, [this, tab] { openTerminalHere(tab->filePath()); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("folder-open")), tr("Open with Default Application"), this, [this, tab] { openWithDefaultApp(tab->filePath()); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy File Contents"), this, [this, tab] {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				QApplication::clipboard()->setText(code->editor()->toPlainText());
				notify(tr("Copied the contents of %1").arg(code->title()), Toast::Success);
			} else {
				copyFileContents(tab->filePath());
			}
		});
	}
	menu.exec(globalPos);
}

void MainWindow::tabListPicker(QTabWidget *group)
{
	QList<PaletteItem> items;
	for (int i = 0; i < group->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(group->widget(i));
		if (!tab) {
			continue;
		}
		QPointer<EditorTab> target(tab);
		items << PaletteItem { tabLabel(tab), tab->filePath().isEmpty() ? QString() : QDir::toNativeSeparators(QFileInfo(tab->filePath()).path()),
			tab->iconName(), [this, group, target] {
				if (target && groupOf(target) == group) {
					setActiveGroup(group);
					group->setCurrentWidget(target);
				}
			}, QString() };
	}
	m_palette->open(items, tr("Editors in this group (%n)", nullptr, group->count()));
}

// ---------------------------------------------------------------------------
// Hover preview and labels
// ---------------------------------------------------------------------------

QString MainWindow::tabPreviewHtml(QWidget *page) const
{
	auto *code = qobject_cast<CodeEditorTab *>(page);
	if (!code || !Settings::boolValue("workbench.editor.hoverPreview")) {
		return {};
	}
	const Theme &t = RYTE_THEME.theme();
	QStringList lines;
	for (QTextBlock b = code->editor()->document()->begin(); b.isValid() && lines.size() < 14; b = b.next()) {
		QString line = b.text();
		line.replace(QLatin1Char('\t'), QStringLiteral("    "));
		if (line.size() > 90) {
			line = line.left(89) + QStringLiteral("…");
		}
		lines << line.toHtmlEscaped();
	}
	const QString where = code->filePath().isEmpty() ? tr("not saved") : QDir::toNativeSeparators(code->filePath());
	return QStringLiteral("<div style='font-weight:600'>%1</div><div style='color:%2'>%3</div>"
						  "<pre style='font-family:\"%4\",monospace; font-size:11px; margin-top:6px'>%5</pre>")
		.arg(code->title().toHtmlEscaped(), t.color("textMuted").name(), where.toHtmlEscaped(), code->editor()->font().family(), lines.join(QLatin1Char('\n')));
}

// "index.ts" twice: add the folder that tells them apart ("index.ts · src", "index.ts · test").
QString MainWindow::tabLabel(EditorTab *tab) const
{
	const QString title = tab->title();
	const QString path = tab->filePath();
	if (path.isEmpty()) {
		return title;
	}
	QStringList others;
	for (EditorTab *t : allTabs()) {
		if (t != tab && t->title() == title && !t->filePath().isEmpty() && !CodeEditorTab::samePath(t->filePath(), path)) {
			others << QDir::fromNativeSeparators(QFileInfo(t->filePath()).absolutePath());
		}
	}
	if (others.isEmpty()) {
		return title;
	}
	// The shortest tail of the folder path no other tab shares.
	const QStringList parts = QDir::fromNativeSeparators(QFileInfo(path).absolutePath()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
	for (int n = 1; n <= parts.size(); ++n) {
		const QString tail = parts.mid(parts.size() - n).join(QLatin1Char('/'));
		bool unique = true;
		for (const QString &o : std::as_const(others)) {
			unique = unique && !(o.endsWith(QLatin1Char('/') + tail) || o == tail);
		}
		if (unique) {
			return QStringLiteral("%1 · %2").arg(title, tail);
		}
	}
	return QStringLiteral("%1 · %2").arg(title, parts.value(parts.size() - 1));
}

void MainWindow::refreshTabLabels()
{
	for (EditorTab *tab : allTabs()) {
		updateTabTitle(tab);
	}
}

// ---------------------------------------------------------------------------
// Editor limit, active group size, locked groups
// ---------------------------------------------------------------------------

void MainWindow::enforceTabLimit(QTabWidget *group)
{
	if (!group || !Settings::boolValue("workbench.editor.limit.enabled")) {
		return;
	}
	const int limit = qMax(1, Settings::intValue("workbench.editor.limit.value"));
	while (group->count() > limit) {
		// The saved, unpinned tab you looked at longest ago goes.
		EditorTab *oldest = nullptr;
		for (int i = 0; i < group->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(group->widget(i));
			if (!tab || tab == group->currentWidget() || tab->isModified() || isPinned(tab)) {
				continue;
			}
			if (!oldest || tab->property("ryteActivated").toULongLong() < oldest->property("ryteActivated").toULongLong()) {
				oldest = tab;
			}
		}
		if (!oldest || !closeTab(oldest)) {
			break;
		}
	}
}

void MainWindow::enlargeActiveGroup()
{
	if (m_groups.size() < 2 || !m_activeGroup) {
		return;
	}
	// In every splitter on the way up, the branch with the active group takes 60 %.
	QWidget *child = m_activeGroup;
	for (auto *splitter = qobject_cast<QSplitter *>(child->parentWidget()); splitter;
		 child = splitter, splitter = qobject_cast<QSplitter *>(splitter->parentWidget())) {
		const int n = splitter->count();
		if (n > 1) {
			QList<int> sizes = splitter->sizes();
			int total = 0;
			for (int s : std::as_const(sizes)) {
				total += s;
			}
			const int active = total * 6 / 10;
			for (int i = 0; i < n; ++i) {
				sizes[i] = splitter->widget(i) == child ? active : (total - active) / (n - 1);
			}
			splitter->setSizes(sizes);
		}
		if (splitter == m_editorSplit) {
			break;
		}
	}
}

QTabWidget *MainWindow::groupForNewEditor()
{
	auto *active = asGroup(m_activeGroup);
	if (!active || !active->isLocked()) {
		return m_activeGroup;
	}
	for (QTabWidget *g : std::as_const(m_groups)) {
		if (auto *group = asGroup(g); group && !group->isLocked()) {
			return g;
		}
	}
	if (m_groups.size() < qMax(1, Settings::intValue("workbench.editor.maxGroups"))) {
		return splitGroup(m_activeGroup, int(DropZone::Right));
	}
	return m_activeGroup;
}

void MainWindow::setGroupLocked(QTabWidget *group, bool locked, bool announce)
{
	auto *editorGroup = asGroup(group);
	if (!editorGroup) {
		return;
	}
	editorGroup->setLocked(locked);
	if (auto *button = group->findChild<QToolButton *>(QStringLiteral("GroupLock"))) {
		button->setVisible(locked);
	}
	editorGroup->relayoutStrip();
	if (announce) {
		notify(locked ? tr("Group locked: new editors open in another group.") : tr("Group unlocked."));
	}
}

// ---------------------------------------------------------------------------
// Tear-off: a tab dragged out of the window opens in a new RYTE window
// ---------------------------------------------------------------------------

void MainWindow::tearOffTabs(const QList<EditorTab *> &tabs)
{
	QStringList paths;
	for (EditorTab *tab : tabs) {
		if (tab->filePath().isEmpty()) {
			continue;
		}
		if (tab->isModified() && !saveTab(tab)) {
			return;
		}
		paths << tab->filePath();
	}
	if (paths.isEmpty()) {
		notify(tr("Save the file first to open it in a new window."), Toast::Warning);
		return;
	}
	for (EditorTab *tab : tabs) {
		if (!tab->filePath().isEmpty()) {
			closeTab(tab);
		}
	}
	QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList { QStringLiteral("--new-window") } + paths);
}

// ---------------------------------------------------------------------------
// Split layout saved with the session
// ---------------------------------------------------------------------------

QVariantMap MainWindow::editorLayout(QWidget *node) const
{
	QVariantMap map;
	if (auto *splitter = qobject_cast<QSplitter *>(node)) {
		QVariantList children;
		QVariantList sizes;
		for (int i = 0; i < splitter->count(); ++i) {
			// Empty groups are not worth bringing back.
			if (auto *group = qobject_cast<QTabWidget *>(splitter->widget(i)); group && group->count() == 0 && splitter->count() > 1) {
				continue;
			}
			children << editorLayout(splitter->widget(i));
			sizes << splitter->sizes().value(i);
		}
		if (children.size() == 1 && node != m_editorSplit) {
			return children.first().toMap();
		}
		map.insert(QStringLiteral("split"), splitter->orientation() == Qt::Horizontal ? QStringLiteral("h") : QStringLiteral("v"));
		map.insert(QStringLiteral("sizes"), sizes);
		map.insert(QStringLiteral("children"), children);
		return map;
	}
	auto *group = qobject_cast<QTabWidget *>(node);
	QStringList files;
	for (int i = 0; group && i < group->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(group->widget(i));
		if (tab && !tab->filePath().isEmpty() && (qobject_cast<CodeEditorTab *>(tab) || QFileInfo(tab->filePath()).isFile())) {
			files << tab->filePath();
		}
	}
	auto *current = group ? qobject_cast<EditorTab *>(group->currentWidget()) : nullptr;
	map.insert(QStringLiteral("files"), files);
	map.insert(QStringLiteral("current"), current ? current->filePath() : QString());
	map.insert(QStringLiteral("locked"), asGroup(group) && asGroup(group)->isLocked());
	return map;
}

bool MainWindow::restoreEditorLayout(const QVariantMap &layout)
{
	if (!layout.contains(QStringLiteral("split")) || m_groups.size() != 1) {
		return false; // a single group: the plain file list does the job
	}
	restoreLayoutNode(layout, m_groups.first());
	// a group of views that do not come back (AI Screen, Dev Studio home) or of deleted files would stay as a blank area
	for (QTabWidget *g : QList<QTabWidget *>(m_groups)) {
		if (g->count() == 0 && m_groups.size() > 1) removeGroup(g);
	}
	return true;
}

void MainWindow::restoreLayoutNode(const QVariantMap &node, QTabWidget *group)
{
	if (!node.contains(QStringLiteral("split"))) {
		for (const QString &path : node.value(QStringLiteral("files")).toStringList()) {
			openInGroup(path, group);
		}
		const QString current = node.value(QStringLiteral("current")).toString();
		for (int i = 0; i < group->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(group->widget(i));
			if (tab && !current.isEmpty() && CodeEditorTab::samePath(tab->filePath(), current)) {
				group->setCurrentIndex(i);
			}
		}
		if (node.value(QStringLiteral("locked")).toBool()) {
			setGroupLocked(group, true, false);
		}
		return;
	}
	const QVariantList children = node.value(QStringLiteral("children")).toList();
	const bool horizontal = node.value(QStringLiteral("split")).toString() == QLatin1String("h");
	QList<QTabWidget *> groups { group };
	for (int i = 1; i < children.size(); ++i) {
		groups << splitGroup(groups.last(), int(horizontal ? DropZone::Right : DropZone::Bottom));
	}
	if (auto *splitter = qobject_cast<QSplitter *>(group->parentWidget())) {
		QList<int> sizes;
		for (const QVariant &v : node.value(QStringLiteral("sizes")).toList()) {
			sizes << qMax(50, v.toInt());
		}
		if (sizes.size() == splitter->count()) {
			splitter->setSizes(sizes);
		}
	}
	for (int i = 0; i < children.size(); ++i) {
		restoreLayoutNode(children.at(i).toMap(), groups.at(i));
	}
}

// Opens a file in this group; a file already open elsewhere gets a second view here.
void MainWindow::openInGroup(const QString &path, QTabWidget *group)
{
	if (!QFileInfo::exists(path)) {
		return;
	}
	setActiveGroup(group);
	EditorTab *tab = openFile(path);
	if (tab && groupOf(tab) != group) {
		showSecondView(tab, group);
	}
}

// ---------------------------------------------------------------------------
// Reopen a closed group, go to editor N, flip the layout
// ---------------------------------------------------------------------------

bool MainWindow::reopenClosedGroup()
{
	while (!m_closedGroups.isEmpty()) {
		const ClosedGroup closed = m_closedGroups.last();
		QStringList files;
		for (const QString &f : closed.files) {
			if (QFileInfo::exists(f) && m_closedEditors.contains(f)) {
				files << f;
			}
		}
		// Only when the last closed editor belonged to that group; otherwise reopen editors one by one.
		if (files.isEmpty() || m_closedEditors.isEmpty() || !closed.files.contains(m_closedEditors.last())) {
			if (files.isEmpty()) {
				m_closedGroups.removeLast();
				continue;
			}
			return false;
		}
		m_closedGroups.removeLast();
		QTabWidget *neighbor = closed.neighbor ? closed.neighbor.data() : m_activeGroup;
		QTabWidget *group = m_groups.size() < qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? splitGroup(neighbor, closed.zone) : neighbor;
		for (const QString &f : std::as_const(files)) {
			m_closedEditors.removeAll(f);
			openInGroup(f, group);
		}
		return true;
	}
	return false;
}

void MainWindow::goToEditorIndex(int number)
{
	if (Settings::stringValue("workbench.editor.numberKeys") == QLatin1String("groups")) {
		if (number - 1 < m_groups.size()) {
			setActiveGroup(m_groups.at(number - 1));
			if (QWidget *w = m_activeGroup->currentWidget()) {
				w->setFocus();
			}
		}
		return;
	}
	// 9 is always the last tab, like in browsers.
	const int count = m_activeGroup->count();
	if (count > 0) {
		m_activeGroup->setCurrentIndex(number == 9 ? count - 1 : qMin(number - 1, count - 1));
	}
}

void MainWindow::flipEditorLayout()
{
	const auto flip = [](QSplitter *s) { s->setOrientation(s->orientation() == Qt::Horizontal ? Qt::Vertical : Qt::Horizontal); };
	flip(m_editorSplit);
	for (QSplitter *nested : m_editorSplit->findChildren<QSplitter *>()) {
		if (dynamic_cast<EditorSplitter *>(nested)) {
			flip(nested);
		}
	}
}
