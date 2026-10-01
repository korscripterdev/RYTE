#include "ui/WelcomePage.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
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
	auto *newFile = linkButton(QStringLiteral("file"), tr("New File…"), content);
	auto *openFile = linkButton(QStringLiteral("file-code"), tr("Open File…"), content);
	auto *openFolder = linkButton(QStringLiteral("folder-open"), tr("Open Folder…"), content);
	for (QPushButton *b : { newFile, openFile, openFolder }) {
		root->addWidget(b, 0, Qt::AlignLeft);
	}
	root->addSpacing(24);
	auto *recentTitle = new QLabel(tr("Recent"), content);
	recentTitle->setObjectName(QStringLiteral("Heading"));
	root->addWidget(recentTitle);
	m_recent = new QVBoxLayout;
	root->addLayout(m_recent);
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
