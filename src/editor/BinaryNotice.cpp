#include "editor/BinaryNotice.h"

#include "theme/ThemeManager.h"
#include "ui/FileActions.h"

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

BinaryNotice::BinaryNotice(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	auto *layout = new QVBoxLayout(this);
	layout->addStretch();
	auto *icon = new QLabel(this);
	icon->setAlignment(Qt::AlignCenter);
	icon->setPixmap(RYTE_THEME.pixmap(QStringLiteral("file"), 56, RYTE_THEME.theme().color("textMuted")));
	auto *message = new QLabel(tr("This file is not displayed in the text editor because it is either binary or uses an unsupported text encoding."), this);
	message->setWordWrap(true);
	message->setAlignment(Qt::AlignCenter);
	message->setFixedWidth(560);
	message->setMinimumHeight(message->heightForWidth(560));
	auto *details = new QLabel(QStringLiteral("%1  ·  %2").arg(QFileInfo(m_path).fileName(), QLocale().formattedDataSize(QFileInfo(m_path).size())), this);
	details->setObjectName(QStringLiteral("Muted"));
	details->setAlignment(Qt::AlignCenter);
	auto *hex = new QPushButton(tr("Open in Hex Editor"), this);
	hex->setObjectName(QStringLiteral("Primary"));
	hex->setCursor(Qt::PointingHandCursor);
	auto *open = new QPushButton(tr("Open Anyway"), this);
	open->setCursor(Qt::PointingHandCursor);

	layout->addWidget(icon);
	layout->addSpacing(8);
	layout->addWidget(message, 0, Qt::AlignHCenter);
	layout->addWidget(details);
	layout->addSpacing(12);
	auto *buttons = new QHBoxLayout;
	buttons->addStretch();
	buttons->addWidget(hex);
	buttons->addWidget(open);
	buttons->addStretch();
	layout->addLayout(buttons);
	layout->addStretch();
	connect(open, &QPushButton::clicked, this, [this] { emit openAnywayRequested(m_path); });
	connect(hex, &QPushButton::clicked, this, [this] { emit openHexRequested(m_path); });
}

QString BinaryNotice::title() const
{
	return QFileInfo(m_path).fileName();
}

void BinaryNotice::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	menu.addAction(tr("Open in Hex Editor"), this, [this] { emit openHexRequested(m_path); });
	menu.addAction(tr("Open Anyway"), this, [this] { emit openAnywayRequested(m_path); });
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(event->globalPos());
}
