#include "studio/home/DevProjectPanel.h"

#include "studio/home/DevProject.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

DevProjectPanel::DevProjectPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 8);
	layout->setSpacing(8);
	auto *badge = new QLabel(tr("DEV STUDIO"), this);
	badge->setObjectName(QStringLiteral("Muted"));
	QFont small = badge->font();
	small.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
	badge->setFont(small);
	badge->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 700;").arg(RYTE_THEME.theme().color("accent").name()));
	layout->addWidget(badge);
	m_name = new QLabel(this);
	m_name->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 700;"));
	layout->addWidget(m_name);
	m_path = new QLabel(this);
	m_path->setObjectName(QStringLiteral("Muted"));
	m_path->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_path);

	auto *actions = new QHBoxLayout;
	auto *run = new QPushButton(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accent")), tr("Run"), this);
	run->setToolTip(tr("Run the open screen as an app, the open flow, or play the open scene"));
	connect(run, &QPushButton::clicked, this, &DevProjectPanel::runRequested);
	actions->addWidget(run, 1);
	auto *reload = new QToolButton(this);
	reload->setIcon(RYTE_THEME.icon(QStringLiteral("refresh"), RYTE_THEME.theme().color("icon")));
	reload->setToolTip(tr("Refresh the project"));
	reload->setAutoRaise(true);
	connect(reload, &QToolButton::clicked, this, &DevProjectPanel::refresh);
	actions->addWidget(reload);
	layout->addLayout(actions);

	auto *news = new QHBoxLayout;
	news->setSpacing(4);
	const QList<QPair<NewKind, QString>> kinds { { Screen, tr("+ Screen") }, { Flow, tr("+ Flow") }, { Scene, tr("+ Scene") } };
	for (const auto &[kind, label] : kinds) {
		auto *b = new QPushButton(label, this);
		b->setToolTip(tr("Make a new file in the project folder and open it"));
		connect(b, &QPushButton::clicked, this, [this, k = kind] { emit newRequested(k); });
		news->addWidget(b);
	}
	layout->addLayout(news);

	m_tree = new QTreeWidget(this);
	m_tree->setHeaderHidden(true);
	m_tree->setFrameShape(QFrame::NoFrame);
	m_tree->setRootIsDecorated(true);
	m_tree->setStyleSheet(QStringLiteral("background: transparent;"));
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString path = item->data(0, Qt::UserRole).toString();
		if (!path.isEmpty()) {
			emit openRequested(path);
		}
	});
	layout->addWidget(m_tree, 1);

	m_empty = new QWidget(this);
	auto *emptyLayout = new QVBoxLayout(m_empty);
	emptyLayout->setContentsMargins(0, 24, 0, 0);
	auto *hint = new QLabel(tr("A Dev project is a folder. Open one to see its screens, flows, scenes and assets here."), m_empty);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	emptyLayout->addWidget(hint);
	auto *open = new QPushButton(tr("Open Project Folder…"), m_empty);
	connect(open, &QPushButton::clicked, this, &DevProjectPanel::openFolderRequested);
	emptyLayout->addWidget(open);
	emptyLayout->addStretch(1);
	layout->addWidget(m_empty, 1);
	refresh();
}

void DevProjectPanel::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	refresh();
}

void DevProjectPanel::refresh()
{
	const QString folder = m_folder ? m_folder() : QString();
	const bool has = !folder.isEmpty();
	m_name->setText(has ? QFileInfo(folder).fileName() : tr("No project"));
	// long paths would widen the side bar; the full one is in the tooltip
	m_path->setText(has ? m_path->fontMetrics().elidedText(QDir::toNativeSeparators(folder), Qt::ElideMiddle, qMax(120, width() - 30)) : QString());
	m_path->setToolTip(QDir::toNativeSeparators(folder));
	m_tree->setVisible(has);
	m_empty->setVisible(!has);
	m_tree->clear();
	if (!has) {
		return;
	}
	const QStringList titles { tr("Screens"), tr("Flows"), tr("Scenes"), tr("Assets") };
	const QStringList icons { QStringLiteral("layout"), QStringLiteral("play"), QStringLiteral("diamond"), QStringLiteral("image") };
	const QColor color = RYTE_THEME.theme().color("icon");
	const QList<QStringList> groups = DevProject::scan(folder);
	for (int g = 0; g < groups.size(); ++g) {
		auto *top = new QTreeWidgetItem(m_tree, { QStringLiteral("%1  %2").arg(titles[g]).arg(groups[g].size()) });
		top->setIcon(0, RYTE_THEME.icon(icons[g], color));
		QFont f = top->font(0);
		f.setBold(true);
		top->setFont(0, f);
		for (const QString &path : groups[g]) {
			auto *item = new QTreeWidgetItem(top, { QDir(folder).relativeFilePath(path) });
			item->setData(0, Qt::UserRole, path);
			item->setToolTip(0, QDir::toNativeSeparators(path));
		}
		top->setExpanded(g < 3 || groups[g].size() <= 20);
	}
}
