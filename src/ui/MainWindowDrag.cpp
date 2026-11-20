// Drag and drop onto the editor area: files open in a group or a new split, Shift+drop
// inserts paths, images dropped on Markdown become links, and editor tabs can be pulled
// out of their bar into another group or a split on any side.
#include "ui/MainWindow.h"

#include <QMenu>

#include "core/Settings.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/EditorTab.h"
#include "editor/MarkdownAssets.h"
#include "theme/ThemeManager.h"
#include "ui/DropOverlay.h"
#include "ui/EditorGroup.h"
#include "ui/EditorSplitter.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QUrl>
#include <QSplitter>
#include <QTabBar>
#include <QTabWidget>

namespace {

const QLatin1String kTabMime("application/x-ryte-editor-tab");

QString zoneText(DropZone zone)
{
	switch (zone) {
	case DropZone::Left:
		return MainWindow::tr("Split Left");
	case DropZone::Right:
		return MainWindow::tr("Split Right");
	case DropZone::Top:
		return MainWindow::tr("Split Up");
	case DropZone::Bottom:
		return MainWindow::tr("Split Down");
	case DropZone::Center:
		break;
	}
	return {};
}

// A small rounded label with the tab's title that follows the cursor while dragging.
QPixmap tabPixmap(const QString &title, const QIcon &icon, const QFont &font, qreal dpr)
{
	const Theme &t = RYTE_THEME.theme();
	const QFontMetrics fm(font);
	const int iconSize = 16;
	const QSize size(qMin(320, fm.horizontalAdvance(title) + iconSize + 30), fm.height() + 14);
	QPixmap pixmap(size * dpr);
	pixmap.setDevicePixelRatio(dpr);
	pixmap.fill(Qt::transparent);
	QPainter p(&pixmap);
	p.setRenderHint(QPainter::Antialiasing);
	QColor background = t.color("elevated");
	background.setAlpha(235);
	p.setBrush(background);
	p.setPen(QPen(t.color("accent"), 1));
	p.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 7, 7);
	icon.paint(&p, QRect(10, (size.height() - iconSize) / 2, iconSize, iconSize));
	p.setFont(font);
	p.setPen(t.color("text"));
	const QRect text(iconSize + 18, 0, size.width() - iconSize - 26, size.height());
	p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(title, Qt::ElideMiddle, text.width()));
	return pixmap;
}

// Path to put in a document for a dropped file: relative to the document's folder, or to
// the workspace for an untitled file.
QString insertablePath(const CodeEditor *editor, const QString &path)
{
	QString base = editor->filePath().isEmpty() ? Workspace::paths().value(0) : QFileInfo(editor->filePath()).absolutePath();
	if (base.isEmpty()) {
		return QDir::fromNativeSeparators(path);
	}
	return QDir(base).relativeFilePath(path);
}

QString readText(const QString &path, int limit = 64 * 1024)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(limit)) : QString();
}

