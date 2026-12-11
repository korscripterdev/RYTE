#include "studio/home/StudioHome.h"

#include "theme/ThemeManager.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

StudioHome::StudioHome(QWidget *parent)
	: EditorTab(parent)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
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
	link(QStringLiteral("plus"), tr("New Pixel Art"), QStringLiteral("Designer Studio: New Pixel Art…"));
	link(QStringLiteral("pen"), tr("New Vector Drawing (SVG)"), QStringLiteral("Designer Studio: New Vector Drawing"));
	link(QStringLiteral("pen"), tr("Edit SVG in Vector Editor…"), QStringLiteral("Designer Studio: Edit SVG in Vector Editor…"));
	link(QStringLiteral("image"), tr("Open Image in Pixel Studio…"), QStringLiteral("Designer Studio: Open Image in Pixel Studio…"));
	link(QStringLiteral("music"), tr("Show a Sound's Waveform…"), QStringLiteral("Designer Studio: Show Waveform"));
	link(QStringLiteral("music"), tr("Trim Sound or Video…"), QStringLiteral("Designer Studio: Trim Sound or Video…"));
	layout->addStretch(1);
}

QString StudioHome::title() const
{
	return tr("Designer Studio");
}
