#include "ui/WelcomePage.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

namespace {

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

	auto *logoRow = new QHBoxLayout;
	auto *logo = new QLabel(content);
	const qreal dpr = devicePixelRatioF();
	QPixmap mark(QStringLiteral(":/icons/logo-mark.png"));
	mark = mark.scaledToHeight(int(150 * dpr), Qt::SmoothTransformation);
	mark.setDevicePixelRatio(dpr);
	logo->setPixmap(mark);
	auto *titles = new QVBoxLayout;
	auto *tagline = new QLabel(tr("Write fast. Build anything."), content);
	QFont taglineFont = tagline->font();
	taglineFont.setPixelSize(18);
	tagline->setFont(taglineFont);
	auto *byline = new QLabel(tr("by korscripterdev"), content);
	byline->setObjectName(QStringLiteral("Muted"));
	titles->addStretch();
	titles->addWidget(tagline);
	titles->addWidget(byline);
	titles->addStretch();
	logoRow->addWidget(logo);
	logoRow->addSpacing(28);
	logoRow->addLayout(titles);
	logoRow->addStretch();
	root->addLayout(logoRow);
	root->addSpacing(36);

	auto *columns = new QHBoxLayout;
	columns->setSpacing(48);

	auto *start = new QVBoxLayout;
	auto *startTitle = new QLabel(tr("Start"), content);
	startTitle->setObjectName(QStringLiteral("Heading"));
	start->addWidget(startTitle);
	auto *newFile = linkButton(QStringLiteral("file"), tr("New File…"), content);
	auto *openFile = linkButton(QStringLiteral("file-code"), tr("Open File…"), content);
	auto *openFolder = linkButton(QStringLiteral("folder-open"), tr("Open Folder…"), content);
	auto *clone = linkButton(QStringLiteral("git"), tr("Clone Git Repository…"), content);
	auto *themes = linkButton(QStringLiteral("palette"), tr("Open Theme Studio"), content);
	auto *palette = linkButton(QStringLiteral("search"), tr("Show All Commands"), content);
	for (QPushButton *b : { newFile, openFile, openFolder, clone, themes, palette }) {
		start->addWidget(b);
	}
	start->addSpacing(24);
	auto *recentTitle = new QLabel(tr("Recent"), content);
	recentTitle->setObjectName(QStringLiteral("Heading"));
	start->addWidget(recentTitle);
	m_recent = new QVBoxLayout;
	start->addLayout(m_recent);
	start->addStretch();

	auto *learn = new QVBoxLayout;
	auto *learnTitle = new QLabel(tr("Built in, no extensions needed"), content);
	learnTitle->setObjectName(QStringLiteral("Heading"));
	learn->addWidget(learnTitle);
	const QList<QPair<QString, QString>> features = {
		{ QStringLiteral("file-code"), tr("C / C++ with clangd, CMake + Ninja builds") },
		{ QStringLiteral("file-code"), tr("Python with basedpyright, run & test") },
		{ QStringLiteral("file-code"), tr("C# / .NET with csharp-ls, dotnet build/run") },
		{ QStringLiteral("file-code"), tr("Java with Eclipse JDT LS, Maven & Gradle") },
		{ QStringLiteral("file-code"), tr("Kotlin & Gradle Kotlin DSL, Gradle tasks") },
		{ QStringLiteral("font"), tr("Font viewer & tester for TTF, OTF, WOFF, WOFF2") },
		{ QStringLiteral("git"), tr("Git: stage, commit, branch, push, pull, diff") },
		{ QStringLiteral("palette"), tr("Theme Studio: colors, radius, opacity, images, icons") },
	};
	for (const auto &f : features) {
		auto *row = new QHBoxLayout;
		auto *icon = new QLabel(content);
		icon->setPixmap(RYTE_THEME.pixmap(f.first, 16, RYTE_THEME.theme().color("accent")));
		auto *text = new QLabel(f.second, content);
		row->addWidget(icon);
		row->addWidget(text, 1);
		learn->addLayout(row);
	}
	learn->addSpacing(24);
	auto *keysTitle = new QLabel(tr("Shortcuts"), content);
	keysTitle->setObjectName(QStringLiteral("Heading"));
	learn->addWidget(keysTitle);
	const QList<QPair<QString, QString>> keys = {
		{ QStringLiteral("Ctrl+Shift+P"), tr("Command palette") },
		{ QStringLiteral("Ctrl+P"), tr("Quick open file") },
		{ QStringLiteral("Ctrl+`"), tr("Toggle terminal") },
		{ QStringLiteral("F5"), tr("Run project / file") },
		{ QStringLiteral("Ctrl+Shift+B"), tr("Build") },
		{ QStringLiteral("F12"), tr("Go to definition") },
	};
	for (const auto &k : keys) {
		auto *row = new QHBoxLayout;
		auto *keyLabel = new QLabel(QKeySequence(k.first).toString(QKeySequence::NativeText), content);
		keyLabel->setMinimumWidth(130);
		keyLabel->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(RYTE_THEME.theme().color("accent").name()));
		auto *desc = new QLabel(k.second, content);
		desc->setObjectName(QStringLiteral("Muted"));
		row->addWidget(keyLabel);
		row->addWidget(desc, 1);
		learn->addLayout(row);
	}
	learn->addStretch();

	columns->addLayout(start, 1);
	columns->addLayout(learn, 1);
	root->addLayout(columns, 1);

	connect(newFile, &QPushButton::clicked, this, &WelcomePage::newFile);
	connect(openFile, &QPushButton::clicked, this, &WelcomePage::openFile);
	connect(openFolder, &QPushButton::clicked, this, &WelcomePage::openFolder);
	connect(clone, &QPushButton::clicked, this, &WelcomePage::cloneRepository);
	connect(themes, &QPushButton::clicked, this, &WelcomePage::openThemeStudio);
	connect(palette, &QPushButton::clicked, this, &WelcomePage::openCommandPalette);

	refreshRecent();
	QTimer::singleShot(0, content, [content] { Anim::fadeIn(content, Anim::ms("animation.welcome", 420)); });
}

void WelcomePage::refreshRecent()
{
	while (QLayoutItem *item = m_recent->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	const QStringList recent = QSettings().value(QStringLiteral("recentFolders")).toStringList();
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