// The line that brings a dropped source file into the document: #include, import, using …
QString importLine(const CodeEditor *editor, const QString &file)
{
	const QString lang = editor->language().id;
	const QFileInfo fi(file);
	const QString rel = insertablePath(editor, file);
	const QString suffix = fi.suffix().toLower();
	const QString base = fi.completeBaseName();
	QString noExt = rel;
	if (!suffix.isEmpty() && noExt.endsWith(QLatin1Char('.') + fi.suffix())) {
		noExt.chop(fi.suffix().size() + 1);
	}
	const auto declared = [&](const QString &pattern) {
		const QRegularExpressionMatch m = QRegularExpression(pattern, QRegularExpression::MultilineOption).match(readText(file));
		return m.hasMatch() ? m.captured(1) : QString();
	};
	if (lang == QLatin1String("c") || lang == QLatin1String("cpp") || lang == QLatin1String("objective-c")) {
		return QStringLiteral("#include \"%1\"").arg(rel);
	}
	if (lang == QLatin1String("python")) {
		QString root = Workspace::paths().value(0);
		QString module = root.isEmpty() ? noExt : QDir(root).relativeFilePath(fi.absolutePath() + QLatin1Char('/') + base);
		module.replace(QLatin1Char('/'), QLatin1Char('.'));
		return QStringLiteral("import %1").arg(module);
	}
	if (lang.startsWith(QLatin1String("javascript")) || lang.startsWith(QLatin1String("typescript")) || lang == QLatin1String("vue")) {
		QString path = suffix == QLatin1String("css") || suffix == QLatin1String("scss") || suffix == QLatin1String("json") ? rel : noExt;
		if (!path.startsWith(QLatin1Char('.'))) {
			path.prepend(QStringLiteral("./"));
		}
		if (suffix == QLatin1String("css") || suffix == QLatin1String("scss")) {
			return QStringLiteral("import '%1';").arg(path);
		}
		QString name = base;
		static const QRegularExpression notIdentifier(QStringLiteral("[^A-Za-z0-9_$]"));
		name.replace(notIdentifier, QStringLiteral("_"));
		return QStringLiteral("import %1 from '%2';").arg(name, path);
	}
	if (lang == QLatin1String("css") || lang == QLatin1String("scss") || lang == QLatin1String("less")) {
		return QStringLiteral("@import \"%1\";").arg(rel);
	}
	if (lang == QLatin1String("html")) {
		if (suffix == QLatin1String("css")) {
			return QStringLiteral("<link rel=\"stylesheet\" href=\"%1\">").arg(rel);
		}
		if (suffix == QLatin1String("js") || suffix == QLatin1String("mjs")) {
			return QStringLiteral("<script src=\"%1\"></script>").arg(rel);
		}
		return QStringLiteral("<a href=\"%1\">%2</a>").arg(rel, fi.fileName());
	}
	if (lang == QLatin1String("java") || lang == QLatin1String("kotlin")) {
		const QString package = declared(QStringLiteral("^\\s*package\\s+([\\w.]+)"));
		const QString name = package.isEmpty() ? base : package + QLatin1Char('.') + base;
		return lang == QLatin1String("java") ? QStringLiteral("import %1;").arg(name) : QStringLiteral("import %1").arg(name);
	}
	if (lang == QLatin1String("csharp")) {
		const QString ns = declared(QStringLiteral("^\\s*namespace\\s+([\\w.]+)"));
		return ns.isEmpty() ? rel : QStringLiteral("using %1;").arg(ns);
	}
	if (lang == QLatin1String("go")) {
		const QString root = Workspace::paths().value(0);
		const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("^module\\s+(\\S+)"), QRegularExpression::MultilineOption)
											  .match(readText(QDir(root).filePath(QStringLiteral("go.mod"))));
		const QString dir = QDir(root).relativeFilePath(fi.absolutePath());
		return QStringLiteral("import \"%1\"").arg(m.hasMatch() ? (dir == QLatin1String(".") ? m.captured(1) : m.captured(1) + QLatin1Char('/') + dir) : dir);
	}
	if (lang == QLatin1String("rust")) {
		return QStringLiteral("mod %1;").arg(base);
	}
	if (lang == QLatin1String("php")) {
		return QStringLiteral("require_once __DIR__ . '/%1';").arg(rel);
	}
	if (lang == QLatin1String("ruby")) {
		return QStringLiteral("require_relative '%1'").arg(noExt);
	}
	if (lang == QLatin1String("lua")) {
		return QStringLiteral("require(\"%1\")").arg(QString(noExt).replace(QLatin1Char('/'), QLatin1Char('.')));
	}
	if (lang == QLatin1String("markdown")) {
		return QStringLiteral("[%1](%2)").arg(fi.fileName(), rel);
	}
	return rel;
}

// Images dropped on web code: an <img> tag in HTML, url(…) in style sheets.
QString imageReference(const CodeEditor *editor, const QString &file)
{
	const QString lang = editor->language().id;
	const QString rel = insertablePath(editor, file);
	if (lang == QLatin1String("css") || lang == QLatin1String("scss") || lang == QLatin1String("less")) {
		return QStringLiteral("url(\"%1\")").arg(rel);
	}
	return QStringLiteral("<img src=\"%1\" alt=\"%2\">").arg(rel, QFileInfo(file).completeBaseName());
}

bool isWebLanguage(const QString &lang)
{
	static const QStringList web = { QStringLiteral("html"), QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less"), QStringLiteral("vue"),
		QStringLiteral("javascriptreact"), QStringLiteral("typescriptreact"), QStringLiteral("php"), QStringLiteral("svelte"), QStringLiteral("astro") };
	return web.contains(lang);
}

} // namespace

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls()) {
		event->acceptProposedAction();
	}
}

