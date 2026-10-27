#pragma once

#include "editor/EditorTab.h"
#include "security/Dependencies.h"

class QLabel;
class QTreeWidget;

// The vulnerable dependencies of the open folder, grouped by severity: package and version,
// advisory, what it is about, the versions that fix it and the lock file. Double-click goes to the
// package in the lock file; the menu opens the advisory or runs the upgrade in the terminal.
class DependencyReport : public EditorTab
{
	Q_OBJECT

public:
	explicit DependencyReport(QWidget *parent = nullptr);
	QString title() const override { return tr("Dependency Vulnerabilities"); }
	QString iconName() const override { return QStringLiteral("warning"); }
	void setChecking(int packages, int lockFiles);
	void setFindings(const QList<Dependencies::Finding> &findings, int packages, const QString &error);
	void reload() override { emit refreshRequested(); }

	// The command that moves a package to a fixed version, for its lock file's package manager.
	static QString upgradeCommand(const Dependencies::Package &package, const QString &fixedVersion);

signals:
	void refreshRequested();
	void openLocation(const QString &path, int line);
	void runCommand(const QString &command, const QString &cwd);

private:
	QLabel *m_status;
	QTreeWidget *m_tree;
	QList<Dependencies::Finding> m_findings;
};
