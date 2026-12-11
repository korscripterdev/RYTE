#include "ui/WelcomePage.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// A feature a day: each names the command "Try It" runs. Tips for commands already used are skipped.
struct Tip
{
	const char *text;
	const char *command;
};

const Tip kTips[] = {
	{ QT_TRANSLATE_NOOP("WelcomePage", "Ctrl+Tab shows the places you edited lately with a preview; let go to jump there."), "Recent Locations" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "A scratch tab keeps notes and snippets without saving a file, even after a restart."), "New Scratch Tab…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Undo History lists every edit of the file; pick a moment to go back to it."), "Undo History…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Copy Reference copies file:line, a Markdown link or a GitHub link to where the cursor is."), "Copy Reference…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Everything you copied is kept: paste an older item from the clipboard history."), "Paste from Clipboard History…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Click the branch in the status bar to see every changed file with its added and removed lines."), "Git: Show Changed Files" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Bookmarks mark lines to come back to; they move with the text."), "Toggle Bookmark" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Flip Editor Layout turns side-by-side editors into top-and-bottom ones (and back)."), "Flip Editor Layout" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Zen Mode hides everything but the editor. Ctrl+K Z again to come back."), "Zen Mode" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Expand Selection grows the selection to the word, the string, the block … one step at a time (Shift+Alt+→)."), "Expand Selection" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Select All Occurrences puts a cursor on every match of the selection (Ctrl+Shift+L)."), "Select All Occurrences" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Compare the file with what is on the clipboard, side by side."), "Compare Active File with Clipboard" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Theme Studio changes every color and the window's look, with a live preview."), "Theme Studio" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Insert Symbol finds arrows, math signs and other characters by name."), "Insert Symbol…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Run Current File with Options remembers arguments, an input file and the expected output for each file."), "Run Current File with Options…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Run Again (Ctrl+Shift+F5) repeats whatever you ran last."), "Run Again" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Typed Korean with the English layout (dkssud)? Convert it in place from Edit › Transform."), "Convert Text Typed in the Wrong Keyboard Layout (한/영)" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Check Settings finds broken settings.json, missing fonts and shortcuts used twice."), "Preferences: Check Settings" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "In the command palette, type \"set\" and a setting with a value (set tab size 2) to change it right there."), "Command Palette…" },
	{ QT_TRANSLATE_NOOP("WelcomePage", "Shift+click a menu item to read its help instead of running it."), "" },
};

QPushButton *linkButton(const QString &icon, const QString &text, QWidget *parent)
{
	auto *b = new QPushButton(RYTE_THEME.icon(icon, RYTE_THEME.theme().color("accent")), QStringLiteral("  ") + text, parent);
	b->setFlat(true);
	b->setCursor(Qt::PointingHandCursor);
	b->setStyleSheet(QStringLiteral("QPushButton { text-align: left; border: none; background: transparent; padding: 6px 4px; }"
									"QPushButton:hover { color: %1; }").arg(RYTE_THEME.theme().color("accent").name()));
	return b;
}

} // namespace

