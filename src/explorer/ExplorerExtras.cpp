// Explorer extras: duplicating files, the selection bar, favorites, quick preview (Space),
// line ending / encoding conversion and recursive expand / collapse.
#include "explorer/ExplorerPanel.h"

#include "core/Settings.h"
#include "core/TextCodec.h"
#include "editor/Languages.h"
#include "explorer/AnimatedTree.h"
#include "explorer/TreeScreenshot.h"
#include "theme/ThemeManager.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QLineEdit>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include <QToolTip>
#include <QCursor>
#include <functional>
#include <memory>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

void ExplorerPanel::duplicateEntry(Root *root, const QString &path)
{
	const QFileInfo source(path);
	const QDir dir = source.absoluteDir();
	QString target;
	for (int n = 1;; ++n) {
		const QString name = n == 1 ? tr("%1 copy%2").arg(source.completeBaseName(), source.suffix().isEmpty() ? QString() : QLatin1Char('.') + source.suffix())
									: tr("%1 copy %2%3").arg(source.completeBaseName()).arg(n).arg(source.suffix().isEmpty() ? QString() : QLatin1Char('.') + source.suffix());
		target = dir.filePath(name);
		if (!QFileInfo::exists(target)) {
			break;
		}
	}
	if (!QFile::copy(path, target)) {
		QMessageBox::warning(this, tr("Duplicate"), tr("Could not copy %1").arg(source.fileName()));
		return;
	}
	// Straight into renaming the copy once the tree has it.
	AnimatedTree *tree = root->tree;
	ExplorerModel *model = root->model;
	ExplorerFilter *filter = root->filter;
	QTimer::singleShot(400, tree, [tree, model, filter, target] {
		const QModelIndex index = filter->mapFromSource(model->index(target));
		if (index.isValid()) {
			tree->setCurrentIndex(index);
			tree->scrollTo(index);
			tree->edit(index);
		}
	});
}

QStringList ExplorerPanel::selectedPaths(Root *root) const
{
	QStringList paths;
	if (!root) {
		return paths;
	}
	for (const QModelIndex &index : root->tree->selectionModel()->selectedRows()) {
		paths << pathOf(root, index);
	}
	return paths;
}

void ExplorerPanel::updateActionBar()
{
	int count = 0;
	for (Root &r : m_roots) {
		count += int(r.tree->selectionModel()->selectedRows().size());
	}
	m_actionBar->setVisible(count > 1);
	m_actionLabel->setText(tr("%n selected", nullptr, count));
	m_compareSelected->setVisible(count == 2);
}

// ---------------------------------------------------------------------------
// Favorites: deep folders pinned above the tree
// ---------------------------------------------------------------------------

void ExplorerPanel::setFavorite(const QString &folder, bool on)
{
	QSettings s;
	QStringList favorites = s.value(QStringLiteral("explorer/favorites")).toStringList();
	favorites.removeAll(folder);
	if (on) {
		favorites << folder;
	}
	s.setValue(QStringLiteral("explorer/favorites"), favorites);
	rebuildFavorites();
}

void ExplorerPanel::rebuildFavorites()
{
	if (!m_favorites) {
		m_favorites = new QListWidget(this);
		m_favorites->setFrameShape(QFrame::NoFrame);
		m_favorites->setIconSize(QSize(16, 16));
		m_favorites->setContextMenuPolicy(Qt::CustomContextMenu);
		m_favoritesSection = addSection(QStringLiteral("favorites"), tr("Favorites"), m_favorites, true, 90);
		connect(m_favorites, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
			const QString folder = item->data(Qt::UserRole).toString();
			if (Root *r = rootFor(folder)) {
				const QModelIndex index = r->filter->mapFromSource(r->model->index(folder));
				r->tree->expand(index);
				r->tree->setCurrentIndex(index);
				r->tree->scrollTo(index, QAbstractItemView::PositionAtTop);
				r->tree->setFocus();
			}
		});
		connect(m_favorites, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
			QListWidgetItem *item = m_favorites->itemAt(pos);
			if (!item) {
				return;
			}
			const QString folder = item->data(Qt::UserRole).toString();
			QMenu menu(this);
			menu.addAction(tr("Remove from Favorites"), this, [this, folder] { setFavorite(folder, false); });
			menu.exec(m_favorites->viewport()->mapToGlobal(pos));
		});
	}
	m_favorites->clear();
	for (const QString &folder : QSettings().value(QStringLiteral("explorer/favorites")).toStringList()) {
		if (!QFileInfo(folder).isDir()) {
			continue;
		}
		auto *item = new QListWidgetItem(RYTE_THEME.icon(QStringLiteral("folder")), QFileInfo(folder).fileName(), m_favorites);
		item->setData(Qt::UserRole, folder);
		item->setToolTip(QDir::toNativeSeparators(folder));
	}
	if (m_favoritesSection) {
		m_favoritesSection->setVisible(m_favorites->count() > 0);
	}
}