void MainWindow::dropEvent(QDropEvent *event)
{
	QStringList dropped;
	for (const QUrl &url : event->mimeData()->urls()) {
		dropped << url.toLocalFile();
	}
	if (singleFileBlocks(dropped)) {
		return;
	}
	for (const QUrl &url : event->mimeData()->urls()) {
		const QString path = url.toLocalFile();
		if (QFileInfo(path).isDir()) {
			openFolder(path);
		} else {
			openFile(path);
		}
	}
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
	if (auto *menu = qobject_cast<QMenu *>(watched); menu && menuHelpClick(menu, event)) {
		return true;
	}
	const QEvent::Type type = event->type();
	// "Ln 12, Col 3" in the status bar: a click opens Go to Line.
	if (type == QEvent::MouseButtonRelease && watched == m_cursorStatus) {
		goToLine();
		return true;
	}
	if (type == QEvent::DragLeave) {
		m_dropOverlayHide.start();
		return QMainWindow::eventFilter(watched, event);
	}
	if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop) {
		return QMainWindow::eventFilter(watched, event);
	}
	auto *widget = qobject_cast<QWidget *>(watched);
	if (widget && widget->window() == this && handleDrag(widget, event)) {
		return true;
	}
	return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::handleDrag(QWidget *widget, QEvent *event)
{
	const QEvent::Type type = event->type();
	QTabWidget *group = nullptr;
	CodeEditor *editor = nullptr;
	for (QWidget *w = widget; w && !group; w = w->parentWidget()) {
		if (!editor) {
			editor = qobject_cast<CodeEditor *>(w);
		}
		if (auto *tabs = qobject_cast<QTabWidget *>(w); tabs && m_groups.contains(tabs)) {
			group = tabs;
		}
	}
	auto *drop = static_cast<QDropEvent *>(event);
	const QMimeData *data = drop->mimeData();
	if (!group || !data) {
		return false;
	}
	const QPoint pos = group->mapFromGlobal(widget->mapToGlobal(drop->position().toPoint()));
	const bool overTabBar = pos.y() <= group->tabBar()->geometry().bottom();
	const bool canSplit = m_groups.size() < qMax(1, Settings::intValue("workbench.editor.maxGroups"));
	DropZone zone = overTabBar || !canSplit ? DropZone::Center : dropZoneAt(group->size(), pos);

	// Editor tabs dragged out of a tab bar.
	if (data->hasFormat(kTabMime)) {
		QList<EditorTab *> tabs;
		const QList<QByteArray> ids = data->data(kTabMime).split(',');
		for (EditorTab *t : allTabs()) {
			if (ids.contains(QByteArray::number(quintptr(t)))) {
				tabs << t;
			}
		}
		EditorTab *tab = tabs.value(0);
		QTabWidget *source = tab ? groupOf(tab) : nullptr;
		const bool nothingToDo = !source || (zone == DropZone::Center && source == group)
			|| (zone != DropZone::Center && source == group && group->count() == int(tabs.size()));
		if (nothingToDo) {
			m_dropOverlay->hide();
			drop->ignore();
			return true;
		}
		drop->setDropAction(Qt::CopyAction);
		drop->accept();
		m_dropOverlayHide.stop();
		if (type != QEvent::Drop) {
			const QString what = tabs.size() == 1 ? tab->title() : tr("%n editor(s)", nullptr, int(tabs.size()));
			m_dropOverlay->showOver(group, zone, zone == DropZone::Center ? tr("Move %1 here").arg(what) : zoneText(zone),
				zone == DropZone::Center ? tab->iconName() : QStringLiteral("split"));
		} else {
			m_dropOverlay->hide();
			// Moved after the drag returns: the source group may close, and its tab bar is
			// still inside QDrag::exec().
			PendingTabDrop pending;
			for (EditorTab *t : std::as_const(tabs)) {
				pending.tabs << t;
			}
			pending.group = group;
			pending.zone = int(zone);
			m_pendingTabDrop = pending;
		}
		return true;
	}

	if (!data->hasUrls()) {
		return false;
	}
	QStringList paths;
	for (const QUrl &url : data->urls()) {
		const QString path = url.toLocalFile();
		if (path.isEmpty() || !QFileInfo::exists(path)) {
			return false;
		}
		paths << path;
	}
	if (!m_singleFile.isEmpty()) {
		// Single-file mode takes no dropped files at all, not even as inserted paths.
		drop->ignore();
		if (type == QEvent::Drop) {
			singleFileBlocks(paths);
		}
		return true;
	}
	// Shift+drop puts the paths in the document, Alt+drop an import line; images dropped on
	// Markdown become links, on HTML / CSS <img> and url().
	const bool editable = editor && !editor->isReadOnly();
	const bool insertPaths = editable && (drop->modifiers() & Qt::ShiftModifier);
	const bool insertImports = editable && !insertPaths && (drop->modifiers() & Qt::AltModifier);
	bool allImages = true;
	for (const QString &path : std::as_const(paths)) {
		allImages = allImages && MarkdownAssets::isImage(path);
	}
	const bool images = editable && !insertPaths && !insertImports && allImages && !editor->filePath().isEmpty()
		&& editor->language().id == QLatin1String("markdown") && Settings::boolValue("markdown.pasteImages");
	const bool webImages = editable && !insertPaths && !insertImports && allImages && isWebLanguage(editor->language().id);
	if (insertPaths || insertImports || images || webImages) {
		zone = DropZone::Center;
	}
	// Always a copy: a move would make the explorer delete the dragged file.
	drop->setDropAction(Qt::CopyAction);
	drop->accept();
	m_dropOverlayHide.stop();
	if (type != QEvent::Drop) {
		QString text;
		QString icon = QStringLiteral("split");
		if (insertPaths) {
			text = tr("Insert %n path(s)", nullptr, int(paths.size()));
			icon = QStringLiteral("file-code");
		} else if (insertImports) {
			text = tr("Insert %n import(s)", nullptr, int(paths.size()));
			icon = QStringLiteral("file-code");
		} else if (images || webImages) {
			text = tr("Insert %n image link(s)", nullptr, int(paths.size()));
			icon = QStringLiteral("image");
		} else if (zone != DropZone::Center) {
			text = zoneText(zone);
		} else {
			text = paths.size() == 1 ? tr("Open %1").arg(QFileInfo(paths.first()).fileName()) : tr("Open %n file(s)", nullptr, int(paths.size()));
			icon = paths.size() == 1 && QFileInfo(paths.first()).isDir() ? QStringLiteral("folder-open") : QStringLiteral("file");
		}
		m_dropOverlay->showOver(group, zone, text, icon);
		return true;
	}

	m_dropOverlay->hide();
	if (insertPaths || insertImports || images || webImages) {
		const QPoint at = editor->viewport()->mapFromGlobal(widget->mapToGlobal(drop->position().toPoint()));
		editor->setTextCursor(editor->cursorForPosition(at));
		editor->setFocus();
		if (images) {
			editor->insertImageLinks(paths);
		} else if (insertImports || webImages) {
			QStringList lines;
			for (const QString &path : std::as_const(paths)) {
				lines << (webImages ? imageReference(editor, path) : importLine(editor, path));
			}
			editor->textCursor().insertText(lines.join(QLatin1Char('\n')));
		} else {
			QStringList relative;
			for (const QString &path : std::as_const(paths)) {
				relative << insertablePath(editor, path);
			}
			editor->textCursor().insertText(relative.join(QLatin1Char(' ')));
		}
		return true;
	}
	QTabWidget *target = zone == DropZone::Center ? group : splitGroup(group, int(zone));
	setActiveGroup(target);
	for (const QString &path : std::as_const(paths)) {
		if (QFileInfo(path).isDir()) {
			openFolder(path);
			continue;
		}
		EditorTab *opened = openFile(path);
		// A file already open elsewhere is focused there; give the new split its own view.
		if (opened && target->count() == 0 && groupOf(opened) != target) {
			if (auto *code = qobject_cast<CodeEditorTab *>(opened)) {
				auto *view = new CodeEditorTab(code, target);
				wireCodeTab(view);
				setActiveGroup(target);
				addTab(view, true, target);
			}
		}
	}
	if (target->count() == 0 && m_groups.size() > 1) {
		removeGroup(target);
	}
	return true;
}

