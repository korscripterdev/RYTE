#include "studio/home/StudioHome.h"

#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QScrollArea>
#include <QSettings>
#include <QToolButton>
#include <QPushButton>
#include <QVBoxLayout>

StudioHome::StudioHome(Kind kind, QWidget *parent)
	: EditorTab(parent)
	, m_kind(kind)
{
	setProperty("ryteStudio", kind == Dev ? QStringLiteral("dev") : kind == Hack ? QStringLiteral("hack") : QStringLiteral("designer"));
	if (kind == Dev) {
		buildDevHub();
		return;
	}
	if (kind == Hack) {
		buildHackHub();
		return;
	}
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(64, 48, 64, 48);
	layout->setSpacing(10);
	auto *heading = new QLabel(title(), this);
	heading->setObjectName(QStringLiteral("Heading"));
	QFont f = heading->font();
	f.setPointSizeF(f.pointSizeF() * 1.6);
	f.setBold(true);
	heading->setFont(f);
	layout->addWidget(heading);
	auto *intro = new QLabel(tr("Pixel art and painting, sound and video trimming; 3D models (.obj, .stl, .ply), CAD drawings (.dxf) and documents "
											  "(.docx, .hwp, .hwpx, .xlsx, .pptx) open for viewing and export."),
		this);
	intro->setObjectName(QStringLiteral("Muted"));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	layout->addSpacing(12);
	const auto link = [&](const QString &icon, const QString &text, const QString &command) {
		auto *b = new QPushButton(RYTE_THEME.icon(icon, RYTE_THEME.theme().color("accent")), QStringLiteral("  ") + text, this);
		b->setFlat(true);
		b->setCursor(Qt::PointingHandCursor);
		b->setStyleSheet(QStringLiteral("QPushButton { text-align: left; border: none; background: transparent; padding: 6px 4px; }"));
		connect(b, &QPushButton::clicked, this, [this, command] { emit runCommand(command); });
		layout->addWidget(b, 0, Qt::AlignLeft);
	};
	{
		link(QStringLiteral("plus"), tr("New Pixel Art"), QStringLiteral("Designer Studio: New Pixel Art…"));
		link(QStringLiteral("pen"), tr("New Vector Drawing (SVG)"), QStringLiteral("Designer Studio: New Vector Drawing"));
		link(QStringLiteral("pen"), tr("Edit SVG in Vector Editor…"), QStringLiteral("Designer Studio: Edit SVG in Vector Editor…"));
		link(QStringLiteral("image"), tr("Open Image in Pixel Studio…"), QStringLiteral("Designer Studio: Open Image in Pixel Studio…"));
		link(QStringLiteral("music"), tr("Show a Sound's Waveform…"), QStringLiteral("Designer Studio: Show Waveform"));
		link(QStringLiteral("music"), tr("Trim Sound or Video…"), QStringLiteral("Designer Studio: Trim Sound or Video…"));
	}
	layout->addStretch(1);
}

QString StudioHome::title() const
{
	return m_kind == Dev ? tr("Dev Studio") : m_kind == Hack ? tr("Hackable Studio") : tr("Designer Studio");
}

