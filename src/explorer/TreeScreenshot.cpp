#include "explorer/TreeScreenshot.h"

#include "core/Settings.h"
#include "explorer/ExplorerPanel.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int kPathRole = Qt::UserRole;
constexpr int kMaxEntries = 5000;

} // namespace

TreeScreenshot::TreeScreenshot(const QString &folder, QWidget *parent)
	: QDialog(parent)
	, m_folder(folder)
{
	setWindowTitle(tr("Screenshot of %1").arg(QFileInfo(folder).fileName()));
	resize(980, 640);
	auto *layout = new QVBoxLayout(this);
	auto *hint = new QLabel(tr("Uncheck entries to leave them out; expand or collapse folders as they should appear."), this);
	hint->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(hint);
	auto *split = new QSplitter(this);
	auto *left = new QWidget(split);
	auto *leftLayout = new QVBoxLayout(left);
	leftLayout->setContentsMargins(0, 0, 0, 0);
	m_pick = new QTreeWidget(left);
	m_pick->setHeaderHidden(true);
	m_pick->setUniformRowHeights(true);
	auto *buttons = new QHBoxLayout;
	auto *expand = new QPushButton(tr("Expand All"), left);
	auto *collapse = new QPushButton(tr("Collapse All"), left);
	m_showRoot = new QCheckBox(tr("Show the folder itself"), left);
	m_showRoot->setChecked(true);
	buttons->addWidget(expand);
	buttons->addWidget(collapse);
	buttons->addStretch();
	buttons->addWidget(m_showRoot);
	leftLayout->addLayout(buttons);
	leftLayout->addWidget(m_pick, 1);
	auto *scroll = new QScrollArea(split);
	scroll->setWidgetResizable(false);
	scroll->setAlignment(Qt::AlignCenter);
	m_preview = new QLabel(scroll);
	scroll->setWidget(m_preview);
	split->addWidget(left);
	split->addWidget(scroll);
	split->setSizes({ 380, 600 });
	layout->addWidget(split, 1);

	auto *box = new QDialogButtonBox(this);
	QPushButton *copy = box->addButton(tr("Copy Image"), QDialogButtonBox::ActionRole);
	QPushButton *save = box->addButton(tr("Save as PNG…"), QDialogButtonBox::ActionRole);
	box->addButton(QDialogButtonBox::Close);
	layout->addWidget(box);
	connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setImage(image()); });
	connect(save, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Save Screenshot"),
			QDir::home().filePath(QFileInfo(m_folder).fileName() + QStringLiteral("-tree.png")), tr("PNG image (*.png)"));
		if (!path.isEmpty()) {
			image().save(path, "PNG");
		}
	});

	auto *rootItem = new QTreeWidgetItem(m_pick, { QFileInfo(folder).fileName() });
	rootItem->setIcon(0, ExplorerModel::iconFor(folder, true));
	rootItem->setData(0, kPathRole, folder);
	rootItem->setCheckState(0, Qt::Checked);
	fill(rootItem, folder, 0);
	rootItem->setExpanded(true);

	m_timer.setSingleShot(true);
	m_timer.setInterval(80);
	connect(&m_timer, &QTimer::timeout, this, &TreeScreenshot::updatePreview);
	connect(m_pick, &QTreeWidget::itemChanged, &m_timer, qOverload<>(&QTimer::start));
	connect(m_pick, &QTreeWidget::itemExpanded, &m_timer, qOverload<>(&QTimer::start));
	connect(m_pick, &QTreeWidget::itemCollapsed, &m_timer, qOverload<>(&QTimer::start));
	connect(m_showRoot, &QCheckBox::toggled, &m_timer, qOverload<>(&QTimer::start));
	connect(expand, &QPushButton::clicked, this, [this] { setAllExpanded(true); });
	connect(collapse, &QPushButton::clicked, this, [this] { setAllExpanded(false); });
	updatePreview();
}

void TreeScreenshot::open(const QString &folder, QWidget *parent)
{
	auto *dialog = new TreeScreenshot(folder, parent);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->show();
}