WelcomePage::WelcomePage(QWidget *parent)
	: EditorTab(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	outer->addWidget(scroll);
	auto *content = new QWidget(scroll);
	scroll->setWidget(content);

	auto *root = new QVBoxLayout(content);
	root->setContentsMargins(64, 56, 64, 40);
	root->setSpacing(6);

	auto *logo = new QLabel(content);
	const qreal dpr = devicePixelRatioF();
	QPixmap mark(QStringLiteral(":/icons/logo-mark.png"));
	mark = mark.scaledToHeight(int(120 * dpr), Qt::SmoothTransformation);
	mark.setDevicePixelRatio(dpr);
	logo->setPixmap(mark);
	root->addWidget(logo, 0, Qt::AlignLeft);
	root->addSpacing(32);

	// Only what is needed to get going: open something, or pick up where you left off.
	auto *startTitle = new QLabel(tr("Start"), content);
	startTitle->setObjectName(QStringLiteral("Heading"));
	root->addWidget(startTitle);
	auto *newProject = linkButton(QStringLiteral("folder"), tr("New Project…"), content);
	root->addWidget(newProject, 0, Qt::AlignLeft);
	connect(newProject, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("New Project…")); });
	auto *openProject = linkButton(QStringLiteral("folder-open"), tr("Open Project…"), content);
	root->addWidget(openProject, 0, Qt::AlignLeft);
	connect(openProject, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Open Project…")); });
	auto *restore = linkButton(QStringLiteral("restart"), tr("Restore Last Session"), content);
	root->addWidget(restore, 0, Qt::AlignLeft);
	connect(restore, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Workspace: Restore Last Session")); });
	auto *recovery = linkButton(QStringLiteral("shield"), tr("Recovery Center"), content);
	root->addWidget(recovery, 0, Qt::AlignLeft);
	connect(recovery, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Workspace: Recovery Center")); });
	auto *newFile = linkButton(QStringLiteral("file"), tr("New File…"), content);
	auto *openFile = linkButton(QStringLiteral("file-code"), tr("Open File…"), content);
	auto *openFolder = linkButton(QStringLiteral("folder-open"), tr("Open Folder…"), content);
	for (QPushButton *b : { newFile, openFile, openFolder }) {
		root->addWidget(b, 0, Qt::AlignLeft);
	}
	auto *toolsGuide = linkButton(QStringLiteral("help"), QCoreApplication::translate("MainWindow", "Developer Tools Guide"), content);
	auto *agentWorkspace = linkButton(QStringLiteral("project"), QCoreApplication::translate("AgentWorkspace", "AI Workspace"), content);
	root->addWidget(agentWorkspace, 0, Qt::AlignLeft);
	connect(agentWorkspace, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("AI: Open Agent Workspace")); });
	root->addWidget(toolsGuide, 0, Qt::AlignLeft);
	connect(toolsGuide, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Developer Tools Guide")); });
	root->addSpacing(24);
	auto *recentTitle = new QLabel(tr("Recent"), content);
	recentTitle->setObjectName(QStringLiteral("Heading"));
	root->addWidget(recentTitle);
	m_recentFilter = new QLineEdit(content);
	m_recentFilter->setPlaceholderText(tr("Search recent projects"));
	m_recentFilter->setClearButtonEnabled(true);
	m_recentFilter->setMaximumWidth(420);
	root->addWidget(m_recentFilter, 0, Qt::AlignLeft);
	connect(m_recentFilter, &QLineEdit::textChanged, this, &WelcomePage::refreshRecent);
	m_recent = new QVBoxLayout;
	root->addLayout(m_recent);

	// A tip a day, and what changed in this version.
	root->addSpacing(24);
	m_tipBox = new QWidget(content);
	auto *tipLayout = new QVBoxLayout(m_tipBox);
	tipLayout->setContentsMargins(0, 0, 0, 0);
	tipLayout->setSpacing(6);
	auto *tipTitle = new QLabel(tr("Tip"), m_tipBox);
	tipTitle->setObjectName(QStringLiteral("Heading"));
	m_tipText = new QLabel(m_tipBox);
	m_tipText->setWordWrap(true);
	m_tipText->setMaximumWidth(560);
	auto *tipButtons = new QHBoxLayout;
	m_tipTry = new QPushButton(tr("Try It"), m_tipBox);
	auto *next = new QPushButton(tr("Next Tip"), m_tipBox);
	auto *hide = new QPushButton(tr("Hide Tips"), m_tipBox);
	hide->setFlat(true);
	tipButtons->addWidget(m_tipTry);
	tipButtons->addWidget(next);
	tipButtons->addWidget(hide);
	tipButtons->addStretch();
	tipLayout->addWidget(tipTitle);
	tipLayout->addWidget(m_tipText);
	tipLayout->addLayout(tipButtons);
	root->addWidget(m_tipBox);
	m_tipBox->setVisible(Settings::boolValue("workbench.welcome.showTips"));
	connect(next, &QPushButton::clicked, this, [this] { showTip(1); });
	connect(hide, &QPushButton::clicked, this, [this] {
		Settings::setValue(QStringLiteral("workbench.welcome.showTips"), false);
		m_tipBox->hide();
	});
	connect(m_tipTry, &QPushButton::clicked, this, [this] {
		if (m_tip >= 0) {
			emit runCommand(QString::fromUtf8(kTips[m_tip].command));
		}
	});
	showTip(0);
	root->addSpacing(12);
	auto *launcher = linkButton(QStringLiteral("zap"), tr("RYTE Launcher: find any setting or place"), content);
	root->addWidget(launcher, 0, Qt::AlignLeft);
	connect(launcher, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("RYTE Launcher…")); });
	auto *settings = linkButton(QStringLiteral("settings"), tr("Settings"), content);
	root->addWidget(settings, 0, Qt::AlignLeft);
	connect(settings, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Settings")); });
	auto *extensions = linkButton(QStringLiteral("extensions"), tr("Extensions"), content);
	root->addWidget(extensions, 0, Qt::AlignLeft);
	connect(extensions, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Extensions")); });
	auto *setup = linkButton(QStringLiteral("settings"), tr("Setup Wizard…"), content);
	root->addWidget(setup, 0, Qt::AlignLeft);
	connect(setup, &QPushButton::clicked, this, [this] { emit runCommand(QStringLiteral("Setup Wizard…")); });
	auto *whatsNew = linkButton(QStringLiteral("info"), tr("What's New in RYTE %1").arg(QStringLiteral(RYTE_VERSION)), content);
	root->addWidget(whatsNew, 0, Qt::AlignLeft);
	connect(whatsNew, &QPushButton::clicked, this, &WelcomePage::openWhatsNew);
	root->addStretch();

	connect(newFile, &QPushButton::clicked, this, &WelcomePage::newFile);
	connect(openFile, &QPushButton::clicked, this, &WelcomePage::openFile);
	connect(openFolder, &QPushButton::clicked, this, &WelcomePage::openFolder);

	refreshRecent();
	QTimer::singleShot(0, content, [content] { Anim::fadeIn(content, Anim::ms("animation.welcome", 420)); });
}

void WelcomePage::refreshRecent()
{
	while (QLayoutItem *item = m_recent->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	QStringList recent;
	for (const QString &p : QSettings().value(QStringLiteral("recentFolders")).toStringList()) {
		const QString composed = p.normalized(QString::NormalizationForm_C); // one entry per folder, however it was spelled
		if (!recent.contains(composed)) {
			recent << composed;
		}
	}
	const QString filter = m_recentFilter ? m_recentFilter->text().trimmed() : QString();
	if (!filter.isEmpty()) {
		recent = recent.filter(filter, Qt::CaseInsensitive);
	}
	if (recent.isEmpty()) {
		auto *none = new QLabel(tr("No recent folders"), this);
		none->setObjectName(QStringLiteral("Muted"));
		m_recent->addWidget(none);
		return;
	}
	for (const QString &path : recent.mid(0, Settings::intValue("workbench.welcome.showRecent"))) {
		auto *b = linkButton(QStringLiteral("folder"), QFileInfo(path).fileName() + QStringLiteral("   ") + QDir::toNativeSeparators(path), this);
		b->setToolTip(path);
		connect(b, &QPushButton::clicked, this, [this, path] { emit openRecent(path); });
		m_recent->addWidget(b);
	}
}

// step 0: today's tip; 1: the next one. Tips whose command was already used are skipped.
void WelcomePage::showTip(int step)
{
	constexpr int count = int(sizeof(kTips) / sizeof(kTips[0]));
	const QStringList used = QSettings().value(QStringLiteral("commands/used")).toStringList();
	int start = m_tip < 0 ? int(QDate::currentDate().toJulianDay() % count) : m_tip + step;
	for (int i = 0; i < count; ++i) {
		const int candidate = (start + i) % count;
		const QString command = QString::fromUtf8(kTips[candidate].command);
		if (!command.isEmpty() && used.contains(command) && i < count - 1) {
			continue;
		}
		m_tip = candidate;
		break;
	}
	m_tipText->setText(tr(kTips[m_tip].text));
	m_tipTry->setVisible(kTips[m_tip].command[0] != '\0');
}
