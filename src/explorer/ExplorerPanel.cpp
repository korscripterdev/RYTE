#include "explorer/ExplorerPanel.h"
#include "ui/ArchiveViewer.h"
#include "ui/FileActions.h"
#include "ui/PackageDialog.h"
#include "core/Archives.h"
#include "explorer/TreeScreenshot.h"
#include "theme/FileIconTheme.h"

#include "core/Hangul.h"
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
#include <QPainter>
#include <QLineEdit>
#include <QItemSelectionModel>
#include <QDateTime>
#include <QDirIterator>
#include <QDropEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QFileDialog>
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

namespace ExplorerRules {

bool matches(const QStringList &rules, const QString &path)
{
	const QString name = QFileInfo(path).fileName();
	for (const QString &rule : rules) {
		const QString r = rule.trimmed();
		if (r.isEmpty()) {
			continue;
		}
		if (r.contains(QLatin1Char('/'))) {
			if (path == r || path.startsWith(r + QLatin1Char('/'))) {
				return true;
			}
		} else if (QRegularExpression(QRegularExpression::wildcardToRegularExpression(r), QRegularExpression::CaseInsensitiveOption).match(name).hasMatch()) {
			return true;
		}
	}
	return false;
}

QStringList toggled(QStringList rules, const QString &path)
{
	if (!rules.removeAll(path)) {
		rules << path;
	}
	return rules;
}

} // namespace ExplorerRules