// Dev Studio's start: a project hub with big "make" tiles, recent screens, flows and scenes, and the project folder.
void StudioHome::buildDevHub()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setStyleSheet(QStringLiteral("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }"));
	outer->addWidget(scroll);
	auto *page = new QWidget(scroll);
	scroll->setWidget(page);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 44, 56, 44);
	layout->setSpacing(14);
	const auto &theme = RYTE_THEME.theme();
	const QColor accent = theme.color("accent");

	auto *badge = new QLabel(tr("DEV STUDIO"), page);
	QFont small = badge->font();
	small.setBold(true);
	small.setLetterSpacing(QFont::AbsoluteSpacing, 2);
	badge->setFont(small);
	badge->setStyleSheet(QStringLiteral("color: %1;").arg(accent.name()));
	layout->addWidget(badge);
	auto *heading = new QLabel(tr("What will you make?"), page);
	heading->setStyleSheet(QStringLiteral("font-size: 34px; font-weight: 800;")); // the theme's QLabel size beats setFont
	layout->addWidget(heading);
	auto *intro = new QLabel(tr("Screens become apps, flows become programs, scenes become games. Everything runs here and exports from here."), page);
	intro->setObjectName(QStringLiteral("Muted"));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	layout->addSpacing(10);

	// tiles: icon, title, one line, command
	const auto tileStyle = QStringLiteral("QToolButton { border: 1px solid %1; border-radius: 14px; padding: 16px; font-size: 14px; }"
										  "QToolButton:hover { border-color: %2; background: %3; }")
							   .arg(theme.color("border").name(), accent.name(), QColor(accent.red(), accent.green(), accent.blue(), 28).name(QColor::HexArgb));
	auto *tiles = new QHBoxLayout;
	tiles->setSpacing(14);
	const QList<std::tuple<QString, QString, QString, QString>> makes {
		{ QStringLiteral("layout"), tr("App Screen"), tr("Drag buttons and inputs, then run it as an app"), QStringLiteral("Dev Studio: New UI Design") },
		{ QStringLiteral("play"), tr("Flow"), tr("Draw a program as blocks; export to Python"), QStringLiteral("Dev Studio: New Flow") },
		{ QStringLiteral("diamond"), tr("2D Game"), tr("Place sprites, add behaviours, press Play"), QStringLiteral("Dev Studio: New Game Scene") },
		{ QStringLiteral("shader"), tr("Shader"), tr("Wire nodes into a live shader preview"), QStringLiteral("Dev Studio: New Shader") },
	};
	for (const auto &[icon, title, line, command] : makes) {
		auto *t = new QToolButton(page);
		t->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
		t->setIcon(RYTE_THEME.icon(icon, accent));
		t->setIconSize(QSize(34, 34));
		t->setText(title + QLatin1Char('\n') + line);
		t->setToolTip(line);
		t->setMinimumSize(200, 140);
		t->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		t->setCursor(Qt::PointingHandCursor);
		t->setStyleSheet(tileStyle);
		connect(t, &QToolButton::clicked, this, [this, c = command] { emit runCommand(c); });
		tiles->addWidget(t);
	}
	layout->addLayout(tiles);

	auto *row = new QHBoxLayout;
	const auto plain = [&](const QString &icon, const QString &text, const QString &command) {
		auto *b = new QPushButton(RYTE_THEME.icon(icon, accent), QStringLiteral(" ") + text, page);
		b->setFlat(true);
		b->setCursor(Qt::PointingHandCursor);
		connect(b, &QPushButton::clicked, this, [this, command] { emit runCommand(command); });
		row->addWidget(b);
	};
	plain(QStringLiteral("folder-open"), tr("Open Project Folder…"), QStringLiteral("Open Folder…"));
	plain(QStringLiteral("folder-open"), tr("Open UI Design (.ryui)…"), QStringLiteral("Dev Studio: Open UI Design…"));
	row->addStretch(1);
	layout->addLayout(row);
	layout->addSpacing(14);

	// recent Dev files from the shared recent list
	QStringList recent;
	for (const QString &path : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
		const QString suffix = QFileInfo(path).suffix().toLower();
		if ((suffix == QLatin1String("ryui") || suffix == QLatin1String("ryflow") || suffix == QLatin1String("ryscene")) && QFileInfo::exists(path) && recent.size() < 9) {
			recent << path;
		}
	}
	auto *recentTitle = new QLabel(tr("Recent"), page);
	recentTitle->setObjectName(QStringLiteral("Heading"));
	layout->addWidget(recentTitle);
	if (recent.isEmpty()) {
		auto *none = new QLabel(tr("Nothing yet. What you make shows up here."), page);
		none->setObjectName(QStringLiteral("Muted"));
		layout->addWidget(none);
	}
	auto *grid = new QGridLayout;
	grid->setSpacing(10);
	const QString cardStyle = QStringLiteral("QToolButton { border: 1px solid %1; border-radius: 10px; padding: 10px; text-align: left; }"
											 "QToolButton:hover { border-color: %2; }")
								  .arg(theme.color("border").name(), accent.name());
	for (int i = 0; i < recent.size(); ++i) {
		const QFileInfo fi(recent[i]);
		const QString suffix = fi.suffix().toLower();
		const QString icon = suffix == QLatin1String("ryui") ? QStringLiteral("layout") : suffix == QLatin1String("ryflow") ? QStringLiteral("play") : QStringLiteral("diamond");
		auto *card = new QToolButton(page);
		card->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		card->setIcon(RYTE_THEME.icon(icon, theme.color("icon")));
		card->setIconSize(QSize(20, 20));
		card->setText(fi.completeBaseName() + QLatin1Char('\n') + QDir(fi.absolutePath()).dirName());
		card->setToolTip(QDir::toNativeSeparators(recent[i]));
		card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		card->setMinimumHeight(56);
		card->setCursor(Qt::PointingHandCursor);
		card->setStyleSheet(cardStyle);
		connect(card, &QToolButton::clicked, this, [this, path = recent[i]] { emit openFileRequested(path); });
		grid->addWidget(card, i / 3, i % 3);
	}
	layout->addLayout(grid);
	layout->addStretch(1);
}

