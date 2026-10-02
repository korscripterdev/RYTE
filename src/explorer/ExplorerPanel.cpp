#include "explorer/ExplorerPanel.h"

#include "core/Settings.h"
#include "editor/Languages.h"
#include "explorer/AnimatedTree.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"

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
#include <QStackedWidget>
#include <QSettings>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

QVariant ExplorerModel::data(const QModelIndex &index, int role) const
{
	if (index.column() == 0 && role == Qt::ForegroundRole && Settings::boolValue("explorer.decorations.colors")) {
		const QChar status = GitService::instance().statusFor(filePath(index));
		const Theme &t = RYTE_THEME.theme();
		switch (status.unicode()) {
		case 'M': return t.color("gitModified");
		case 'A': return t.color("gitAdded");
		case '?': return t.color("gitUntracked");
		case 'D': return t.color("gitDeleted");
		case 'U': return t.color("error");
		case '*': return t.color("gitModified");
		default: break;
		}
		const QString name = fileName(index);
		if (name.startsWith(QLatin1Char('.'))) {
			return t.color("textMuted");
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
		return filePath(index);
	}
	return QFileSystemModel::data(index, role);
}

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

	m_model = new ExplorerModel(this);
	m_model->setReadOnly(false);
	m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
	m_filter = new ExplorerFilter(m_model, this);
	m_tree = new AnimatedTree(m_stack);
	m_tree->setModel(m_filter);
	m_tree->setHeaderHidden(true);
	for (int c = 1; c < 4; ++c) {
		m_tree->hideColumn(c);
	}
	m_tree->setAnimated(true);
	m_tree->setIconSize(QSize(16, 16));
	m_tree->setUniformRowHeights(true);
	m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
	m_tree->setDefaultDropAction(Qt::MoveAction);
	applySettings();
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("explorer.")) || key.startsWith(QLatin1String("workbench.tree.")) || key == QLatin1String("files.exclude")
			|| key == QLatin1String("workbench.iconTheme")) {
			applySettings();
		}
	});
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_stack->addWidget(m_tree);
	layout->addWidget(m_stack, 1);

	connect(openButton, &QPushButton::clicked, this, &ExplorerPanel::openFolderRequested);
	connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
		if (!isDir(index) && !Settings::boolValue("explorer.openOnSingleClick")) {
			emit fileActivated(pathOf(index));
		}
	});
	connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
		if (!isDir(index) && Settings::boolValue("explorer.openOnSingleClick")) {
			emit fileActivated(pathOf(index));
		}
	});
	connect(m_tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
		// Keyboard activation (Enter); mouse clicks are handled above.
		if (!isDir(index) && QApplication::mouseButtons() == Qt::NoButton && m_tree->hasFocus()) {
			emit fileActivated(pathOf(index));
		}
	});
	connect(m_tree, &QTreeView::customContextMenuRequested, this, &ExplorerPanel::showContextMenu);
	connect(m_model, &QFileSystemModel::fileRenamed, this, [this](const QString &dir, const QString &from, const QString &to) {
		emit fileRenamed(dir + QLatin1Char('/') + from, dir + QLatin1Char('/') + to);
	});
	connect(newFile, &QToolButton::clicked, this, [this] { createEntry(directoryFor(m_tree->currentIndex()), false); });
	connect(newFolder, &QToolButton::clicked, this, [this] { createEntry(directoryFor(m_tree->currentIndex()), true); });
	connect(refresh, &QToolButton::clicked, this, [this] { GitService::instance().refresh(); m_tree->viewport()->update(); });
	connect(&GitService::instance(), &GitService::statusChanged, m_tree->viewport(), qOverload<>(&QWidget::update));
	connect(&RYTE_THEME, &ThemeManager::themeChanged, m_tree->viewport(), qOverload<>(&QWidget::update));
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
	m_root = path;
	if (path.isEmpty()) {
		m_stack->setCurrentIndex(0);
		m_title->setText(tr("EXPLORER"));
		return;
	}
	m_model->setRootPath(path);
	m_tree->setRootIndex(m_filter->mapFromSource(m_model->index(path)));
	m_title->setText(QFileInfo(path).fileName().toUpper());
	m_stack->setCurrentIndex(1);
}

void ExplorerPanel::revealFile(const QString &path)
{
	const QModelIndex index = m_filter->mapFromSource(m_model->index(path));
	if (index.isValid()) {
		m_tree->scrollTo(index);
		m_tree->setCurrentIndex(index);
	}
}

QString ExplorerPanel::directoryFor(const QModelIndex &index) const
{
	if (!index.isValid()) {
		return m_root;
	}
	return isDir(index) ? pathOf(index) : QFileInfo(pathOf(index)).absolutePath();
}

QString ExplorerPanel::pathOf(const QModelIndex &index) const
{
	return m_model->filePath(m_filter->mapToSource(index));
}

bool ExplorerPanel::isDir(const QModelIndex &index) const
{
	return m_model->isDir(m_filter->mapToSource(index));
}

void ExplorerPanel::applySettings()
{
	m_tree->setIndentation(Settings::intValue("workbench.tree.indent"));
	const bool drag = Settings::boolValue("explorer.dragAndDrop");
	m_tree->setDragDropMode(drag ? QAbstractItemView::DragDrop : QAbstractItemView::NoDragDrop);
	const int pad = Settings::intValue("workbench.tree.rowHeight");
	m_tree->setStyleSheet(pad > 0 ? QStringLiteral("QTreeView::item { padding-top: %1px; padding-bottom: %1px; }").arg(pad / 2 + pad % 2) : QString());
	m_filter->reload();
	if (!m_root.isEmpty()) {
		m_tree->setRootIndex(m_filter->mapFromSource(m_model->index(m_root)));
	}
	m_tree->viewport()->update();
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

void ExplorerPanel::showContextMenu(const QPoint &pos)
{
	const QModelIndex index = m_tree->indexAt(pos);
	const QString path = index.isValid() ? pathOf(index) : m_root;
	const QString dir = directoryFor(index);
	QMenu menu(this);
	menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("New File…"), this, [this, dir] { createEntry(dir, false); });
	menu.addAction(RYTE_THEME.icon(QStringLiteral("folder")), tr("New Folder…"), this, [this, dir] { createEntry(dir, true); });
	menu.addSeparator();
	if (index.isValid()) {
		menu.addAction(tr("Rename"), this, [this, index] { m_tree->edit(index); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Move to Trash"), this, [this, path] {
			if (!Settings::boolValue("files.confirmDelete")
				|| QMessageBox::question(this, tr("Move to Trash"), tr("Move '%1' to the trash?").arg(QFileInfo(path).fileName())) == QMessageBox::Yes) {
				QFile::moveToTrash(path);
			}
		});
		menu.addSeparator();
	}
	if (index.isValid() && !isDir(index)) {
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
	menu.addAction(tr("Copy Relative Path"), this, [this, path] { QApplication::clipboard()->setText(QDir(m_root).relativeFilePath(path)); });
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
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}
