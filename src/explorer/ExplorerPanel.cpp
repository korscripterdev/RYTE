#include "explorer/ExplorerPanel.h"

#include "core/Settings.h"
#include "editor/Languages.h"
#include "explorer/AnimatedTree.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"
#include "ui/FileDecorations.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QSettings>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

QVariant ExplorerModel::data(const QModelIndex &index, int role) const
{
	if (index.column() == 0 && role == Qt::ForegroundRole) {
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(filePath(index), isDir(index));
		if (d.color.isValid()) {
			return d.color;
		}
		if (fileName(index).startsWith(QLatin1Char('.'))) {
			return RYTE_THEME.theme().color("textMuted");
		}
	}
	if (index.column() == 0 && role == Qt::DecorationRole) {
		if (!Settings::boolValue("explorer.fileIcons")) {
			return QVariant();
		}
		const QString path = filePath(index);
		const bool mono = Settings::stringValue("workbench.iconTheme") == QLatin1String("mono");
		if (isDir(index)) {
			return mono ? RYTE_THEME.icon(QStringLiteral("folder")) : RYTE_THEME.icon(QStringLiteral("folder"), RYTE_THEME.theme().color("accent"));
		}
		const bool pdf = path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive);
		if (mono) {
			return RYTE_THEME.icon(pdf ? QStringLiteral("pdf") : Languages::isFontFile(path) ? QStringLiteral("font") : Languages::isImageFile(path) ? QStringLiteral("image")
				: Languages::isAudioFile(path) ? QStringLiteral("music") : Languages::isVideoFile(path) ? QStringLiteral("video") : QStringLiteral("file"));
		}
		if (pdf) {
			return RYTE_THEME.icon(QStringLiteral("pdf"), RYTE_THEME.theme().color("error"));
		}
		if (Languages::isFontFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("font"), RYTE_THEME.theme().color("syntaxConstant"));
		}
		if (Languages::isImageFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("image"), RYTE_THEME.theme().color("syntaxString"));
		}
		if (Languages::isAudioFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("music"), RYTE_THEME.theme().color("syntaxType"));
		}
		if (Languages::isVideoFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("video"), RYTE_THEME.theme().color("syntaxKeyword"));
		}
		const QString colorKey = Languages::forFile(path).iconColorKey;
		if (!colorKey.isEmpty()) {
			return RYTE_THEME.icon(QStringLiteral("file-code"), RYTE_THEME.theme().color(colorKey));
		}
		return RYTE_THEME.icon(QStringLiteral("file"));
	}
	if (index.column() == 0 && role == Qt::ToolTipRole) {
		const QString tip = FileDecorations::instance().forPath(filePath(index), isDir(index)).tooltip;
		return tip.isEmpty() ? filePath(index) : filePath(index) + QStringLiteral(" • ") + tip;
	}
	return QFileSystemModel::data(index, role);
}

namespace {

// Draws the decoration badge ("2, M", "●") after the file name, like VS Code.
class DecorationDelegate : public QStyledItemDelegate
{
public:
	DecorationDelegate(ExplorerModel *model, QSortFilterProxyModel *filter, QObject *parent)
		: QStyledItemDelegate(parent)
		, m_model(model)
		, m_filter(filter)
	{
	}

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		if (!Settings::boolValue("explorer.decorations.badges")) {
			QStyledItemDelegate::paint(painter, option, index);
			return;
		}
		const QModelIndex source = m_filter->mapToSource(index);
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(m_model->filePath(source), m_model->isDir(source));
		const int width = FileDecorations::badgeWidth(d, option.font);
		if (width == 0) {
			QStyledItemDelegate::paint(painter, option, index);
			return;
		}
		// Shrink the text so it is elided before the badge, but keep the full-width hover/selection background.
		QStyleOptionViewItem opt = option;
		initStyleOption(&opt, index);
		const QWidget *view = opt.widget;
		QStyle *style = view ? view->style() : QApplication::style();
		style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, view);
		QStyleOptionViewItem textOpt = opt;
		textOpt.rect.setRight(textOpt.rect.right() - width);
		textOpt.backgroundBrush = Qt::NoBrush;
		textOpt.state &= ~(QStyle::State_MouseOver | QStyle::State_Selected | QStyle::State_HasFocus);
		style->drawControl(QStyle::CE_ItemViewItem, &textOpt, painter, view);
		FileDecorations::paintBadge(painter, opt.rect.adjusted(0, 0, -6, 0), d, opt.font);
	}

