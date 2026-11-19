#include "security/DependencyReport.h"

#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {

enum Role { IndexRole = Qt::UserRole + 1 };

QString severityLabel(const QString &severity)
{
	if (severity == QLatin1String("critical")) {
		return DependencyReport::tr("Critical");
	}
	if (severity == QLatin1String("high")) {
		return DependencyReport::tr("High");
	}
	if (severity == QLatin1String("moderate") || severity == QLatin1String("medium")) {
		return DependencyReport::tr("Moderate");
	}
	if (severity == QLatin1String("low")) {
		return DependencyReport::tr("Low");
	}
	return DependencyReport::tr("Unrated");
}

} // namespace

DependencyReport::DependencyReport(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 12, 16, 8);
	auto *bar = new QHBoxLayout;
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	auto *refresh = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Check Again"), this);
	bar->addWidget(m_status, 1);
	bar->addWidget(refresh);
	layout->addLayout(bar);
	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("Table"));
	m_tree->setHeaderLabels({ tr("Package"), tr("Advisory"), tr("Summary"), tr("Fixed In"), tr("Lock File") });
	m_tree->setRootIsDecorated(true);
	m_tree->setUniformRowHeights(true);
	m_tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_tree, 1);
	auto *note = new QLabel(tr("Package names and versions from the lock files are looked up on OSV.dev; nothing else is sent."), this);
	note->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(note);
	connect(refresh, &QPushButton::clicked, this, &DependencyReport::refreshRequested);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QVariant index = item->data(0, IndexRole);
		if (index.isValid()) {
			const Dependencies::Finding &f = m_findings.at(index.toInt());
			emit openLocation(f.package.file, f.package.line);
		}
	});
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_tree->itemAt(pos);
		if (!item || !item->data(0, IndexRole).isValid()) {
			return;
		}
		const Dependencies::Finding f = m_findings.at(item->data(0, IndexRole).toInt());
		const QString fixed = f.vulnerability.fixedVersions.value(0);
		const QString command = fixed.isEmpty() ? QString() : upgradeCommand(f.package, fixed);
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("external")), tr("Open Advisory"), this, [f] { QDesktopServices::openUrl(QUrl(f.vulnerability.url)); });
		menu.addAction(tr("Show in Lock File"), this, [this, f] { emit openLocation(f.package.file, f.package.line); });
		if (!command.isEmpty()) {
			menu.addSeparator();
			menu.addAction(RYTE_THEME.icon(QStringLiteral("play")), tr("Upgrade in Terminal: %1").arg(command), this,
				[this, f, command] { emit runCommand(command, QFileInfo(f.package.file).absolutePath()); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Upgrade Command"), this, [command] { QApplication::clipboard()->setText(command); });
		}
		menu.addAction(tr("Copy Advisory ID"), this, [f] { QApplication::clipboard()->setText(f.vulnerability.id); });
		menu.exec(m_tree->viewport()->mapToGlobal(pos));
	});
}

void DependencyReport::setChecking(int packages, int lockFiles)
{
	m_status->setText(tr("Checking %n package(s) on OSV.dev…", nullptr, packages) + QStringLiteral("  ") + tr("(%n lock file(s))", nullptr, lockFiles));
}