QIcon ExplorerModel::iconFor(const QString &path, bool folder)
{
	if (FileIconTheme::isActive()) {
		if (const QIcon themed = FileIconTheme::icon(path, folder); !themed.isNull()) {
			return themed;
		}
	}
	const QString iconTheme = Settings::stringValue("workbench.iconTheme");
	const QString themeId = RYTE_THEME.theme().id;
	const QString suffix = folder ? QStringLiteral("<dir>") : QFileInfo(path).suffix().toLower();
	static QHash<QString, QIcon> iconCache;
	static QString cachedThemeKey;
	const QString themeKey = themeId + QLatin1Char('|') + iconTheme;
	if (cachedThemeKey != themeKey) {
		iconCache.clear();
		cachedThemeKey = themeKey;
	}
	const QString cacheKey = suffix.isEmpty() ? QFileInfo(path).fileName().toLower() : suffix;
	if (const auto it = iconCache.constFind(cacheKey); it != iconCache.constEnd()) {
		return *it;
	}

	QIcon result;
	const bool mono = iconTheme == QLatin1String("mono");
	if (folder) {
		result = mono ? RYTE_THEME.icon(QStringLiteral("folder")) : RYTE_THEME.icon(QStringLiteral("folder"), RYTE_THEME.theme().color("accent"));
	} else {
		const bool pdf = path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive);
		if (mono) {
			result = RYTE_THEME.icon(pdf ? QStringLiteral("pdf") : Languages::isFontFile(path) ? QStringLiteral("font") : Languages::isImageFile(path) ? QStringLiteral("image")
				: Languages::isAudioFile(path) ? QStringLiteral("music") : Languages::isVideoFile(path) ? QStringLiteral("video") : QStringLiteral("file"));
		} else if (pdf) {
			result = RYTE_THEME.icon(QStringLiteral("pdf"), RYTE_THEME.theme().color("error"));
		} else if (Languages::isFontFile(path)) {
			result = RYTE_THEME.icon(QStringLiteral("font"), RYTE_THEME.theme().color("syntaxConstant"));
		} else if (Languages::isImageFile(path)) {
			result = RYTE_THEME.icon(QStringLiteral("image"), RYTE_THEME.theme().color("syntaxString"));
		} else if (Languages::isAudioFile(path)) {
			result = RYTE_THEME.icon(QStringLiteral("music"), RYTE_THEME.theme().color("syntaxType"));
		} else if (Languages::isVideoFile(path)) {
			result = RYTE_THEME.icon(QStringLiteral("video"), RYTE_THEME.theme().color("syntaxKeyword"));
		} else {
			const QString colorKey = Languages::iconColorKeyForFile(path);
			result = !colorKey.isEmpty() ? RYTE_THEME.icon(QStringLiteral("file-code"), RYTE_THEME.theme().color(colorKey)) : RYTE_THEME.icon(QStringLiteral("file"));
		}
	}
	if (iconCache.size() < 512) {
		iconCache.insert(cacheKey, result);
	}
	return result;
}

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
		return Settings::boolValue("explorer.fileIcons") ? QVariant(iconFor(filePath(index), isDir(index))) : QVariant();
	}
	// Entries marked for screenshot mode look faded while the mode is off.
	if (index.column() == 0 && (role == Qt::FontRole || role == Qt::ForegroundRole) && !Settings::boolValue("explorer.screenshotMode")
		&& ExplorerRules::matches(Settings::listValue("explorer.screenshotHide"), filePath(index))) {
		if (role == Qt::ForegroundRole) {
			return RYTE_THEME.theme().color("textMuted");
		}
		QFont f = QFileSystemModel::data(index, role).value<QFont>();
		f.setItalic(true);
		return f;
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

	// Renaming selects the name without its extension (F2 on "main.cpp" selects "main").
	void setEditorData(QWidget *editor, const QModelIndex &index) const override
	{
		QStyledItemDelegate::setEditorData(editor, index);
		auto *line = qobject_cast<QLineEdit *>(editor);
		const QModelIndex source = m_filter->mapToSource(index);
		if (line && !m_model->isDir(source)) {
			const int dot = int(line->text().lastIndexOf(QLatin1Char('.')));
			if (dot > 0) {
				QTimer::singleShot(0, line, [line, dot] { line->setSelection(0, dot); });
			}
		}
	}

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		paintItem(painter, option, index);
		// Files changed on disk in the last minutes get a small dot.
		const QModelIndex source = m_filter->mapToSource(index);
		const int minutes = Settings::intValue("explorer.recentChangeMinutes");
		if (minutes > 0 && !m_model->isDir(source) && m_model->lastModified(source).secsTo(QDateTime::currentDateTime()) < minutes * 60) {
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(Qt::NoPen);
			painter->setBrush(RYTE_THEME.theme().color("accent"));
			const QRect r = option.rect;
			const int x = r.left() + option.fontMetrics.horizontalAdvance(index.data().toString()) + 30;
			painter->drawEllipse(QPointF(qMin(x, r.right() - 40), r.center().y() + 0.5), 2.5, 2.5);
			painter->restore();
		}
	}

	void paintItem(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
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
	const QStringList excludes = Settings::boolValue("explorer.applyExcludes") ? Settings::listValue("files.exclude") : QStringList();
	for (const QString &pattern : excludes) {
		if (!pattern.trimmed().isEmpty()) {
			m_exclude << QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern.trimmed(), QRegularExpression::UnanchoredWildcardConversion),
				QRegularExpression::CaseInsensitiveOption);
		}
	}
	m_showHidden = Settings::boolValue("explorer.showHiddenFiles");
	m_screenshotHidden = Settings::boolValue("explorer.screenshotMode") ? Settings::listValue("explorer.screenshotHide") : QStringList();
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
	return m_screenshotHidden.isEmpty() || !ExplorerRules::matches(m_screenshotHidden, m_source->filePath(index));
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
	if (m_sort == QLatin1String("size") && !leftDir && !rightDir) {
		const qint64 a = m_source->size(left);
		const qint64 b = m_source->size(right);
		if (a != b) {
			return a > b; // largest first
		}
	}
	if (m_sort == QLatin1String("modified")) {
		const QDateTime a = m_source->lastModified(left);
		const QDateTime b = m_source->lastModified(right);
		if (a != b) {
			return a > b; // newest first
		}
	}
	if (Settings::boolValue("explorer.naturalSort")) {
		return Hangul::naturalCompare(m_source->fileName(left), m_source->fileName(right)) < 0;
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
	auto *collapse = new QToolButton(this);
	collapse->setIcon(RYTE_THEME.icon(QStringLiteral("minus")));
	collapse->setToolTip(tr("Collapse Folders"));
	// The rest lives in a menu so the title keeps its room in a narrow sidebar.
	auto *more = new QToolButton(this);
	more->setIcon(RYTE_THEME.icon(QStringLiteral("more")));
	more->setToolTip(tr("More Actions…"));
	more->setPopupMode(QToolButton::InstantPopup);
	auto *moreMenu = new QMenu(more);
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("chevron-down")), tr("Expand All Folders"), this, &ExplorerPanel::expandAllFolders);
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("image")), tr("Screenshot of the Folder Tree…"), this, &ExplorerPanel::screenshotTree);
	moreMenu->addSeparator();
	m_hiddenToggle = moreMenu->addAction(tr("Show Hidden and Excluded Files"));
	m_hiddenToggle->setCheckable(true);
	m_hiddenToggle->setChecked(Settings::boolValue("explorer.showHiddenFiles") && !Settings::boolValue("explorer.applyExcludes"));
	m_revealToggle = moreMenu->addAction(tr("Show the Active File in the Explorer"));
	m_revealToggle->setCheckable(true);
	m_revealToggle->setChecked(Settings::boolValue("explorer.autoReveal"));
	moreMenu->addSeparator();
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("list-tree")), tr("Sort By…"), this, &ExplorerPanel::showSortMenu);
	more->setMenu(moreMenu);
	m_title->setMinimumWidth(0);
	header->addWidget(m_title, 1);
	header->addWidget(newFile);
	header->addWidget(newFolder);
	header->addWidget(refresh);
	header->addWidget(collapse);
	header->addWidget(more);
	layout->addLayout(header);
	connect(collapse, &QToolButton::clicked, this, [this] {
		for (const Root &r : std::as_const(m_roots)) {
			r.tree->collapseAll();
		}
	});
	connect(m_hiddenToggle, &QAction::toggled, this, [](bool on) {
		Settings::setValue(QStringLiteral("explorer.showHiddenFiles"), on);
		Settings::setValue(QStringLiteral("explorer.applyExcludes"), !on);
	});
	connect(m_revealToggle, &QAction::toggled, this, [](bool on) { Settings::setValue(QStringLiteral("explorer.autoReveal"), on); });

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

	// Several files selected: what you can do with all of them.
	m_actionBar = new QWidget(this);
	m_actionBar->setObjectName(QStringLiteral("SelectionBar"));
	auto *bar = new QHBoxLayout(m_actionBar);
	bar->setContentsMargins(2, 4, 2, 0);
	bar->setSpacing(4);
	m_actionLabel = new QLabel(m_actionBar);
	m_actionLabel->setObjectName(QStringLiteral("Muted"));
	const auto barButton = [this, bar](const QString &icon, const QString &tip) {
		auto *b = new QToolButton(m_actionBar);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tip);
		bar->addWidget(b);
		return b;
	};
	bar->addWidget(m_actionLabel, 1);
	QToolButton *copySelected = barButton(QStringLiteral("copy"), tr("Copy"));
	m_compareSelected = barButton(QStringLiteral("split"), tr("Compare the Two Files"));
	QToolButton *stageSelected = barButton(QStringLiteral("git"), tr("Stage Changes"));
	QToolButton *trashSelected = barButton(QStringLiteral("trash"), tr("Move to Trash"));
	layout->addWidget(m_actionBar);
	m_actionBar->hide();
	connect(copySelected, &QToolButton::clicked, this, [this] {
		if (Root *r = activeRoot()) {
			copyFiles(r);
		}
	});
	connect(m_compareSelected, &QToolButton::clicked, this, [this] {
		const QStringList paths = activeRoot() ? selectedPaths(activeRoot()) : QStringList();
		if (paths.size() == 2) {
			emit compareRequested(paths.at(0), paths.at(1));
		}
	});
	connect(stageSelected, &QToolButton::clicked, this, [this] {
		if (Root *r = activeRoot()) {
			GitService::instance().stage(selectedPaths(r));
		}
	});
	connect(trashSelected, &QToolButton::clicked, this, [this] {
		const QStringList paths = activeRoot() ? selectedPaths(activeRoot()) : QStringList();
		if (paths.isEmpty() || (Settings::boolValue("files.confirmDelete")
			&& QMessageBox::question(this, tr("Move to Trash"), tr("Move %n item(s) to the trash?", nullptr, int(paths.size()))) != QMessageBox::Yes)) {
			return;
		}
		trash(paths);
	});
	// Recently changed dots fade after a few minutes.
	auto *recent = new QTimer(this);
	recent->start(30000);
	connect(recent, &QTimer::timeout, this, [this] {
		for (const Root &r : std::as_const(m_roots)) {
			r.tree->viewport()->update();
		}
	});
	QTimer::singleShot(0, this, &ExplorerPanel::rebuildFavorites);

	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if ((key == QLatin1String("explorer.showHiddenFiles") || key == QLatin1String("explorer.applyExcludes")) && m_hiddenToggle) {
			m_hiddenToggle->blockSignals(true);
			m_hiddenToggle->setChecked(Settings::boolValue("explorer.showHiddenFiles") && !Settings::boolValue("explorer.applyExcludes"));
			m_hiddenToggle->blockSignals(false);
		}
		if (key == QLatin1String("explorer.autoReveal") && m_revealToggle) {
			m_revealToggle->setChecked(Settings::boolValue("explorer.autoReveal"));
		}
		if (key.startsWith(QLatin1String("explorer.")) || key.startsWith(QLatin1String("workbench.tree.")) || key == QLatin1String("files.exclude")
			|| key == QLatin1String("workbench.iconTheme") || key == QLatin1String("workbench.fileIconTheme")) {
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
	r.tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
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
	// With preview tabs a click opens the file in the preview tab and a double click keeps it.
	connect(tree, &QTreeView::doubleClicked, this, [this, findRoot](const QModelIndex &index) {
		Root *x = findRoot();
		if (x && !isDir(x, index) && (!Settings::boolValue("explorer.openOnSingleClick") || Settings::boolValue("workbench.editor.enablePreview"))) {
			emit fileActivated(pathOf(x, index));
		}
	});
	connect(tree, &QTreeView::clicked, this, [this, findRoot](const QModelIndex &index) {
		Root *x = findRoot();
		if (!x || isDir(x, index) || QApplication::keyboardModifiers() != Qt::NoModifier) {
			return;
		}
		if (Settings::boolValue("workbench.editor.enablePreview")) {
			emit filePreviewRequested(pathOf(x, index));
		} else if (Settings::boolValue("explorer.openOnSingleClick")) {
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
	tree->viewport()->installEventFilter(this); // text dropped on a folder becomes a new file
	connect(tree->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ExplorerPanel::updateActionBar);
	connect(tree->selectionModel(), &QItemSelectionModel::currentChanged, this, [this, findRoot](const QModelIndex &current) {
		Root *x = findRoot();
		if (x && m_quickLook && m_quickLook->isVisible() && current.isValid()) {
			showQuickLook(pathOf(x, current)); // arrow keys move the preview along
		}
	});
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
	// Code dragged from an editor onto a folder: a new file with that text.
	const QEvent::Type type = event->type();
	if (type == QEvent::DragEnter || type == QEvent::DragMove || type == QEvent::Drop) {
		auto *drop = static_cast<QDropEvent *>(event);
		const QMimeData *data = drop->mimeData();
		for (Root &r : m_roots) {
			if (watched != r.tree->viewport() || !data || data->hasUrls() || !data->hasText()) {
				continue;
			}
			drop->setDropAction(Qt::CopyAction);
			drop->accept();
			if (type == QEvent::Drop) {
				const QString dir = directoryFor(&r, r.tree->indexAt(drop->position().toPoint()));
				const QString text = data->text();
				QTimer::singleShot(0, this, [this, dir, text] { createFileWithText(dir, text); });
			}
			return true;
		}
	}
	if (event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		for (Root &r : m_roots) {
			// While renaming, keys go to the name field, not to the tree.
			if (watched != r.tree) {
				continue;
			}
			if (key->matches(QKeySequence::Copy)) {
				copyFiles(&r);
				return true;
			}
			if (key->key() == Qt::Key_Space && key->modifiers() == Qt::NoModifier) {
				const QString path = pathOf(&r, r.tree->currentIndex());
				if (m_quickLook && m_quickLook->isVisible()) {
					hideQuickLook();
				} else if (r.tree->currentIndex().isValid()) {
					showQuickLook(path);
				}
				return true;
			}
			if (key->key() == Qt::Key_Escape && m_quickLook && m_quickLook->isVisible()) {
				hideQuickLook();
				return true;
			}
			if (key->matches(QKeySequence::Paste)) {
				pasteFiles(directoryFor(&r, r.tree->currentIndex()));
				return true;
			}
		}
	}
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
	// A new file starts as "untitled.<the most common extension here>", the name part selected.
	QString suggestion;
	if (!folder) {
		QHash<QString, int> counts;
		for (const QFileInfo &fi : QDir(directory).entryInfoList(QDir::Files)) {
			if (!fi.suffix().isEmpty()) {
				++counts[fi.suffix()];
			}
		}
		QString best;
		for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
			if (best.isEmpty() || it.value() > counts.value(best)) {
				best = it.key();
			}
		}
		if (!best.isEmpty()) {
			suggestion = QStringLiteral("untitled.") + best;
		}
	}
	QInputDialog dialog(this);
	dialog.setWindowTitle(folder ? tr("New Folder") : tr("New File"));
	dialog.setLabelText(tr("Name (a/b/c.ext also makes the folders)"));
	dialog.setTextValue(suggestion);
	QTimer::singleShot(0, &dialog, [&dialog, suggestion] {
		if (auto *line = dialog.findChild<QLineEdit *>()) {
			line->setSelection(0, suggestion.isEmpty() ? 0 : int(suggestion.indexOf(QLatin1Char('.'))));
		}
	});
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const QString name = dialog.textValue().trimmed();
	if (name.isEmpty()) {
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

void ExplorerPanel::createFileWithText(const QString &directory, const QString &text)
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("New File from Text"), tr("Name of the new file in %1").arg(QDir(directory).dirName()),
		QLineEdit::Normal, QStringLiteral("snippet.txt"), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	const QString path = QDir(directory).filePath(name);
	if (QFileInfo::exists(path)) {
		QMessageBox::warning(this, tr("New File from Text"), tr("%1 already exists.").arg(name));
		return;
	}
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		QMessageBox::warning(this, tr("New File from Text"), tr("Could not create %1").arg(QDir::toNativeSeparators(path)));
		return;
	}
	f.write(text.toUtf8());
	f.close();
	emit fileActivated(path);
	revealFile(path);
}

void ExplorerPanel::copyFiles(Root *root)
{
	QList<QUrl> urls;
	QStringList paths;
	for (const QModelIndex &index : root->tree->selectionModel()->selectedRows()) {
		urls << QUrl::fromLocalFile(pathOf(root, index));
		paths << QDir::toNativeSeparators(pathOf(root, index));
	}
	if (urls.isEmpty()) {
		return;
	}
	auto *data = new QMimeData;
	data->setUrls(urls);
	data->setText(paths.join(QLatin1Char('\n')));
	QApplication::clipboard()->setMimeData(data);
}

void ExplorerPanel::pasteFiles(const QString &directory)
{
	const QMimeData *data = QApplication::clipboard()->mimeData();
	if (!data || !data->hasUrls() || directory.isEmpty()) {
		return;
	}
	QString last;
	for (const QUrl &url : data->urls()) {
		const QFileInfo source(url.toLocalFile());
		if (!url.isLocalFile() || !source.exists()) {
			continue;
		}
		// "name copy.ext", "name copy 2.ext" … when the name is taken (pasting next to itself).
		QString target = QDir(directory).filePath(source.fileName());
		for (int n = 1; QFileInfo::exists(target); ++n) {
			const QString base = source.isDir() ? source.fileName() : source.completeBaseName();
			const QString suffix = source.isDir() || source.suffix().isEmpty() ? QString() : QLatin1Char('.') + source.suffix();
			target = QDir(directory).filePath(n == 1 ? tr("%1 copy%2").arg(base, suffix) : tr("%1 copy %2%3").arg(base).arg(n).arg(suffix));
		}
		bool ok = true;
		if (source.isDir()) {
			if (QDir(target).absolutePath().startsWith(source.absoluteFilePath() + QLatin1Char('/'))) {
				continue; // into itself
			}
			const QDir from(source.absoluteFilePath());
			QDirIterator it(from.path(), QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
			ok = QDir().mkpath(target);
			while (ok && it.hasNext()) {
				const QString path = it.next();
				const QString dest = QDir(target).filePath(from.relativeFilePath(path));
				ok = QFileInfo(path).isDir() ? QDir().mkpath(dest) : QFile::copy(path, dest);
			}
		} else {
			ok = QFile::copy(source.absoluteFilePath(), target);
		}
		if (!ok) {
			QMessageBox::warning(this, tr("Paste"), tr("Could not copy %1 to %2").arg(source.fileName(), QDir::toNativeSeparators(directory)));
			return;
		}
		last = target;
	}
	if (!last.isEmpty()) {
		revealFile(last);
	}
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
	if (index.isValid() && !isDir(root, index)) {
		menu.addAction(tr("Duplicate"), this, [this, root, path] { duplicateEntry(root, path); });
	}
	if (index.isValid() && isDir(root, index)) {
		menu.addAction(tr("Expand All"), this, [this, root, index] { setExpandedRecursively(root, index, true); });
		menu.addAction(tr("Collapse All"), this, [this, root, index] { setExpandedRecursively(root, index, false); });
		const bool keptClosed = Settings::listValue("explorer.expandAllExclude").contains(path);
		menu.addAction(keptClosed ? tr("Include in Expand All") : tr("Exclude from Expand All"), this, [path] {
			Settings::setValue(QStringLiteral("explorer.expandAllExclude"), ExplorerRules::toggled(Settings::listValue("explorer.expandAllExclude"), path));
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("image")), tr("Screenshot of This Folder Tree…"), this, [this, path] { TreeScreenshot::open(path, this); });
		const bool favorite = QSettings().value(QStringLiteral("explorer/favorites")).toStringList().contains(path);
		menu.addAction(favorite ? tr("Remove from Favorites") : tr("Add to Favorites"), this, [this, path, favorite] { setFavorite(path, !favorite); });
	}
	const QStringList selection = selectedPaths(root);
	const QStringList targets = selection.contains(path) ? selection : QStringList { path };
	if (index.isValid()) {
		const bool marked = Settings::listValue("explorer.screenshotHide").contains(path);
		menu.addAction(marked ? tr("Show in Screenshot Mode") : tr("Hide in Screenshot Mode"), this, [targets, marked] {
			QStringList hidden = Settings::listValue("explorer.screenshotHide");
			for (const QString &t : targets) {
				hidden.removeAll(t);
				if (!marked) {
					hidden << t;
				}
			}
			Settings::setValue(QStringLiteral("explorer.screenshotHide"), hidden);
		});
	}
	QStringList targetFiles;
	for (const QString &t : targets) {
		if (QFileInfo(t).isFile()) {
			targetFiles << t;
		}
	}
	if (!targetFiles.isEmpty()) {
		QMenu *convert = menu.addMenu(tr("Convert %n File(s)", nullptr, int(targetFiles.size())));
		convert->addAction(tr("Line Endings to LF"), this, [this, targetFiles] { convertFiles(targetFiles, QStringLiteral("lf"), QString()); });
		convert->addAction(tr("Line Endings to CRLF"), this, [this, targetFiles] { convertFiles(targetFiles, QStringLiteral("crlf"), QString()); });
		convert->addAction(tr("Encoding to UTF-8"), this, [this, targetFiles] { convertFiles(targetFiles, QString(), QStringLiteral("utf8")); });
	}
	if (targets.size() >= 2) {
		menu.addAction(tr("Batch Rename %n Item(s)…", nullptr, int(targets.size())), this, [this, targets] { batchRename(targets); });
	}
	if (index.isValid()) {
		menu.addAction(tr("Rename"), this, [tree, index] { tree->edit(index); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Move to Trash"), this, [this, path] {
			if (!Settings::boolValue("files.confirmDelete")
				|| QMessageBox::question(this, tr("Move to Trash"), tr("Move '%1' to the trash?").arg(QFileInfo(path).fileName())) == QMessageBox::Yes) {
				trash({ path });
			}
		});
		// Git: ignore this file, every file with its extension, or the folder.
		auto &git = GitService::instance();
		const QString rel = git.isRepository() ? QDir(git.root()).relativeFilePath(path) : QString();
		if (!rel.isEmpty() && !rel.startsWith(QLatin1String(".."))) {
			QMenu *ignore = menu.addMenu(RYTE_THEME.icon(QStringLiteral("git")), tr("Add to .gitignore"));
			const QFileInfo info(path);
			ignore->addAction(QStringLiteral("/") + rel + (info.isDir() ? QStringLiteral("/") : QString()), this,
				[this, rel, dir = info.isDir()] { addToGitIgnore(QStringLiteral("/") + rel + (dir ? QStringLiteral("/") : QString())); });
			if (!info.isDir() && !info.suffix().isEmpty()) {
				const QString pattern = QStringLiteral("*.") + info.suffix();
				ignore->addAction(tr("All %1 Files").arg(pattern), this, [this, pattern] { addToGitIgnore(pattern); });
			}
			if (!info.isDir() && QFileInfo(rel).path() != QLatin1String(".")) {
				const QString folder = QStringLiteral("/") + QFileInfo(rel).path() + QStringLiteral("/");
				ignore->addAction(tr("Folder %1").arg(folder), this, [this, folder] { addToGitIgnore(folder); });
			}
			if (info.isDir()) {
				const QString anywhere = info.fileName() + QStringLiteral("/");
				ignore->addAction(tr("Every Folder Named %1").arg(anywhere), this, [this, anywhere] { addToGitIgnore(anywhere); });
			}
		}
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
	if (index.isValid()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy"), this, [this, root] { copyFiles(root); });
	}
	if (const QMimeData *clip = QApplication::clipboard()->mimeData(); clip && clip->hasUrls()) {
		menu.addAction(tr("Paste"), this, [this, dir] { pasteFiles(dir); });
	}
	menu.addAction(tr("Copy Path"), this, [path] { QApplication::clipboard()->setText(QDir::toNativeSeparators(path)); });
	menu.addAction(tr("Copy Relative Path"), this, [rootPath, path] { QApplication::clipboard()->setText(QDir(rootPath).relativeFilePath(path)); });
	if (index.isValid() && Archives::isArchive(path) && QFileInfo(path).isFile()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("download")), tr("Extract Here"), this, [this, path] {
			QString error;
			const QString folder = QDir(QFileInfo(path).absolutePath()).filePath(Archives::baseName(path));
			if (!ArchiveViewer::extractWithPrompt(this, path, folder, {}, &error) && !error.isEmpty()) {
				QMessageBox::warning(this, tr("Extract Here"), error);
			}
		});
		menu.addAction(tr("Extract To…"), this, [this, path] {
			const QString folder = QFileDialog::getExistingDirectory(this, tr("Extract To"), QFileInfo(path).absolutePath());
			QString error;
			if (!folder.isEmpty() && !ArchiveViewer::extractWithPrompt(this, path, QDir(folder).filePath(Archives::baseName(path)), {}, &error) && !error.isEmpty()) {
				QMessageBox::warning(this, tr("Extract To"), error);
			}
		});
	}
	if (index.isValid()) {
		const QStringList sel = selectedPaths(root);
		const QStringList inputs = sel.contains(path) ? sel : QStringList { path };
		menu.addAction(RYTE_THEME.icon(QStringLiteral("package")), inputs.size() > 1 ? tr("Compress %n Items…", nullptr, int(inputs.size())) : tr("Compress…"), this,
			[this, inputs] { ArchiveViewer::compressDialog(this, inputs); });
	}
	if (index.isValid() && (Languages::isAudioFile(path) || Languages::isVideoFile(path) || QFileInfo(path).isDir())) {
		const QStringList sel = selectedPaths(root);
		const QStringList inputs = sel.contains(path) ? sel : QStringList { path };
		menu.addAction(RYTE_THEME.icon(QStringLiteral("repeat")), QFileInfo(path).isDir() ? tr("Convert Sound and Video Files…") : tr("Convert…"), this,
			[this, inputs] { emit convertMediaRequested(inputs); });
	}
	if (index.isValid() && (QFileInfo(path).isDir() || QFileInfo(path).isExecutable() || path.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive))) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("package")), tr("Package as App or Installer…"), this, [this, path] { PackageDialog::open(this, path); });
	}
	if (index.isValid() && path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("pen")), tr("Edit in Vector Editor"), this, [this, path] { emit vectorEditRequested(path); });
	}
	if (index.isValid() && path.endsWith(QLatin1String(".apk"), Qt::CaseInsensitive)) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("package")), tr("Decode APK (apktool)"), this, [this, path] { emit apktoolRequested(path); });
	} else if (index.isValid() && QFileInfo::exists(QDir(path).filePath(QStringLiteral("apktool.yml")))) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("package")), tr("Build APK (apktool)"), this, [this, path] { emit apktoolRequested(path); });
	}
	if (FileActions::isRunnable(path)) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("play")), tr("Run"), this, [this, path] { FileActions::run(this, path); });
	}
	if (QFileInfo(path).isFile()) {
		menu.addAction(tr("Copy File Contents"), this, [this, path] { emit copyContentsRequested(path); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("folder-open")), tr("Open with Default Application"), this, [path] {
			QDesktopServices::openUrl(QUrl::fromLocalFile(path));
		});
	}
	if (index.isValid()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("external")), tr("Open With…"), this, [this, path] { FileActions::openWith(this, path); });
	}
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

void ExplorerPanel::trash(const QStringList &paths)
{
	QStringList originals;
	QStringList inTrash;
	for (const QString &path : paths) {
		QString where;
		if (QFile::moveToTrash(path, &where)) {
			originals << path;
			inTrash << where;
		}
	}
	if (!originals.isEmpty()) {
		emit movedToTrash(originals, inTrash);
	}
}

void ExplorerPanel::addToGitIgnore(const QString &pattern)
{
	auto &git = GitService::instance();
	QFile f(QDir(git.root()).filePath(QStringLiteral(".gitignore")));
	// Keep the file ending with a newline before appending.
	QByteArray existing;
	if (f.open(QIODevice::ReadOnly)) {
		existing = f.readAll();
		f.close();
	}
	if (existing.split('\n').contains(pattern.toUtf8())) {
		return;
	}
	if (f.open(QIODevice::Append)) {
		if (!existing.isEmpty() && !existing.endsWith('\n')) {
			f.write("\n");
		}
		f.write(pattern.toUtf8() + '\n');
		f.close();
		git.scheduleRefresh();
	}
}
