#include "editor/OpenAsNotice.h"

#include "theme/ThemeManager.h"
#include "ui/FileActions.h"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

OpenAsNotice::OpenAsNotice(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	auto *layout = new QVBoxLayout(this);
	layout->addStretch();
	auto *icon = new QLabel(this);
	icon->setAlignment(Qt::AlignCenter);
	icon->setPixmap(RYTE_THEME.pixmap(QStringLiteral("image"), 56, RYTE_THEME.theme().color("textMuted")));
	auto *message = new QLabel(tr("This file is both an image and code. How do you want to open it?"), this);
	message->setWordWrap(true);
	message->setAlignment(Qt::AlignCenter);
	message->setFixedWidth(560);
	message->setMinimumHeight(message->heightForWidth(560));
	auto *details = new QLabel(QStringLiteral("%1  ·  %2").arg(QFileInfo(m_path).fileName(), QLocale().formattedDataSize(QFileInfo(m_path).size())), this);
	details->setObjectName(QStringLiteral("Muted"));
	details->setAlignment(Qt::AlignCenter);

	auto *image = new QPushButton(tr("Open as Image"), this);
	image->setObjectName(QStringLiteral("Primary"));
	image->setCursor(Qt::PointingHandCursor);
	auto *code = new QPushButton(tr("Open as Code"), this);
	code->setCursor(Qt::PointingHandCursor);
	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(10);
	buttons->addStretch();
	buttons->addWidget(image);
	buttons->addWidget(code);
	buttons->addStretch();
	m_remember = new QCheckBox(tr("Remember my choice"), this);

	layout->addWidget(icon);
	layout->addSpacing(8);
	layout->addWidget(message, 0, Qt::AlignHCenter);
	layout->addWidget(details);
	layout->addSpacing(12);
	layout->addLayout(buttons);
	layout->addSpacing(6);
	layout->addWidget(m_remember, 0, Qt::AlignHCenter);
	layout->addStretch();
	connect(image, &QPushButton::clicked, this, [this] { emit openAsImageRequested(m_path); });
	connect(code, &QPushButton::clicked, this, [this] { emit openAsCodeRequested(m_path); });
}

QString OpenAsNotice::title() const
{
	return QFileInfo(m_path).fileName();
}

bool OpenAsNotice::rememberChoice() const
{
	return m_remember->isChecked();
}

void OpenAsNotice::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	menu.addAction(tr("Open as Image"), this, [this] { emit openAsImageRequested(m_path); });
	menu.addAction(tr("Open as Code"), this, [this] { emit openAsCodeRequested(m_path); });
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(event->globalPos());
}
