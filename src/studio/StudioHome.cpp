#include "studio/StudioHome.h"

#include "theme/ThemeManager.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

StudioHome::StudioHome(Kind kind, QWidget *parent)
	: EditorTab(parent)
	, m_kind(kind)
{
	setProperty("ryteStudio", kind == Dev ? QStringLiteral("dev") : QStringLiteral("designer"));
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
	auto *intro = new QLabel(kind == Dev ? tr("Build screens visually. More tools (blocks, nodes, game scenes) come in later versions.")
										 : tr("Draw and edit. More editors (painting, image, audio, video, 3D, documents) come in later versions."),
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
	if (kind == Dev) {
		link(QStringLiteral("plus"), tr("New UI Design"), QStringLiteral("Dev Studio: New UI Design"));
		link(QStringLiteral("folder-open"), tr("Open UI Design (.ryui)…"), QStringLiteral("Dev Studio: Open UI Design…"));
	} else {
		link(QStringLiteral("plus"), tr("New Pixel Art"), QStringLiteral("Designer Studio: New Pixel Art…"));
		link(QStringLiteral("image"), tr("Open Image in Pixel Studio…"), QStringLiteral("Designer Studio: Open Image in Pixel Studio…"));
	}
	layout->addStretch(1);
}

QString StudioHome::title() const
{
	return m_kind == Dev ? tr("Dev Studio") : tr("Designer Studio");
}