private:
	ExplorerModel *m_model;
	QSortFilterProxyModel *m_filter;
};

} // namespace

ExplorerFilter::ExplorerFilter(ExplorerModel *source, QObject *parent)
	: QSortFilterProxyModel(parent)
	, m_source(source)
{
	setSourceModel(source);
	setDynamicSortFilter(true);
	setRecursiveFilteringEnabled(false);
	reload();
}

void ExplorerFilter::reload()
{
	m_exclude.clear();
	for (const QString &pattern : Settings::listValue("files.exclude")) {
		if (!pattern.trimmed().isEmpty()) {
			m_exclude << QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern.trimmed(), QRegularExpression::UnanchoredWildcardConversion),
				QRegularExpression::CaseInsensitiveOption);
		}
	}
	m_showHidden = Settings::boolValue("explorer.showHiddenFiles");
	m_sort = Settings::stringValue("explorer.sortOrder");
	invalidate();
	sort(0, Qt::AscendingOrder);
}

bool ExplorerFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
	const QModelIndex index = m_source->index(sourceRow, 0, sourceParent);
	const QString name = m_source->fileName(index);
	if (!m_showHidden && name.startsWith(QLatin1Char('.'))) {
		return false;
	}
	for (const QRegularExpression &re : m_exclude) {
		const QRegularExpressionMatch m = re.match(name);
		if (m.hasMatch() && m.capturedLength() == name.size()) {
			return false;
		}
	}
	return true;
}

bool ExplorerFilter::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
	const bool leftDir = m_source->isDir(left);
	const bool rightDir = m_source->isDir(right);
	if (m_sort != QLatin1String("mixed") && leftDir != rightDir) {
		return leftDir;
	}
	if (m_sort == QLatin1String("type") && !leftDir && !rightDir) {
		const int bySuffix = QString::compare(QFileInfo(m_source->fileName(left)).suffix(), QFileInfo(m_source->fileName(right)).suffix(), Qt::CaseInsensitive);
		if (bySuffix != 0) {
			return bySuffix < 0;
		}
	}
	if (m_sort == QLatin1String("modified")) {
		const QDateTime a = m_source->lastModified(left);
		const QDateTime b = m_source->lastModified(right);
		if (a != b) {
			return a > b; // newest first
		}
	}
	return QString::compare(m_source->fileName(left), m_source->fileName(right), Qt::CaseInsensitive) < 0;
}

bool ExplorerFilter::dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent)
{
	if (Settings::boolValue("explorer.confirmDragAndDrop") && data && data->hasUrls()) {
		const QString target = m_source->filePath(mapToSource(parent));
		QStringList names;
		for (const QUrl &url : data->urls()) {
			names << QFileInfo(url.toLocalFile()).fileName();
		}
		auto *window = QApplication::activeWindow();
		if (QMessageBox::question(window, tr("Move Files"), tr("Move %1 into '%2'?").arg(names.join(QStringLiteral(", ")), QFileInfo(target).fileName()))
			!= QMessageBox::Yes) {
			return false;
		}
	}
	return QSortFilterProxyModel::dropMimeData(data, action, row, column, parent);
}