// Hackable Studio's start: tiles for taking a program apart and checking a project, and recent programs.
void StudioHome::buildHackHub()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setStyleSheet(QStringLiteral("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }"));
	outer->addWidget(scroll);
	auto *page = new QWidget(scroll);
	scroll->setWidget(page);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 44, 56, 44);
	layout->setSpacing(14);
	const auto &theme = RYTE_THEME.theme();
	const QColor accent = theme.color("accent");

	auto *badge = new QLabel(tr("HACKABLE STUDIO"), page);
	QFont small = badge->font();
	small.setLetterSpacing(QFont::AbsoluteSpacing, 2);
	badge->setFont(small);
	badge->setStyleSheet(QStringLiteral("color: %1; font-weight: 700;").arg(accent.name()));
	layout->addWidget(badge);
	auto *heading = new QLabel(tr("What will you take apart?"), page);
	heading->setStyleSheet(QStringLiteral("font-size: 34px; font-weight: 800;"));
	layout->addWidget(heading);
	auto *intro = new QLabel(tr("Reverse programs, edit bytes and check projects for leaked secrets and vulnerable dependencies. "
								"For software you own or are allowed to analyse."),
		page);
	intro->setObjectName(QStringLiteral("Muted"));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	layout->addSpacing(10);

	const auto tileStyle = QStringLiteral("QToolButton { border: 1px solid %1; border-radius: 14px; padding: 16px; font-size: 14px; }"
										  "QToolButton:hover { border-color: %2; background: %3; }")
							   .arg(theme.color("border").name(), accent.name(), QColor(accent.red(), accent.green(), accent.blue(), 28).name(QColor::HexArgb));
	auto *tiles = new QGridLayout;
	tiles->setSpacing(14);
	const QList<std::tuple<QString, QString, QString, QString>> makes {
		{ QStringLiteral("cpu"), tr("Reverse a Program"), tr("Disassemble, decompile and patch"), QStringLiteral("Reverse: Open for Reversing…") },
		{ QStringLiteral("decode"), tr("Hex Editor"), tr("Any file, byte by byte"), QStringLiteral("Open in Hex Editor") },
		{ QStringLiteral("shield"), tr("Scan for XSS"), tr("Reflected XSS in a URL"), QStringLiteral("Security: Scan URL for Reflected XSS") },
		{ QStringLiteral("shield"), tr("Scan for SQLi"), tr("SQL injection in a URL"), QStringLiteral("Security: Scan URL for SQL Injection") },
		{ QStringLiteral("shield"), tr("Scan Exposure"), tr("Exposed cookies, tokens, serials"), QStringLiteral("Security: Scan URL for Exposed Secrets") },
		{ QStringLiteral("shield"), tr("Scan Injection"), tr("Redirect, traversal, command injection"), QStringLiteral("Security: Scan URL for Injection Flaws") },
		{ QStringLiteral("shield"), tr("Scan Config"), tr("Headers, CORS, exposed files, TLS"), QStringLiteral("Security: Scan URL for Misconfiguration") },
		{ QStringLiteral("shield"), tr("Attack Log"), tr("Detect attacks in access logs"), QStringLiteral("Forensics: Detect Attacks in Access Log") },
		{ QStringLiteral("shield"), tr("YARA Scan"), tr("Match signature rules against files"), QStringLiteral("Forensics: Scan Files with YARA Rules") },
		{ QStringLiteral("shield"), tr("Hash Tool"), tr("Identify and crack hashes"), QStringLiteral("Forensics: Identify or Crack a Hash") },
		{ QStringLiteral("shield"), tr("JWT Inspect"), tr("Decode and audit a JWT"), QStringLiteral("Forensics: Inspect a JWT") },
		{ QStringLiteral("shield"), tr("Scan for Secrets"), tr("Keys and passwords left behind"), QStringLiteral("Security: Scan Workspace for Secrets") },
		{ QStringLiteral("shield"), tr("Check Dependencies"), tr("Known holes in your packages"), QStringLiteral("Security: Check Dependencies for Vulnerabilities") },
		{ QStringLiteral("code-js"), tr("Decompile Java"), tr(".jar or .class back to source"), QStringLiteral("Reverse: Decompile JAR or Class…") },
		{ QStringLiteral("package"), tr("Decode an APK"), tr("Unpack an Android app"), QStringLiteral("Android: Decode APK (apktool)…") },
	};
	for (int i = 0; i < makes.size(); ++i) {
		const auto &[icon, title, line, command] = makes[i];
		auto *t = new QToolButton(page);
		t->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
		t->setIcon(RYTE_THEME.icon(icon, accent));
		t->setIconSize(QSize(30, 30));
		t->setText(title + QLatin1Char('\n') + line);
		t->setToolTip(line);
		t->setMinimumSize(200, 120);
		t->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		t->setCursor(Qt::PointingHandCursor);
		t->setStyleSheet(tileStyle);
		connect(t, &QToolButton::clicked, this, [this, c = command] { emit runCommand(c); });
		tiles->addWidget(t, i / 3, i % 3);
	}
	for (int c = 0; c < 3; ++c) tiles->setColumnStretch(c, 1);
	layout->addLayout(tiles);

	// recent programs from the shared recent list
	QStringList recent;
	for (const QString &path : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
		const QString suffix = QFileInfo(path).suffix().toLower();
		const bool program = suffix == QLatin1String("exe") || suffix == QLatin1String("dll") || suffix == QLatin1String("so") || suffix == QLatin1String("dylib")
			|| suffix == QLatin1String("jar") || suffix == QLatin1String("class") || suffix == QLatin1String("apk") || suffix == QLatin1String("elf");
		if (program && QFileInfo::exists(path) && recent.size() < 6) {
			recent << path;
		}
	}
	layout->addSpacing(10);
	auto *recentTitle = new QLabel(tr("Recent"), page);
	recentTitle->setObjectName(QStringLiteral("Heading"));
	layout->addWidget(recentTitle);
	if (recent.isEmpty()) {
		auto *none = new QLabel(tr("Programs you open show up here."), page);
		none->setObjectName(QStringLiteral("Muted"));
		layout->addWidget(none);
	}
	for (const QString &path : recent) {
		auto *b = new QPushButton(RYTE_THEME.icon(QStringLiteral("cpu"), theme.color("icon")), QStringLiteral(" ") + QFileInfo(path).fileName(), page);
		b->setFlat(true);
		b->setToolTip(QDir::toNativeSeparators(path));
		b->setCursor(Qt::PointingHandCursor);
		b->setStyleSheet(QStringLiteral("QPushButton { text-align: left; padding: 4px; }"));
		connect(b, &QPushButton::clicked, this, [this, path] { emit openFileRequested(path); });
		layout->addWidget(b, 0, Qt::AlignLeft);
	}
	layout->addStretch(1);
}