// ---------------------------------------------------------------------------
// Quick preview: Space shows a file without opening a tab
// ---------------------------------------------------------------------------

void ExplorerPanel::showQuickLook(const QString &path)
{
	const QFileInfo fi(path);
	if (!fi.isFile()) {
		hideQuickLook();
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	if (!m_quickLook) {
		m_quickLook = new QFrame(window(), Qt::Tool | Qt::FramelessWindowHint);
		m_quickLook->setObjectName(QStringLiteral("Popup"));
		m_quickLook->setAttribute(Qt::WA_ShowWithoutActivating);
		auto *layout = new QVBoxLayout(m_quickLook);
		layout->setContentsMargins(10, 8, 10, 10);
		layout->setSpacing(6);
		auto *title = new QLabel(m_quickLook);
		title->setObjectName(QStringLiteral("QuickLookTitle"));
		auto *text = new QPlainTextEdit(m_quickLook);
		text->setObjectName(QStringLiteral("QuickLookText"));
		text->setReadOnly(true);
		text->setFrameShape(QFrame::NoFrame);
		text->setLineWrapMode(QPlainTextEdit::NoWrap);
		text->setFocusPolicy(Qt::NoFocus);
		auto *image = new QLabel(m_quickLook);
		image->setObjectName(QStringLiteral("QuickLookImage"));
		image->setAlignment(Qt::AlignCenter);
		layout->addWidget(title);
		layout->addWidget(text, 1);
		layout->addWidget(image, 1);
	}
	auto *title = m_quickLook->findChild<QLabel *>(QStringLiteral("QuickLookTitle"));
	auto *text = m_quickLook->findChild<QPlainTextEdit *>(QStringLiteral("QuickLookText"));
	auto *image = m_quickLook->findChild<QLabel *>(QStringLiteral("QuickLookImage"));
	title->setText(QStringLiteral("<b>%1</b>  <span style='color:%2'>%3</span>")
					   .arg(fi.fileName().toHtmlEscaped(), t.color("textMuted").name(), QLocale().formattedDataSize(fi.size())));
	const QSize box(560, 440);
	if (Languages::isImageFile(path)) {
		QImageReader reader(path);
		reader.setAutoTransform(true);
		const QImage img = reader.read();
		image->setPixmap(QPixmap::fromImage(img).scaled(box - QSize(20, 40), Qt::KeepAspectRatio, Qt::SmoothTransformation));
		image->show();
		text->hide();
	} else {
		QFile f(path);
		QString content;
		if (Languages::looksBinary(path)) {
			content = tr("(binary file)");
		} else if (f.open(QIODevice::ReadOnly)) {
			const QByteArray data = f.read(64 * 1024);
			content = TextCodec::decode(data, TextCodec::detect(data, true));
		}
		text->setFont(QFont(QStringLiteral("Menlo"), 11));
		text->setPlainText(content);
		text->show();
		image->hide();
	}
	m_quickLookPath = path;
	m_quickLook->resize(box);
	const QPoint at = mapToGlobal(QPoint(width() + 8, 40));
	m_quickLook->move(at);
	m_quickLook->show();
}

void ExplorerPanel::hideQuickLook()
{
	if (m_quickLook) {
		m_quickLook->hide();
	}
	m_quickLookPath.clear();
}

// ---------------------------------------------------------------------------
// Conversions and folders
// ---------------------------------------------------------------------------

void ExplorerPanel::convertFiles(const QStringList &paths, const QString &lineEnding, const QString &encoding)
{
	int changed = 0;
	QStringList failed;
	for (const QString &path : paths) {
		if (Languages::looksBinary(path)) {
			continue;
		}
		QFile in(path);
		if (!in.open(QIODevice::ReadOnly)) {
			failed << QFileInfo(path).fileName();
			continue;
		}
		const QByteArray data = in.readAll();
		in.close();
		const QString from = TextCodec::detect(data, true);
		QString text = TextCodec::decode(data, from);
		const bool crlf = data.contains("\r\n");
		text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
		const bool wantCrlf = lineEnding.isEmpty() ? crlf : lineEnding == QLatin1String("crlf");
		if (wantCrlf) {
			text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
		}
		const QByteArray out = TextCodec::encode(text, encoding.isEmpty() ? from : encoding);
		if (out == data) {
			continue;
		}
		QSaveFile file(path);
		if (!file.open(QIODevice::WriteOnly) || file.write(out) != out.size() || !file.commit()) {
			failed << QFileInfo(path).fileName();
			continue;
		}
		++changed;
	}
	if (!failed.isEmpty()) {
		QMessageBox::warning(this, tr("Convert"), tr("Could not convert: %1").arg(failed.join(QStringLiteral(", "))));
	}
	QToolTip::showText(QCursor::pos(), tr("Converted %n file(s)", nullptr, changed), this);
}

// Rename many files/folders at once: substring find/replace on the name, plus an optional new extension.
void ExplorerPanel::batchRename(const QStringList &paths)
{
	QStringList items;
	for (const QString &p : paths)
		if (!p.trimmed().isEmpty())
			items << p;
	if (items.isEmpty())
		return;

	const auto newNameFor = [](const QString &path, const QString &find, const QString &replace, const QString &ext) {
		const QFileInfo fi(path);
		QString name = fi.fileName();
		if (!find.isEmpty())
			name.replace(find, replace);
		QString suffix = ext.trimmed();
		while (suffix.startsWith(QLatin1Char('.')))
			suffix.remove(0, 1);
		if (!suffix.isEmpty()) {
			const QString base = QFileInfo(name).completeBaseName();
			if (!base.isEmpty())
				name = base + QLatin1Char('.') + suffix;
		}
		return name;
	};

	QDialog dialog(this);
	dialog.setWindowTitle(tr("Batch Rename"));
	auto *findEdit = new QLineEdit(&dialog);
	auto *replaceEdit = new QLineEdit(&dialog);
	auto *extEdit = new QLineEdit(&dialog);
	extEdit->setPlaceholderText(tr("unchanged"));
	auto *form = new QFormLayout;
	form->addRow(tr("Find:"), findEdit);
	form->addRow(tr("Replace with:"), replaceEdit);
	form->addRow(tr("New extension:"), extEdit);
	auto *preview = new QListWidget(&dialog);
	preview->setMinimumHeight(180);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	auto *layout = new QVBoxLayout(&dialog);
	layout->addLayout(form);
	layout->addWidget(new QLabel(tr("Preview (old → new):"), &dialog));
	layout->addWidget(preview);
	layout->addWidget(buttons);

	const auto refresh = [&] {
		preview->clear();
		for (const QString &p : items) {
			const QString oldName = QFileInfo(p).fileName();
			const QString newName = newNameFor(p, findEdit->text(), replaceEdit->text(), extEdit->text());
			preview->addItem(oldName == newName ? oldName : QStringLiteral("%1  →  %2").arg(oldName, newName));
		}
	};
	connect(findEdit, &QLineEdit::textChanged, &dialog, refresh);
	connect(replaceEdit, &QLineEdit::textChanged, &dialog, refresh);
	connect(extEdit, &QLineEdit::textChanged, &dialog, refresh);
	refresh();
	if (dialog.exec() != QDialog::Accepted)
		return;

	QList<QPair<QString, QString>> plan; // old path -> new path
	QSet<QString> newPaths;
	for (const QString &p : items) {
		const QFileInfo fi(p);
		const QString newName = newNameFor(p, findEdit->text(), replaceEdit->text(), extEdit->text());
		if (newName == fi.fileName() || newName.isEmpty())
			continue;
		if (newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\'))) {
			QMessageBox::warning(this, tr("Batch Rename"), tr("The new name cannot contain a path separator."));
			return;
		}
		const QString newFull = fi.dir().filePath(newName);
		// shortcut: refuse any target that already exists, so nothing is overwritten; chained/swap renames need two passes.
		if (newPaths.contains(newFull) || QFileInfo::exists(newFull)) {
			QMessageBox::warning(this, tr("Batch Rename"), tr("Cannot rename: %1 already exists.").arg(newName));
			return;
		}
		newPaths << newFull;
		plan << qMakePair(p, newFull);
	}
	if (plan.isEmpty()) {
		QToolTip::showText(QCursor::pos(), tr("Nothing to rename."), this);
		return;
	}
	int done = 0;
	QStringList failed;
	for (const auto &pr : plan) {
		if (QFile::rename(pr.first, pr.second))
			++done;
		else
			failed << QFileInfo(pr.first).fileName();
	}
	if (!failed.isEmpty())
		QMessageBox::warning(this, tr("Batch Rename"), tr("Could not rename: %1").arg(failed.join(QStringLiteral(", "))));
	QToolTip::showText(QCursor::pos(), tr("Renamed %n item(s)", nullptr, done), this);
}

void ExplorerPanel::setExpandedRecursively(Root *root, const QModelIndex &index, bool expand)
{
	if (expand) {
		expandAll(root, index);
		return;
	}
	std::function<void(const QModelIndex &)> collapse = [&](const QModelIndex &i) {
		for (int r = 0; r < root->filter->rowCount(i); ++r) {
			collapse(root->filter->index(r, 0, i));
		}
		root->tree->collapse(i);
	};
	collapse(index);
}

void ExplorerPanel::expandAllFolders()
{
	for (Root &r : m_roots) {
		expandAll(&r, r.tree->rootIndex());
	}
}

void ExplorerPanel::screenshotTree()
{
	if (Root *r = activeRoot()) {
		TreeScreenshot::open(r->path, this);
	}
}

void ExplorerPanel::expandAll(Root *root, const QModelIndex &index)
{
	// The file model reads a folder only once it is expanded (on a background thread), so each
	// folder's subfolders open the moment it finishes loading: no polling, as fast as the disk.
	constexpr int kMaxFolders = 20000;
	QPointer<AnimatedTree> tree(root->tree);
	ExplorerFilter *filter = root->filter;
	ExplorerModel *model = root->model;
	const QStringList exclude = Settings::listValue("explorer.expandAllExclude");
	auto *job = new QObject(this); // owns the connections; deleted when done
	auto opened = std::make_shared<int>(0);
	auto waiting = std::make_shared<QSet<QString>>();
	auto open = std::make_shared<std::function<void(const QModelIndex &)>>();
	*open = [=](const QModelIndex &parent) {
		for (int r = 0; r < filter->rowCount(parent) && *opened < kMaxFolders; ++r) {
			const QModelIndex child = filter->index(r, 0, parent);
			const QModelIndex source = filter->mapToSource(child);
			if (!model->isDir(source) || ExplorerRules::matches(exclude, model->filePath(source))) {
				continue;
			}
			++*opened;
			const bool unread = model->canFetchMore(source);
			if (unread) {
				waiting->insert(model->filePath(source));
			}
			tree->expand(child); // reads the folder if it is unread
			if (!unread) {
				(*open)(child);
			}
		}
	};
	auto *idle = new QTimer(job);
	idle->setSingleShot(true);
	// A folder that never reports back (unreadable, removed) ends the job.
	// shortcut: on macOS Qt adds one FSEvents watch per listed folder, which slows down past a few
	// thousand folders; pausing DontWatchForChanges would be ~4x faster but drops existing watches.
	idle->setInterval(15000);
	connect(idle, &QTimer::timeout, job, &QObject::deleteLater);
	connect(model, &QFileSystemModel::directoryLoaded, job, [=](const QString &path) {
		if (!tree || !waiting->remove(path)) {
			return;
		}
		idle->start();
		const QModelIndex loaded = filter->mapFromSource(model->index(path));
		if (loaded.isValid()) {
			(*open)(loaded);
		}
		if (waiting->isEmpty() || *opened >= kMaxFolders) {
			job->deleteLater();
		}
	});
	connect(job, &QObject::destroyed, this, [open] { *open = nullptr; }); // breaks the self-reference
	if (!tree || !index.isValid()) {
		job->deleteLater();
		return;
	}
	tree->expand(index);
	(*open)(index);
	if (waiting->isEmpty()) {
		job->deleteLater();
	} else {
		idle->start();
	}
}

void ExplorerPanel::showSortMenu()
{
	QMenu menu(this);
	const QString current = Settings::stringValue("explorer.sortOrder");
	const QList<QPair<QString, QString>> orders = { { QStringLiteral("default"), tr("Folders first, by name") }, { QStringLiteral("mixed"), tr("By name") },
		{ QStringLiteral("type"), tr("By type") }, { QStringLiteral("modified"), tr("By date modified") }, { QStringLiteral("size"), tr("By size") } };
	for (const auto &o : orders) {
		QAction *a = menu.addAction(o.second, this, [value = o.first] { Settings::setValue(QStringLiteral("explorer.sortOrder"), value); });
		a->setCheckable(true);
		a->setChecked(current == o.first);
	}
	menu.exec(QCursor::pos());
}