QList<EditorTab *> MainWindow::tabsToDrag(EditorTab *tab) const
{
	QList<EditorTab *> tabs;
	auto *group = qobject_cast<EditorGroup *>(groupOf(tab));
	if (group && group->decoratedTabBar()->isSelected(tab)) {
		for (QWidget *page : group->decoratedTabBar()->selectedPages()) {
			if (auto *t = qobject_cast<EditorTab *>(page)) {
				tabs << t;
			}
		}
	}
	if (tabs.isEmpty()) {
		tabs << tab;
	}
	return tabs;
}

void MainWindow::dragTab(EditorTab *tab)
{
	QTabWidget *source = groupOf(tab);
	if (!source) {
		return;
	}
	const QList<EditorTab *> tabs = tabsToDrag(tab);
	QByteArrayList ids;
	for (EditorTab *t : tabs) {
		ids << QByteArray::number(quintptr(t));
	}
	auto *mime = new QMimeData;
	mime->setData(kTabMime, ids.join(','));
	// The files themselves: dropped on the terminal they become paths, on Finder / Explorer or
	// a chat window a copy of the file.
	QList<QUrl> urls;
	for (EditorTab *t : tabs) {
		if (!t->filePath().isEmpty() && QFileInfo(t->filePath()).isFile()) {
			urls << QUrl::fromLocalFile(t->filePath());
		}
	}
	if (!urls.isEmpty()) {
		mime->setUrls(urls);
	}
	auto *drag = new QDrag(source);
	drag->setMimeData(mime);
	const int index = source->indexOf(tab);
	const QString title = tabs.size() == 1 ? tab->title() : tr("%n editor(s)", nullptr, int(tabs.size()));
	const QPixmap pixmap = tabPixmap(title, source->tabIcon(index), source->tabBar()->font(), devicePixelRatioF());
	drag->setPixmap(pixmap);
	drag->setHotSpot(QPoint(pixmap.width() / int(pixmap.devicePixelRatio()) / 2, pixmap.height() / int(pixmap.devicePixelRatio()) / 2));
	m_pendingTabDrop = PendingTabDrop();
	// Copy only: other apps must never move (delete) the file.
	const Qt::DropAction action = drag->exec(Qt::CopyAction);
	drag->deleteLater();
	// Let go outside every RYTE window: the tab becomes a window of its own.
	if (action == Qt::IgnoreAction && m_pendingTabDrop.tabs.isEmpty() && !frameGeometry().contains(QCursor::pos())
		&& QApplication::widgetAt(QCursor::pos()) == nullptr) {
		QList<EditorTab *> alive;
		for (EditorTab *t : tabs) {
			if (allTabs().contains(t)) {
				alive << t;
			}
		}
		tearOffTabs(alive);
		return;
	}
	applyPendingTabDrop();
}

