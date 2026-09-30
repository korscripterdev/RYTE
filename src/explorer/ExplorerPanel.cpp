#include "explorer/ExplorerPanel.h"

#include "editor/Languages.h"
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
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

QVariant ExplorerModel::data(const QModelIndex &index, int role) const
{
	if (index.column() == 0 && role == Qt::ForegroundRole) {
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
		const QString path = filePath(index);
		if (isDir(index)) {
			return RYTE_THEME.icon(QStringLiteral("folder"), RYTE_THEME.theme().color("accent"));
		}
		if (Languages::isFontFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("font"), RYTE_THEME.theme().color("syntaxConstant"));
		}
		if (Languages::isImageFile(path)) {
			return RYTE_THEME.icon(QStringLiteral("image"), RYTE_THEME.theme().color("syntaxString"));
		}
		const QString lang = Languages::forFile(path).id;
		static const QHash<QString, const char *> colors = {
			{ "cpp", "syntaxFunction" }, { "c", "syntaxFunction" }, { "csharp", "syntaxKeyword" },
			{ "java", "syntaxNumber" }, { "kotlin", "syntaxKeyword" }, { "python", "syntaxConstant" },
			{ "groovy", "syntaxType" }, { "cmake", "syntaxString" }, { "json", "syntaxConstant" },
			{ "markdown", "syntaxType" }, { "xml", "syntaxTag" },
		};
		if (colors.contains(lang)) {
			return RYTE_THEME.icon(QStringLiteral("file-code"), RYTE_THEME.theme().color(QString::fromLatin1(colors.value(lang))));
		}
		return RYTE_THEME.icon(QStringLiteral("file"));
	}
	if (index.column() == 0 && role == Qt::ToolTipRole) {
		return filePath(index);
	}
	return QFileSystemModel::data(index, role);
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
	m_tree = new QTreeView(m_stack);
	m_tree->setModel(m_model);
	m_tree->setHeaderHidden(true);
	for (int c = 1; c < 4; ++c) {
		m_tree->hideColumn(c);
	}
	m_tree->setAnimated(true);
	m_tree->setIndentation(14);
	m_tree->setIconSize(QSize(16, 16));
	m_tree->setUniformRowHeights(true);
	m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
	m_tree->setDragDropMode(QAbstractItemView::DragDrop);
	m_tree->setDefaultDropAction(Qt::MoveAction);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_stack->addWidget(m_tree);
	layout->addWidget(m_stack, 1);

	connect(openButton, &QPushButton::clicked, this, &ExplorerPanel::openFolderRequested);
	connect(m_tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
		if (!m_model->isDir(index)) {
			emit fileActivated(m_model->filePath(index));
		}
	});
	connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
		if (!m_model->isDir(index)) {
			emit fileActivated(m_model->filePath(index));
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

void ExplorerPanel::setRoot(const QString &path)
{
	m_root = path;
	if (path.isEmpty()) {
		m_stack->setCurrentIndex(0);
		m_title->setText(tr("EXPLORER"));
		return;
	}
	m_model->setRootPath(path);
	m_tree->setRootIndex(m_model->index(path));
	m_title->setText(QFileInfo(path).fileName().toUpper());
	m_stack->setCurrentIndex(1);
}

void ExplorerPanel::revealFile(const QString &path)
{
	const QModelIndex index = m_model->index(path);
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
	return m_model->isDir(index) ? m_model->filePath(index) : QFileInfo(m_model->filePath(index)).absolutePath();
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
	const QString path = index.isValid() ? m_model->filePath(index) : m_root;
	const QString dir = directoryFor(index);
	QMenu menu(this);
	menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("New File…"), this, [this, dir] { createEntry(dir, false); });
	menu.addAction(RYTE_THEME.icon(QStringLiteral("folder")), tr("New Folder…"), this, [this, dir] { createEntry(dir, true); });
	menu.addSeparator();
	if (index.isValid()) {
		menu.addAction(tr("Rename"), this, [this, index] { m_tree->edit(index); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Move to Trash"), this, [this, path] {
			if (QMessageBox::question(this, tr("Move to Trash"), tr("Move '%1' to the trash?").arg(QFileInfo(path).fileName())) == QMessageBox::Yes) {
				QFile::moveToTrash(path);
			}
		});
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