ExplorerPanel::ExplorerPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 8, 6, 6);
	layout->setSpacing(4);

	auto *header = new QHBoxLayout;
	m_title = new QLabel(tr("EXPLORER"), this);
	m_title->setObjectName(QStringLiteral("PanelTitle"));
	auto *newFile = new QToolButton(this);
	newFile->setIcon(RYTE_THEME.icon(QStringLiteral("plus")));
	newFile->setToolTip(tr("New File"));
	auto *newFolder = new QToolButton(this);
	newFolder->setIcon(RYTE_THEME.icon(QStringLiteral("folder")));
	newFolder->setToolTip(tr("New Folder"));
	auto *refresh = new QToolButton(this);
	refresh->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	refresh->setToolTip(tr("Refresh"));
	header->addWidget(m_title, 1);
	header->addWidget(newFile);
	header->addWidget(newFolder);
	header->addWidget(refresh);
	layout->addLayout(header);

	m_stack = new QStackedWidget(this);
	auto *empty = new QWidget(m_stack);
	auto *emptyLayout = new QVBoxLayout(empty);
	auto *emptyText = new QLabel(tr("No folder opened."), empty);
	emptyText->setObjectName(QStringLiteral("Muted"));
	auto *openButton = new QPushButton(tr("Open Folder"), empty);
	openButton->setObjectName(QStringLiteral("Primary"));
	emptyLayout->addWidget(emptyText);
	emptyLayout->addWidget(openButton);
	emptyLayout->addStretch();
	m_stack->addWidget(empty);

	// One tree per workspace folder.
	m_rootsHost = new QSplitter(Qt::Vertical, m_stack);
	m_rootsHost->setChildrenCollapsible(false);
	m_rootsHost->setHandleWidth(4);
	m_stack->addWidget(m_rootsHost);
	layout->addWidget(m_stack, 1);

	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("explorer.")) || key.startsWith(QLatin1String("workbench.tree.")) || key == QLatin1String("files.exclude")
			|| key == QLatin1String("workbench.iconTheme")) {
			applySettings();
		}
	});
	connect(openButton, &QPushButton::clicked, this, &ExplorerPanel::openFolderRequested);
	connect(newFile, &QToolButton::clicked, this, [this] {
		if (Root *r = activeRoot()) {
			createEntry(directoryFor(r, r->tree->currentIndex()), false);
		}
	});
	connect(newFolder, &QToolButton::clicked, this, [this] {
		if (Root *r = activeRoot()) {
			createEntry(directoryFor(r, r->tree->currentIndex()), true);
		}
	});
	connect(refresh, &QToolButton::clicked, this, [this] {
		GitService::instance().refresh();
		for (const Root &r : std::as_const(m_roots)) {
			r.tree->viewport()->update();
		}
	});
	const auto repaint = [this] {
		for (const Root &r : std::as_const(m_roots)) {
			r.tree->viewport()->update();
		}
	};
	connect(&GitService::instance(), &GitService::statusChanged, this, repaint);
	connect(&FileDecorations::instance(), &FileDecorations::changed, this, repaint);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, repaint);
}