void TreeScreenshot::fill(QTreeWidgetItem *parent, const QString &dir, int depth)
{
	// What the explorer shows: no dot files unless shown there, no files.exclude entries.
	QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot;
	if (Settings::boolValue("explorer.showHiddenFiles")) {
		filters |= QDir::Hidden;
	}
	const QStringList excluded = Settings::boolValue("explorer.applyExcludes") ? Settings::listValue("files.exclude") : QStringList();
	const QStringList hidden = Settings::listValue("explorer.screenshotHide");
	const QStringList collapsed = Settings::listValue("explorer.expandAllExclude");
	for (const QFileInfo &info : QDir(dir).entryInfoList(filters, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase)) {
		if (m_count >= kMaxEntries || ExplorerRules::matches(excluded, info.absoluteFilePath())) {
			continue;
		}
		++m_count;
		auto *item = new QTreeWidgetItem(parent, { info.fileName() });
		item->setIcon(0, ExplorerModel::iconFor(info.absoluteFilePath(), info.isDir()));
		item->setData(0, kPathRole, info.absoluteFilePath());
		item->setCheckState(0, ExplorerRules::matches(hidden, info.absoluteFilePath()) ? Qt::Unchecked : Qt::Checked);
		if (info.isDir() && !info.isSymLink() && depth < 12) {
			fill(item, info.absoluteFilePath(), depth + 1);
			item->setExpanded(!ExplorerRules::matches(collapsed, info.absoluteFilePath()));
		}
	}
}

void TreeScreenshot::setAllExpanded(bool expanded)
{
	const QSignalBlocker blocker(m_pick);
	for (QTreeWidgetItemIterator it(m_pick); *it; ++it) {
		(*it)->setExpanded(expanded || *it == m_pick->topLevelItem(0));
	}
	updatePreview();
}

QImage TreeScreenshot::image() const
{
	// A tree with only the checked entries, opened like the pick tree, painted at its full size.
	QTreeWidget out;
	out.setHeaderHidden(true);
	out.setRootIsDecorated(true);
	out.setFrameShape(QFrame::NoFrame);
	out.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	out.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	out.setFocusPolicy(Qt::NoFocus);
	out.setIconSize(QSize(16, 16));
	std::function<void(QTreeWidgetItem *, QTreeWidgetItem *)> copy = [&](QTreeWidgetItem *from, QTreeWidgetItem *to) {
		for (int i = 0; i < from->childCount(); ++i) {
			QTreeWidgetItem *child = from->child(i);
			if (child->checkState(0) != Qt::Checked) {
				continue;
			}
			auto *item = to ? new QTreeWidgetItem(to, { child->text(0) }) : new QTreeWidgetItem(&out, { child->text(0) });
			item->setIcon(0, child->icon(0));
			copy(child, item);
			item->setExpanded(child->isExpanded());
		}
	};
	QTreeWidgetItem *root = m_pick->topLevelItem(0);
	if (m_showRoot->isChecked()) {
		auto *top = new QTreeWidgetItem(&out, { root->text(0) });
		top->setIcon(0, root->icon(0));
		copy(root, top);
		top->setExpanded(true);
	} else {
		copy(root, nullptr);
	}
	int rows = 0;
	for (QTreeWidgetItemIterator it(&out, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
		QTreeWidgetItem *p = (*it)->parent();
		bool visible = true;
		for (; p; p = p->parent()) {
			visible &= p->isExpanded();
		}
		rows += visible;
	}
	out.resizeColumnToContents(0);
	const int rowHeight = qMax(1, out.sizeHintForRow(0));
	out.resize(qMax(160, out.columnWidth(0) + 24), qMax(1, rows) * rowHeight + 12);
	out.setAttribute(Qt::WA_DontShowOnScreen);
	out.show(); // lays the items out; never visible
	return out.grab().toImage();
}

void TreeScreenshot::updatePreview()
{
	const QImage shot = image();
	m_preview->setPixmap(QPixmap::fromImage(shot));
	m_preview->resize(m_preview->sizeHint());
}