void DependencyReport::setFindings(const QList<Dependencies::Finding> &findings, int packages, const QString &error)
{
	m_findings = findings;
	m_tree->clear();
	if (!error.isEmpty()) {
		m_status->setText(tr("Could not reach OSV.dev: %1").arg(error));
		return;
	}
	QSet<QString> affected;
	for (const Dependencies::Finding &f : findings) {
		affected.insert(f.package.name + QLatin1Char('@') + f.package.version);
	}
	m_status->setText(findings.isEmpty() ? tr("No known vulnerabilities in %n package(s).", nullptr, packages)
										 : tr("%n known vulnerability(ies)", nullptr, int(findings.size())) + QStringLiteral(" · ")
				+ tr("in %n of the packages", nullptr, int(affected.size())) + QStringLiteral(" · ") + tr("%n package(s) checked", nullptr, packages));
	QHash<QString, QTreeWidgetItem *> groups;
	const Theme &theme = RYTE_THEME.theme();
	for (int i = 0; i < findings.size(); ++i) {
		const Dependencies::Finding &f = findings.at(i);
		const QString severity = f.vulnerability.severity;
		QTreeWidgetItem *group = groups.value(severity);
		if (!group) {
			group = new QTreeWidgetItem(m_tree, { severityLabel(severity) });
			const int rank = Dependencies::severityRank(severity);
			group->setIcon(0, RYTE_THEME.icon(rank >= 3 ? QStringLiteral("error") : rank >= 1 ? QStringLiteral("warning") : QStringLiteral("info"),
								  theme.color(rank >= 3 ? "error" : rank >= 1 ? "warning" : "textMuted")));
			group->setExpanded(true);
			QFont bold = group->font(0);
			bold.setBold(true);
			group->setFont(0, bold);
			groups.insert(severity, group);
		}
		const QString advisory = f.vulnerability.aliases.isEmpty() ? f.vulnerability.id : f.vulnerability.aliases.first();
		auto *item = new QTreeWidgetItem(group, { QStringLiteral("%1 %2").arg(f.package.name, f.package.version) + (f.package.direct ? QString() : tr(" (indirect)")),
													advisory, f.vulnerability.summary, f.vulnerability.fixedVersions.join(QStringLiteral(", ")),
													QFileInfo(f.package.file).fileName() });
		item->setData(0, IndexRole, i);
		item->setToolTip(1, f.vulnerability.id + (f.vulnerability.aliases.isEmpty() ? QString() : QStringLiteral(" · ") + f.vulnerability.aliases.join(QStringLiteral(", "))));
		item->setToolTip(2, f.vulnerability.summary);
		item->setToolTip(4, f.package.file);
		group->setText(0, QStringLiteral("%1 (%2)").arg(severityLabel(severity)).arg(group->childCount()));
	}
	for (int c = 0; c < m_tree->columnCount() - 1; ++c) {
		if (c != 2) {
			m_tree->resizeColumnToContents(c);
		}
	}
}

QString DependencyReport::upgradeCommand(const Dependencies::Package &p, const QString &fixed)
{
	const QString lock = QFileInfo(p.file).fileName();
	if (p.ecosystem == QLatin1String("npm")) {
		const QString target = p.name + QLatin1Char('@') + fixed;
		if (lock == QLatin1String("pnpm-lock.yaml")) {
			return p.direct ? QStringLiteral("pnpm add %1").arg(target) : QStringLiteral("pnpm update --recursive %1").arg(p.name);
		}
		if (lock == QLatin1String("yarn.lock")) {
			return p.direct ? QStringLiteral("yarn add %1").arg(target) : QStringLiteral("yarn upgrade %1").arg(p.name);
		}
		return p.direct ? QStringLiteral("npm install %1").arg(target) : QStringLiteral("npm update %1").arg(p.name);
	}
	if (p.ecosystem == QLatin1String("PyPI")) {
		if (lock == QLatin1String("poetry.lock")) {
			return p.direct ? QStringLiteral("poetry add \"%1>=%2\"").arg(p.name, fixed) : QStringLiteral("poetry update %1").arg(p.name);
		}
		if (lock == QLatin1String("Pipfile.lock")) {
			return QStringLiteral("pipenv install \"%1>=%2\"").arg(p.name, fixed);
		}
		return QStringLiteral("pip install \"%1>=%2\"").arg(p.name, fixed);
	}
	if (p.ecosystem == QLatin1String("crates.io")) {
		return QStringLiteral("cargo update -p %1@%2 --precise %3").arg(p.name, p.version, fixed);
	}
	if (p.ecosystem == QLatin1String("Go")) {
		return QStringLiteral("go get %1@v%2").arg(p.name, fixed);
	}
	if (p.ecosystem == QLatin1String("Packagist")) {
		return p.direct ? QStringLiteral("composer require \"%1:^%2\"").arg(p.name, fixed) : QStringLiteral("composer update %1").arg(p.name);
	}
	return QString();
}