ExplorerPanel::Root *ExplorerPanel::createRoot(const QString &path, const QString &name, bool withHeader)
{
	Root r;
	r.path = path;
	r.box = new QWidget(m_rootsHost);
	auto *box = new QVBoxLayout(r.box);
	box->setContentsMargins(0, 0, 0, 0);
	box->setSpacing(0);
	if (withHeader) {
		r.header = new QToolButton(r.box);
		r.header->setObjectName(QStringLiteral("SectionHeader"));
		r.header->setText((name.isEmpty() ? QFileInfo(path).fileName() : name).toUpper());
		r.header->setToolTip(QDir::toNativeSeparators(path));
		r.header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		r.header->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-down")));
		r.header->setIconSize(QSize(12, 12));
		r.header->setAutoRaise(true);
		r.header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		r.header->setContextMenuPolicy(Qt::CustomContextMenu);
		r.header->setStyleSheet(QStringLiteral("QToolButton#SectionHeader { text-align: left; font-weight: 600; padding: 3px 2px; color: %1; }")
									.arg(RYTE_THEME.theme().color("textMuted").name()));
		box->addWidget(r.header);
	}
	r.model = new ExplorerModel(r.box);
	r.model->setReadOnly(false);
	r.model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
	r.filter = new ExplorerFilter(r.model, r.box);
	r.tree = new AnimatedTree(r.box);
	r.tree->setModel(r.filter);
	r.tree->setHeaderHidden(true);
	for (int c = 1; c < 4; ++c) {
		r.tree->hideColumn(c);
	}
	r.tree->setAnimated(true);
	r.tree->setIconSize(QSize(16, 16));
	r.tree->setUniformRowHeights(true);
	r.tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
	r.tree->setDefaultDropAction(Qt::MoveAction);
	r.tree->setItemDelegate(new DecorationDelegate(r.model, r.filter, r.tree));
	r.tree->setContextMenuPolicy(Qt::CustomContextMenu);
	box->addWidget(r.tree, 1);
	r.model->setRootPath(path);
	m_rootsHost->addWidget(r.box);
	m_roots << r;
	Root *root = &m_roots.last();
	applySettings(root);

	AnimatedTree *tree = r.tree;
	const QString rootPath = path;
	auto findRoot = [this, tree]() -> Root * {
		for (Root &x : m_roots) {
			if (x.tree == tree) {
				return &x;
			}
		}
		return nullptr;
	};
	connect(tree, &QTreeView::doubleClicked, this, [this, findRoot](const QModelIndex &index) {
		Root *x = findRoot();
		if (x && !isDir(x, index) && !Settings::boolValue("explorer.openOnSingleClick")) {
			emit fileActivated(pathOf(x, index));
		}
	});
	connect(tree, &QTreeView::clicked, this, [this, findRoot](const QModelIndex &index) {
		Root *x = findRoot();
		if (x && !isDir(x, index) && Settings::boolValue("explorer.openOnSingleClick")) {
			emit fileActivated(pathOf(x, index));
		}
	});
	connect(tree, &QTreeView::activated, this, [this, findRoot, tree](const QModelIndex &index) {
		// Keyboard activation (Enter); mouse clicks are handled above.
		Root *x = findRoot();
		if (x && !isDir(x, index) && QApplication::mouseButtons() == Qt::NoButton && tree->hasFocus()) {
			emit fileActivated(pathOf(x, index));
		}
	});
	connect(tree, &QTreeView::customContextMenuRequested, this, [this, findRoot](const QPoint &pos) {
		if (Root *x = findRoot()) {
			showContextMenu(x, pos);
		}
	});
	tree->installEventFilter(this);
	connect(r.model, &QFileSystemModel::fileRenamed, this, [this](const QString &dir, const QString &from, const QString &to) {
		emit fileRenamed(dir + QLatin1Char('/') + from, dir + QLatin1Char('/') + to);
	});
	if (r.header) {
		QToolButton *headerButton = r.header;
		connect(headerButton, &QToolButton::clicked, this, [tree, headerButton] {
			tree->setVisible(!tree->isVisible());
			headerButton->setIcon(RYTE_THEME.icon(tree->isVisible() ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
		});
		connect(headerButton, &QToolButton::customContextMenuRequested, this, [this, headerButton, rootPath](const QPoint &pos) {
			QMenu menu(this);
			menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("New File…"), this, [this, rootPath] { createEntry(rootPath, false); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("folder")), tr("New Folder…"), this, [this, rootPath] { createEntry(rootPath, true); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("search")), tr("Find in Folder…"), this, [this, rootPath] { emit findInFolderRequested(rootPath); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Open in Terminal"), this, [this, rootPath] { emit openTerminalAt(rootPath); });
			menu.addSeparator();
			menu.addAction(RYTE_THEME.icon(QStringLiteral("folder-open")), tr("Add Folder to Workspace…"), this, &ExplorerPanel::addFolderRequested);
			menu.addAction(RYTE_THEME.icon(QStringLiteral("close")), tr("Remove Folder from Workspace"), this, [this, rootPath] { emit removeFolderRequested(rootPath); });
			menu.exec(headerButton->mapToGlobal(pos));
		});
	}
	return root;
}

void ExplorerPanel::clearRoots()
{
	for (Root &r : m_roots) {
		r.box->hide();
		r.box->deleteLater();
	}
	m_roots.clear();
	m_activeRoot = 0;
}

ExplorerPanel::Root *ExplorerPanel::activeRoot()
{
	if (m_roots.isEmpty()) {
		return nullptr;
	}
	return &m_roots[qBound(0, m_activeRoot, int(m_roots.size()) - 1)];
}

ExplorerPanel::Root *ExplorerPanel::rootFor(const QString &path)
{
	Root *best = nullptr;
	const QString clean = QDir::cleanPath(path);
	for (Root &r : m_roots) {
		const bool inside = clean == r.path || clean.startsWith(r.path + QLatin1Char('/'));
		if (inside && (!best || r.path.size() > best->path.size())) {
			best = &r;
		}
	}
	return best;
}

bool ExplorerPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::FocusIn) {
		for (int i = 0; i < m_roots.size(); ++i) {
			if (watched == m_roots[i].tree) {
				m_activeRoot = i;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

QWidget *ExplorerPanel::addSection(const QString &id, const QString &title, QWidget *content, bool above, int height)
{
	auto *box = qobject_cast<QVBoxLayout *>(layout());
	auto *header = new QToolButton(this);
	header->setObjectName(QStringLiteral("SectionHeader"));
	header->setText(title);
	header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	header->setIconSize(QSize(12, 12));
	header->setAutoRaise(true);
	header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	header->setStyleSheet(QStringLiteral("QToolButton#SectionHeader { text-align: left; font-weight: 600; padding: 3px 2px; color: %1; }")
							  .arg(RYTE_THEME.theme().color("textMuted").name()));
	content->setParent(this);
	content->setFixedHeight(height);
	const QString key = QStringLiteral("explorer/collapsed/") + id;
	const auto apply = [header, content, key](bool collapsed) {
		content->setVisible(!collapsed);
		header->setIcon(RYTE_THEME.icon(collapsed ? QStringLiteral("chevron-right") : QStringLiteral("chevron-down")));
		QSettings().setValue(key, collapsed);
	};
	apply(QSettings().value(key, false).toBool());
	connect(header, &QToolButton::clicked, this, [content, apply] { apply(content->isVisible()); });
	if (above) {
		// Between the panel title and the folder tree.
		const int at = box->indexOf(m_stack);
		box->insertWidget(at, header);
		box->insertWidget(at + 1, content);
	} else {
		box->addWidget(header);
		box->addWidget(content);
	}
	return header;
}

void ExplorerPanel::setRoot(const QString &path)
{
	setRoots(path.isEmpty() ? QStringList() : QStringList { path }, {}, QString());
}

void ExplorerPanel::setRoots(const QStringList &folders, const QStringList &names, const QString &title)
{
	clearRoots();
	if (folders.isEmpty()) {
		m_stack->setCurrentIndex(0);
		m_title->setText(tr("EXPLORER"));
		return;
	}
	const bool multi = folders.size() > 1;
	for (int i = 0; i < folders.size(); ++i) {
		createRoot(QDir::cleanPath(folders.at(i)), names.value(i), multi);
	}
	m_title->setText((multi ? (title.isEmpty() ? tr("Untitled (Workspace)") : title) : QFileInfo(folders.first()).fileName()).toUpper());
	m_stack->setCurrentIndex(1);
}

void ExplorerPanel::revealFile(const QString &path)
{
	Root *r = rootFor(path);
	if (!r) {
		return;
	}
	const QModelIndex index = r->filter->mapFromSource(r->model->index(path));
	if (index.isValid()) {
		r->tree->setVisible(true);
		r->tree->scrollTo(index);
		r->tree->setCurrentIndex(index);
	}
}

QString ExplorerPanel::directoryFor(const Root *root, const QModelIndex &index) const
{
	if (!index.isValid()) {
		return root ? root->path : QString();
	}
	return isDir(root, index) ? pathOf(root, index) : QFileInfo(pathOf(root, index)).absolutePath();
}

QString ExplorerPanel::pathOf(const Root *root, const QModelIndex &index) const
{
	return root->model->filePath(root->filter->mapToSource(index));
}

bool ExplorerPanel::isDir(const Root *root, const QModelIndex &index) const
{
	return root->model->isDir(root->filter->mapToSource(index));
}

void ExplorerPanel::applySettings()
{
	for (Root &r : m_roots) {
		applySettings(&r);
	}
}

void ExplorerPanel::applySettings(Root *root)
{
	AnimatedTree *tree = root->tree;
	tree->setIndentation(Settings::intValue("workbench.tree.indent"));
	const bool drag = Settings::boolValue("explorer.dragAndDrop");
	tree->setDragDropMode(drag ? QAbstractItemView::DragDrop : QAbstractItemView::NoDragDrop);
	const int pad = Settings::intValue("workbench.tree.rowHeight");
	tree->setStyleSheet(pad > 0 ? QStringLiteral("QTreeView::item { padding-top: %1px; padding-bottom: %1px; }").arg(pad / 2 + pad % 2) : QString());
	root->filter->reload();
	tree->setRootIndex(root->filter->mapFromSource(root->model->index(root->path)));
	tree->viewport()->update();
}

void ExplorerPanel::createEntry(const QString &directory, bool folder)
{
	if (directory.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, folder ? tr("New Folder") : tr("New File"), tr("Name"), QLineEdit::Normal, QString(), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	const QString path = QDir(directory).filePath(name);
	if (folder) {
		QDir().mkpath(path);
	} else {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile f(path);
		if (!f.exists() && f.open(QIODevice::WriteOnly)) {
			f.close();
		}
		emit fileActivated(path);
	}
	revealFile(path);
}

void ExplorerPanel::showContextMenu(Root *root, const QPoint &pos)
{
	AnimatedTree *tree = root->tree;
	const QModelIndex index = tree->indexAt(pos);
	const QString path = index.isValid() ? pathOf(root, index) : root->path;
	const QString dir = directoryFor(root, index);
	const QString rootPath = root->path;
	QMenu menu(this);
	menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("New File…"), this, [this, dir] { createEntry(dir, false); });
	menu.addAction(RYTE_THEME.icon(QStringLiteral("folder")), tr("New Folder…"), this, [this, dir] { createEntry(dir, true); });
	menu.addSeparator();
	if (index.isValid()) {
		menu.addAction(tr("Rename"), this, [tree, index] { tree->edit(index); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Move to Trash"), this, [this, path] {
			if (!Settings::boolValue("files.confirmDelete")
				|| QMessageBox::question(this, tr("Move to Trash"), tr("Move '%1' to the trash?").arg(QFileInfo(path).fileName())) == QMessageBox::Yes) {
				QFile::moveToTrash(path);
			}
		});
		menu.addSeparator();
	}
	if (index.isValid() && !isDir(root, index)) {
		menu.addAction(tr("Select for Compare"), this, [this, path] { m_compareWith = path; });
		if (!m_compareWith.isEmpty() && m_compareWith != path && QFileInfo::exists(m_compareWith)) {
			menu.addAction(RYTE_THEME.icon(QStringLiteral("split")), tr("Compare with '%1'").arg(QFileInfo(m_compareWith).fileName()), this,
				[this, path] { emit compareRequested(m_compareWith, path); });
		}
		menu.addSeparator();
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("html") || suffix == QLatin1String("htm") || suffix == QLatin1String("xhtml") || suffix == QLatin1String("md")) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("eye")), tr("Open Preview"), this, [this, path] { emit previewRequested(path); });
		menu.addSeparator();
	}
	menu.addAction(tr("Copy Path"), this, [path] { QApplication::clipboard()->setText(QDir::toNativeSeparators(path)); });
	menu.addAction(tr("Copy Relative Path"), this, [rootPath, path] { QApplication::clipboard()->setText(QDir(rootPath).relativeFilePath(path)); });
#ifdef Q_OS_MACOS
	menu.addAction(tr("Reveal in Finder"), this, [path] { QProcess::startDetached(QStringLiteral("open"), { QStringLiteral("-R"), path }); });
#elif defined(Q_OS_WIN)
	menu.addAction(tr("Reveal in File Explorer"), this, [path] {
		QProcess::startDetached(QStringLiteral("explorer.exe"), { QStringLiteral("/select,"), QDir::toNativeSeparators(path) });
	});
#else
	menu.addAction(tr("Open Containing Folder"), this, [dir] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); });
#endif
	menu.addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Open in Terminal"), this, [this, dir] { emit openTerminalAt(dir); });
	if (isDir(root, index) || !index.isValid()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("search")), tr("Find in Folder…"), this, [this, dir] { emit findInFolderRequested(dir); });
	}
	if (contextMenuHook) {
		contextMenuHook(&menu, path, isDir(root, index) || !index.isValid());
	}
	menu.exec(tree->viewport()->mapToGlobal(pos));
}

std::function<void(QMenu *menu, const QString &path, bool folder)> ExplorerPanel::contextMenuHook;