void MainWindow::applyPendingTabDrop()
{
	m_dropOverlayHide.stop();
	m_dropOverlay->hide();
	const PendingTabDrop pending = m_pendingTabDrop;
	m_pendingTabDrop = PendingTabDrop();
	QList<EditorTab *> tabs;
	for (const QPointer<EditorTab> &t : pending.tabs) {
		if (t && groupOf(t)) {
			tabs << t;
		}
	}
	if (tabs.isEmpty() || !pending.group) {
		return;
	}
	if (auto *bar = qobject_cast<EditorGroup *>(groupOf(tabs.first()))) {
		bar->decoratedTabBar()->clearSelection();
	}
	const auto zone = DropZone(pending.zone);
	QTabWidget *target = zone == DropZone::Center ? pending.group.data() : splitGroup(pending.group, pending.zone);
	for (EditorTab *t : std::as_const(tabs)) {
		moveTabToGroup(t, target);
	}
}

QTabWidget *MainWindow::splitGroup(QTabWidget *beside, int edge)
{
	auto *parent = qobject_cast<QSplitter *>(beside->parentWidget());
	if (!parent) {
		return beside;
	}
	const auto zone = DropZone(edge);
	const Qt::Orientation orientation = zone == DropZone::Left || zone == DropZone::Right ? Qt::Horizontal : Qt::Vertical;
	const bool after = zone == DropZone::Right || zone == DropZone::Bottom;
	const QList<int> sizes = parent->sizes();
	const int count = parent->count();
	const int index = parent->indexOf(beside);

	QTabWidget *group = createGroup(); // added to m_editorSplit; moved below
	if (parent->orientation() == orientation || count == 1) {
		// Same direction: one more group in this row (or column), taking half of its neighbor.
		parent->setOrientation(orientation);
		parent->insertWidget(index + (after ? 1 : 0), group);
		QList<int> newSizes = sizes;
		const int half = sizes.value(index) / 2;
		newSizes[index] = sizes.value(index) - half;
		newSizes.insert(index + (after ? 1 : 0), half);
		parent->setSizes(newSizes);
	} else {
		// Across: the neighbor becomes a splitter holding it and the new group.
		auto *nested = new EditorSplitter(orientation);
		nested->setHandleWidth(RYTE_THEME.theme().panelGap);
		nested->setChildrenCollapsible(false);
		parent->insertWidget(index, nested);
		nested->addWidget(after ? beside : group);
		nested->addWidget(after ? group : beside);
		nested->setSizes({ 1000, 1000 });
		parent->setSizes(sizes);
	}
	group->show();
	return group;
}

