#include "studio/home/HackPanel.h"

#include "studio/home/HackProject.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

HackPanel::HackPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 8);
	layout->setSpacing(8);
	const QColor accent = RYTE_THEME.theme().color("accent");
	auto *badge = new QLabel(tr("HACKABLE STUDIO"), this);
	QFont small = badge->font();
	small.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
	badge->setFont(small);
	badge->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 700;").arg(accent.name()));
	layout->addWidget(badge);
	m_name = new QLabel(this);
	m_name->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 700;"));
	layout->addWidget(m_name);
	m_path = new QLabel(this);
	m_path->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_path);

	// the tools, two to a row
	auto *grid = new QGridLayout;
	grid->setSpacing(4);
	const QList<std::tuple<QString, QString, QString, QString>> tools {
		{ QStringLiteral("cpu"), tr("Reverse"), tr("Disassemble and decompile a program (ELF, PE, Mach-O)"), QStringLiteral("Reverse: Open for Reversing…") },
		{ QStringLiteral("decode"), tr("Hex"), tr("Edit any file's bytes"), QStringLiteral("Open in Hex Editor") },
		{ QStringLiteral("shield"), tr("XSS"), tr("Test a URL's parameters for reflected XSS"), QStringLiteral("Security: Scan URL for Reflected XSS") },
		{ QStringLiteral("shield"), tr("SQLi"), tr("Test a URL's parameters for SQL injection"), QStringLiteral("Security: Scan URL for SQL Injection") },
		{ QStringLiteral("shield"), tr("Exposure"), tr("Find cookies, tokens and serials a URL exposes"), QStringLiteral("Security: Scan URL for Exposed Secrets") },
		{ QStringLiteral("shield"), tr("Injection"), tr("Open redirect, path traversal and command injection"), QStringLiteral("Security: Scan URL for Injection Flaws") },
		{ QStringLiteral("shield"), tr("Misconfig"), tr("Security headers, CORS, exposed files and TLS"), QStringLiteral("Security: Scan URL for Misconfiguration") },
		{ QStringLiteral("shield"), tr("Attack Log"), tr("Find injection, scanners and brute force in access logs"), QStringLiteral("Forensics: Detect Attacks in Access Log") },
		{ QStringLiteral("shield"), tr("YARA"), tr("Match signature rules against files"), QStringLiteral("Forensics: Scan Files with YARA Rules") },
		{ QStringLiteral("shield"), tr("Hash"), tr("Identify a hash and crack it with a wordlist"), QStringLiteral("Forensics: Identify or Crack a Hash") },
		{ QStringLiteral("shield"), tr("JWT"), tr("Decode a JWT, flag alg:none and crack the HMAC secret"), QStringLiteral("Forensics: Inspect a JWT") },
		{ QStringLiteral("shield"), tr("Secrets"), tr("Find keys and passwords left in the folder"), QStringLiteral("Security: Scan Workspace for Secrets") },
		{ QStringLiteral("shield"), tr("Vulnerabilities"), tr("Check the dependencies for known vulnerabilities"), QStringLiteral("Security: Check Dependencies for Vulnerabilities") },
		{ QStringLiteral("search"), tr("Semgrep"), tr("Look for risky code patterns with Semgrep"), QStringLiteral("Security: Run Semgrep on Workspace") },
		{ QStringLiteral("git"), tr("Git History"), tr("Find secrets in earlier commits"), QStringLiteral("Security: Scan Git History for Secrets") },
		{ QStringLiteral("code-js"), tr("Java / JAR"), tr("Decompile a .jar or .class file"), QStringLiteral("Reverse: Decompile JAR or Class…") },
		{ QStringLiteral("package"), tr("APK"), tr("Decode an Android package with apktool"), QStringLiteral("Android: Decode APK (apktool)…") },
	};
	const QColor icon = RYTE_THEME.theme().color("icon");
	for (int i = 0; i < tools.size(); ++i) {
		const auto &[iconName, label, tip, command] = tools[i];
		auto *b = new QToolButton(this);
		b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		b->setIcon(RYTE_THEME.icon(iconName, icon));
		b->setText(label);
		b->setToolTip(tip);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, [this, c = command] { emit runCommand(c); });
		grid->addWidget(b, i / 2, i % 2);
	}
	layout->addLayout(grid);

	auto *head = new QHBoxLayout;
	m_count = new QLabel(this);
	m_count->setStyleSheet(QStringLiteral("font-weight: 700;"));
	head->addWidget(m_count, 1);
	auto *reload = new QToolButton(this);
	reload->setIcon(RYTE_THEME.icon(QStringLiteral("refresh"), icon));
	reload->setToolTip(tr("Look for programs again"));
	reload->setAutoRaise(true);
	connect(reload, &QToolButton::clicked, this, &HackPanel::refresh);
	head->addWidget(reload);
	layout->addLayout(head);
	m_tree = new QTreeWidget(this);
	m_tree->setHeaderHidden(true);
	m_tree->setRootIsDecorated(false);
	m_tree->setFrameShape(QFrame::NoFrame);
	m_tree->setStyleSheet(QStringLiteral("background: transparent;"));
	m_tree->setToolTip(tr("Double-click to take it apart"));
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { emit openRequested(item->data(0, Qt::UserRole).toString()); });
	layout->addWidget(m_tree, 1);

	m_empty = new QWidget(this);
	auto *emptyLayout = new QVBoxLayout(m_empty);
	emptyLayout->setContentsMargins(0, 16, 0, 0);
	auto *hint = new QLabel(tr("Open a folder to list the programs in it, or use the tools above on any file."), m_empty);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	emptyLayout->addWidget(hint);
	auto *open = new QPushButton(tr("Open Folder…"), m_empty);
	connect(open, &QPushButton::clicked, this, &HackPanel::openFolderRequested);
	emptyLayout->addWidget(open);
	emptyLayout->addStretch(1);
	layout->addWidget(m_empty, 1);
	refresh();
}

void HackPanel::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	refresh();
}

void HackPanel::refresh()
{
	const QString folder = m_folder ? m_folder() : QString();
	const bool has = !folder.isEmpty();
	m_name->setText(has ? QFileInfo(folder).fileName() : tr("No folder"));
	m_path->setText(has ? m_path->fontMetrics().elidedText(QDir::toNativeSeparators(folder), Qt::ElideMiddle, qMax(120, width() - 30)) : QString());
	m_path->setToolTip(QDir::toNativeSeparators(folder));
	m_tree->setVisible(has);
	m_count->setVisible(has);
	m_empty->setVisible(!has);
	m_tree->clear();
	if (!has) {
		return;
	}
	const QStringList programs = HackProject::scanBinaries(folder);
	m_count->setText(tr("Programs  %1").arg(programs.size()));
	const QColor color = RYTE_THEME.theme().color("icon");
	for (const QString &path : programs) {
		auto *item = new QTreeWidgetItem(m_tree, { QDir(folder).relativeFilePath(path) });
		item->setIcon(0, RYTE_THEME.icon(QStringLiteral("cpu"), color));
		item->setData(0, Qt::UserRole, path);
		item->setToolTip(0, QDir::toNativeSeparators(path));
	}
}