void MainWindow::moveTabToGroup(EditorTab *tab, QTabWidget *target)
{
	QTabWidget *source = groupOf(tab);
	if (!source || source == target) {
		return;
	}
	const int index = source->indexOf(tab);
	const QIcon icon = source->tabIcon(index);
	const QString text = source->tabText(index);
	const QString tip = source->tabToolTip(index);
	source->removeTab(index);
	const int at = target->addTab(tab, icon, text);
	target->setTabToolTip(at, tip);
	target->setCurrentIndex(at);
	setActiveGroup(target);
	if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
		code->editor()->setFocus();
	} else {
		tab->setFocus();
	}
	if (source->count() == 0 && m_groups.size() > 1) {
		removeGroup(source);
	}
	onCurrentTabChanged();
	refreshOpenEditors();
}

void MainWindow::removeGroup(QTabWidget *group)
{
	// Remember where the group was, so Reopen Closed Editor can bring it back (with its editors).
	if (auto *splitter = qobject_cast<QSplitter *>(group->parentWidget()); splitter && splitter->count() > 1) {
		const int index = splitter->indexOf(group);
		QWidget *beside = splitter->widget(index > 0 ? index - 1 : 1);
		ClosedGroup closed;
		closed.files = group->property("ryteClosedFiles").toStringList();
		const bool horizontal = splitter->orientation() == Qt::Horizontal;
		closed.zone = int(index > 0 ? (horizontal ? DropZone::Right : DropZone::Bottom) : (horizontal ? DropZone::Left : DropZone::Top));
		for (QTabWidget *g : std::as_const(m_groups)) {
			if (g != group && (g == beside || beside->isAncestorOf(g))) {
				closed.neighbor = g;
				break;
			}
		}
		if (!closed.files.isEmpty()) {
			m_closedGroups << closed;
			while (m_closedGroups.size() > 10) {
				m_closedGroups.removeFirst();
			}
		}
	}
	m_groups.removeAll(group);
	if (m_activeGroup == group) {
		m_activeGroup = m_groups.last();
	}
	auto *parent = qobject_cast<QSplitter *>(group->parentWidget());
	group->hide();
	group->setParent(nullptr);
	group->deleteLater();
	// A splitter left with one group gives its place back to that group.
	if (parent && parent != m_editorSplit) {
		auto *grand = qobject_cast<QSplitter *>(parent->parentWidget());
		if (grand && parent->count() <= 1) {
			QList<int> sizes = grand->sizes();
			const int index = grand->indexOf(parent);
			if (parent->count() == 1) {
				grand->insertWidget(index, parent->widget(0));
			} else {
				sizes.removeAt(index);
			}
			parent->hide();
			parent->setParent(nullptr);
			parent->deleteLater();
			grand->setSizes(sizes);
		}
	}
	// The top splitter holding just one splitter takes over its children.
	if (m_editorSplit->count() == 1) {
		if (auto *only = qobject_cast<QSplitter *>(m_editorSplit->widget(0))) {
			const QList<int> sizes = only->sizes();
			m_editorSplit->setOrientation(only->orientation());
			while (only->count() > 0) {
				m_editorSplit->addWidget(only->widget(0));
			}
			only->hide();
			only->setParent(nullptr);
			only->deleteLater();
			m_editorSplit->setSizes(sizes);
		}
	}
}
