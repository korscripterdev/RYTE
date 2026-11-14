#include "SetupWindow.h"

#include "Strings.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QParallelAnimationGroup>
#include <QProcess>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#define S(text) Strings::get(text)

namespace {

constexpr int kRadius = 14;
const QColor kBackground("#0a0a0a");
const QColor kBorder("#1f1f1f");
const QColor kTrack("#1f1f1f");
const QColor kAccent("#d6d6d6");

QLabel *label(const QString &objectName, QWidget *parent)
{
	auto *l = new QLabel(parent);
	l->setObjectName(objectName);
	l->setWordWrap(true);
	return l;
}

QPushButton *button(const QString &objectName, QWidget *parent)
{
	auto *b = new QPushButton(parent);
	b->setObjectName(objectName);
	b->setCursor(Qt::PointingHandCursor);
	return b;
}

QPixmap logo(int size)
{
	static const QImage source(QStringLiteral(":/ryte.png"));
	const qreal dpr = qApp->devicePixelRatio();
	QPixmap p = QPixmap::fromImage(source.scaled(int(size * dpr), int(size * dpr), Qt::KeepAspectRatio, Qt::SmoothTransformation));
	p.setDevicePixelRatio(dpr);
	return p;
}

QString formatSize(qint64 bytes)
{
	return QLocale(Strings::language()).formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

} // namespace

// ---------------------------------------------------------------------------

SetupBar::SetupBar(QWidget *parent)
	: QWidget(parent)
{
	setFixedHeight(6);
	m_animation = new QPropertyAnimation(this, "value", this);
	m_animation->setDuration(280);
	m_animation->setEasingCurve(QEasingCurve::OutCubic);
}

void SetupBar::setValue(qreal value)
{
	m_value = value;
	update();
}

void SetupBar::animateTo(qreal value)
{
	m_animation->stop();
	m_animation->setStartValue(m_value);
	m_animation->setEndValue(value);
	m_animation->start();
}

void SetupBar::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(kTrack);
	p.drawRoundedRect(rect(), 3, 3);
	QRectF filled = rect();
	filled.setWidth(width() * qBound(0.0, m_value, 100.0) / 100.0);
	if (filled.width() > 0) {
		p.setBrush(kAccent);
		p.drawRoundedRect(filled, 3, 3);
	}
}

// ---------------------------------------------------------------------------

SetupWindow::SetupWindow(Setup *setup, const Launch &launch, QWidget *parent)
	: QWidget(parent)
	, m_setup(setup)
	, m_launch(launch)
	, m_wasInstalled(!Setup::installedLocation().isEmpty())
{
	setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
	setAttribute(Qt::WA_TranslucentBackground);
	setWindowIcon(QIcon(QStringLiteral(":/ryte.png")));
	setFixedSize(720, 470);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(1, 1, 1, 1);
	root->setSpacing(0);

	// Title bar: drag anywhere on it, close on the right.
	auto *titleBar = new QWidget(this);
	titleBar->setFixedHeight(46);
	auto *titleLayout = new QHBoxLayout(titleBar);
	titleLayout->setContentsMargins(18, 0, 10, 0);
	auto *mark = new QLabel(titleBar);
	mark->setPixmap(logo(18));
	m_caption = label(QStringLiteral("Muted"), titleBar);
	m_caption->setWordWrap(false);
	auto *close = button(QStringLiteral("Close"), titleBar);
	close->setText(QStringLiteral("✕"));
	close->setFixedSize(32, 28);
	titleLayout->addWidget(mark);
	titleLayout->addSpacing(8);
	titleLayout->addWidget(m_caption);
	titleLayout->addStretch();
	titleLayout->addWidget(close);
	root->addWidget(titleBar);
	connect(close, &QPushButton::clicked, this, &QWidget::close);

	m_pages = new QStackedWidget(this);
	m_welcome = buildWelcome();
	m_optionsPage = buildOptions();
	m_progressPage = buildProgress();
	m_donePage = buildDone();
	m_uninstallPage = buildUninstall();
	for (QWidget *page : { m_welcome, m_optionsPage, m_progressPage, m_donePage, m_uninstallPage }) {
		m_pages->addWidget(page);
	}
	root->addWidget(m_pages, 1);

	connect(m_setup, &Setup::progress, this, [this](int percent, const QString &file) {
		m_bar->animateTo(percent);
		const QString shown = file.isEmpty() ? QString() : (file.contains(QLatin1Char('/')) || file.contains(QLatin1Char('.')) ? S("Copying %1").arg(file) : file);
		m_progressFile->setText(m_progressFile->fontMetrics().elidedText(shown, Qt::ElideMiddle, m_progressFile->width()));
	});
	connect(m_setup, &Setup::finished, this, &SetupWindow::finish);

	retranslate();
	if (m_launch.mode == Mode::Uninstall) {
		m_pages->setCurrentWidget(m_uninstallPage);
		if (m_launch.silent) {
			QTimer::singleShot(0, this, &SetupWindow::startUninstall);
		}
	} else {
		m_pages->setCurrentWidget(m_welcome);
		if (m_launch.silent || m_launch.autoStart) {
			QTimer::singleShot(0, this, &SetupWindow::startInstall);
		}
	}
}

bool SetupWindow::isUpdate() const
{
	return m_wasInstalled;
}

QWidget *SetupWindow::buildWelcome()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 18, 56, 36);
	auto *bigLogo = new QLabel(page);
	bigLogo->setPixmap(logo(92));
	bigLogo->setAlignment(Qt::AlignCenter);
	m_welcomeTitle = label(QStringLiteral("Title"), page);
	m_welcomeTitle->setAlignment(Qt::AlignCenter);
	m_welcomeText = label(QStringLiteral("Muted"), page);
	m_welcomeText->setAlignment(Qt::AlignCenter);
	layout->addStretch(2);
	layout->addWidget(bigLogo);
	layout->addSpacing(18);
	layout->addWidget(m_welcomeTitle);
	layout->addSpacing(6);
	layout->addWidget(m_welcomeText);
	layout->addStretch(3);

	auto *bottom = new QHBoxLayout;
	m_languageLabel = label(QStringLiteral("Muted"), page);
	m_languageLabel->setWordWrap(false);
	m_language = new QComboBox(page);
	for (const auto &lang : Strings::languages()) {
		m_language->addItem(lang.second, lang.first);
	}
	m_language->setCurrentIndex(qMax(0, m_language->findData(Strings::language())));
	m_optionsButton = button(QString(), page);
	m_installButton = button(QStringLiteral("Primary"), page);
	m_installButton->setDefault(true);
	bottom->addWidget(m_languageLabel);
	bottom->addWidget(m_language);
	bottom->addStretch();
	bottom->addWidget(m_optionsButton);
	bottom->addWidget(m_installButton);
	layout->addLayout(bottom);

	connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
		Strings::setLanguage(m_language->currentData().toString());
		retranslate();
	});
	connect(m_optionsButton, &QPushButton::clicked, this, [this] { showPage(m_optionsPage); });
	connect(m_installButton, &QPushButton::clicked, this, &SetupWindow::startInstall);
	return page;
}

QWidget *SetupWindow::buildOptions()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 18, 56, 36);
	layout->setSpacing(10);
	m_optionsTitle = label(QStringLiteral("Heading"), page);
	m_locationLabel = label(QString(), page);
	auto *row = new QHBoxLayout;
	m_location = new QLineEdit(m_launch.options.target, page);
	m_browse = button(QString(), page);
	row->addWidget(m_location, 1);
	row->addWidget(m_browse);
	m_space = label(QStringLiteral("Muted"), page);
	m_startMenu = new QCheckBox(page);
	m_desktop = new QCheckBox(page);
	m_fileTypes = new QCheckBox(page);
	m_path = new QCheckBox(page);
	m_startMenu->setChecked(m_launch.options.startMenu);
	m_desktop->setChecked(m_launch.options.desktop);
	m_fileTypes->setChecked(m_launch.options.fileTypes);
	m_path->setChecked(m_launch.options.path);
	layout->addWidget(m_optionsTitle);
	layout->addSpacing(8);
	layout->addWidget(m_locationLabel);
	layout->addLayout(row);
	layout->addWidget(m_space);
	layout->addSpacing(10);
	for (QCheckBox *c : { m_startMenu, m_desktop, m_fileTypes, m_path }) {
		c->setCursor(Qt::PointingHandCursor);
		layout->addWidget(c);
	}
	layout->addStretch();
	auto *bottom = new QHBoxLayout;
	m_backButton = button(QString(), page);
	m_installButton2 = button(QStringLiteral("Primary"), page);
	bottom->addWidget(m_backButton);
	bottom->addStretch();
	bottom->addWidget(m_installButton2);
	layout->addLayout(bottom);

	connect(m_browse, &QPushButton::clicked, this, [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, S("Choose the install folder"), m_location->text());
		if (!dir.isEmpty()) {
			// Install into a "RYTE" folder inside the chosen one, like most installers.
			const QString chosen = QDir::toNativeSeparators(dir);
			m_location->setText(chosen.endsWith(QLatin1String("RYTE"), Qt::CaseInsensitive) ? chosen : chosen + QStringLiteral("\\RYTE"));
		}
	});
	connect(m_location, &QLineEdit::textChanged, this, &SetupWindow::updateSpace);
	connect(m_backButton, &QPushButton::clicked, this, [this] { showPage(m_welcome); });
	connect(m_installButton2, &QPushButton::clicked, this, &SetupWindow::startInstall);
	return page;
}

QWidget *SetupWindow::buildProgress()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 18, 56, 36);
	m_progressTitle = label(QStringLiteral("Title"), page);
	m_progressTitle->setAlignment(Qt::AlignCenter);
	m_bar = new SetupBar(page);
	m_progressFile = label(QStringLiteral("Muted"), page);
	m_progressFile->setWordWrap(false);
	m_progressFile->setAlignment(Qt::AlignCenter);
	m_cancelButton = button(QString(), page);
	layout->addStretch(3);
	layout->addWidget(m_progressTitle);
	layout->addSpacing(26);
	layout->addWidget(m_bar);
	layout->addSpacing(12);
	layout->addWidget(m_progressFile);
	layout->addStretch(4);
	auto *bottom = new QHBoxLayout;
	bottom->addStretch();
	bottom->addWidget(m_cancelButton);
	layout->addLayout(bottom);
	connect(m_cancelButton, &QPushButton::clicked, this, &QWidget::close);
	return page;
}

QWidget *SetupWindow::buildDone()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 18, 56, 36);
	auto *bigLogo = new QLabel(page);
	bigLogo->setPixmap(logo(76));
	bigLogo->setAlignment(Qt::AlignCenter);
	m_doneTitle = label(QStringLiteral("Title"), page);
	m_doneTitle->setAlignment(Qt::AlignCenter);
	m_doneText = label(QStringLiteral("Muted"), page);
	m_doneText->setAlignment(Qt::AlignCenter);
	m_launchCheck = new QCheckBox(page);
	m_launchCheck->setChecked(true);
	m_launchCheck->setCursor(Qt::PointingHandCursor);
	m_finishButton = button(QStringLiteral("Primary"), page);
	layout->addStretch(2);
	layout->addWidget(bigLogo);
	layout->addSpacing(16);
	layout->addWidget(m_doneTitle);
	layout->addSpacing(6);
	layout->addWidget(m_doneText);
	layout->addStretch(3);
	auto *bottom = new QHBoxLayout;
	bottom->addWidget(m_launchCheck);
	bottom->addStretch();
	bottom->addWidget(m_finishButton);
	layout->addLayout(bottom);
	connect(m_finishButton, &QPushButton::clicked, this, [this] {
		if (m_launch.mode == Mode::Install && m_launchCheck->isChecked() && m_launchCheck->isVisible()) {
			// Through Explorer, so RYTE never inherits administrator rights from setup.
			const QString exe = QDir::toNativeSeparators(QDir::fromNativeSeparators(currentOptions().target) + QStringLiteral("/RYTE.exe"));
			QProcess::startDetached(QStringLiteral("explorer.exe"), { exe });
		}
		close();
	});
	return page;
}

QWidget *SetupWindow::buildUninstall()
{
	auto *page = new QWidget(this);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(56, 18, 56, 36);
	auto *bigLogo = new QLabel(page);
	bigLogo->setPixmap(logo(76));
	bigLogo->setAlignment(Qt::AlignCenter);
	m_uninstallTitle = label(QStringLiteral("Title"), page);
	m_uninstallTitle->setAlignment(Qt::AlignCenter);
	m_uninstallText = label(QStringLiteral("Muted"), page);
	m_uninstallText->setAlignment(Qt::AlignCenter);
	m_removeData = new QCheckBox(page);
	m_removeData->setCursor(Qt::PointingHandCursor);
	layout->addStretch(2);
	layout->addWidget(bigLogo);
	layout->addSpacing(16);
	layout->addWidget(m_uninstallTitle);
	layout->addSpacing(6);
	layout->addWidget(m_uninstallText);
	layout->addSpacing(18);
	layout->addWidget(m_removeData, 0, Qt::AlignHCenter);
	layout->addStretch(3);
	auto *bottom = new QHBoxLayout;
	m_keepButton = button(QString(), page);
	m_removeButton = button(QStringLiteral("Danger"), page);
	bottom->addStretch();
	bottom->addWidget(m_keepButton);
	bottom->addWidget(m_removeButton);
	layout->addLayout(bottom);
	connect(m_keepButton, &QPushButton::clicked, this, &QWidget::close);
	connect(m_removeButton, &QPushButton::clicked, this, &SetupWindow::startUninstall);
	return page;
}

void SetupWindow::retranslate()
{
	const bool update = isUpdate();
	const QString version = Setup::version();
	m_caption->setText(m_launch.mode == Mode::Uninstall ? S("Uninstall RYTE") : S("RYTE Setup"));
	setWindowTitle(m_caption->text());
	m_welcomeTitle->setText(update ? S("Update RYTE to %1").arg(version) : S("Install RYTE %1").arg(version));
	m_welcomeText->setText(S("A fast, native code editor."));
	m_languageLabel->setText(S("Language"));
	m_optionsButton->setText(S("Options"));
	m_installButton->setText(update ? S("Update") : S("Install"));
	m_optionsTitle->setText(S("Options"));
	m_locationLabel->setText(S("Install location"));
	m_browse->setText(S("Browse…"));
	m_startMenu->setText(S("Create a Start menu shortcut"));
	m_desktop->setText(S("Create a desktop shortcut"));
	m_fileTypes->setText(S("Let File Explorer open code files with RYTE (\"Open with\" and the right-click menu)"));
	m_path->setText(S("Add the ryte command to PATH (terminal IDE; ryte --gui opens this app)"));
	m_backButton->setText(S("Back"));
	m_installButton2->setText(update ? S("Update") : S("Install"));
	m_progressTitle->setText(m_launch.mode == Mode::Uninstall ? S("Removing RYTE…") : update ? S("Updating RYTE…") : S("Installing RYTE…"));
	m_cancelButton->setText(S("Cancel"));
	m_launchCheck->setText(S("Launch RYTE"));
	m_finishButton->setText(S("Finish"));
	m_uninstallTitle->setText(S("Remove RYTE %1?").arg(Setup::installedVersion().isEmpty() ? version : Setup::installedVersion()));
	m_uninstallText->setText(S("RYTE is removed from this computer. Your projects are not touched."));
	m_removeData->setText(S("Also remove settings, themes and downloaded language servers"));
	m_keepButton->setText(S("Cancel"));
	m_removeButton->setText(S("Remove"));
	updateSpace();
}

void SetupWindow::updateSpace()
{
	if (m_launch.mode != Mode::Install) {
		return;
	}
	static const qint64 required = m_setup->requiredSpace();
	m_space->setText(S("Required: %1 · Available: %2").arg(formatSize(required), formatSize(Setup::freeSpace(m_location->text()))));
}

void SetupWindow::showPage(QWidget *page)
{
	if (m_pages->currentWidget() == page) {
		return;
	}
	m_pages->setCurrentWidget(page);
	// Fade and rise the new page into place.
	auto *effect = new QGraphicsOpacityEffect(page);
	page->setGraphicsEffect(effect);
	auto *group = new QParallelAnimationGroup(page);
	auto *fade = new QPropertyAnimation(effect, "opacity", group);
	fade->setDuration(220);
	fade->setStartValue(0.0);
	fade->setEndValue(1.0);
	auto *rise = new QPropertyAnimation(page, "pos", group);
	rise->setDuration(260);
	rise->setStartValue(page->pos() + QPoint(0, 14));
	rise->setEndValue(page->pos());
	rise->setEasingCurve(QEasingCurve::OutCubic);
	group->addAnimation(fade);
	group->addAnimation(rise);
	connect(group, &QParallelAnimationGroup::finished, page, [page] { page->setGraphicsEffect(nullptr); });
	group->start(QAbstractAnimation::DeleteWhenStopped);
}

Setup::Options SetupWindow::currentOptions() const
{
	Setup::Options o;
	o.target = m_location->text().trimmed();
	o.startMenu = m_startMenu->isChecked();
	o.desktop = m_desktop->isChecked();
	o.fileTypes = m_fileTypes->isChecked();
	o.path = m_path->isChecked();
	o.language = Strings::language() == Strings::systemLanguage() ? QString() : Strings::language();
	return o;
}

void SetupWindow::startInstall()
{
	const Setup::Options options = currentOptions();
	if (options.target.isEmpty() || QDir::isRelativePath(options.target)) {
		showPage(m_optionsPage);
		m_location->setFocus();
		return;
	}
	if (Setup::isRunning(QDir::fromNativeSeparators(options.target))) {
		notice(S("RYTE is running"), S("Close every RYTE window, then click Retry."),
			{ { S("Cancel"), [] {} }, { S("Retry"), [this] { startInstall(); } } });
		return;
	}
	if (!Setup::canWrite(options.target) && !Setup::isElevated()) {
		notice(S("Administrator permission needed"), S("Windows asks for permission to install to this folder."),
			{ { S("Cancel"), [] {} }, { S("Continue"), [this] { relaunchElevated(); } } });
		return;
	}
	if (Setup::freeSpace(options.target) < m_setup->requiredSpace()) {
		notice(S("Not enough disk space"), S("Free some space or choose another folder."), { { S("OK"), [] {} } });
		return;
	}
	m_busy = true;
	m_bar->setValue(0);
	m_progressFile->clear();
	m_cancelButton->setVisible(true);
	showPage(m_progressPage);
	m_setup->install(options);
}

void SetupWindow::startUninstall()
{
	const QString target = m_launch.options.target;
	if (Setup::isRunning(QDir::fromNativeSeparators(target))) {
		notice(S("RYTE is running"), S("Close every RYTE window, then click Retry."),
			{ { S("Cancel"), [] {} }, { S("Retry"), [this] { startUninstall(); } } });
		return;
	}
	m_busy = true;
	m_bar->setValue(0);
	m_cancelButton->setVisible(false);
	showPage(m_progressPage);
	m_setup->uninstall(target, m_removeData->isChecked());
}

void SetupWindow::relaunchElevated()
{
	const Setup::Options o = currentOptions();
	QStringList args = m_launch.forwardArgs;
	args << QStringLiteral("--elevated") << QStringLiteral("--target") << o.target << QStringLiteral("--lang") << Strings::language()
		 << QStringLiteral("--options")
		 << QStringLiteral("%1%2%3%4").arg(o.startMenu ? 's' : '-').arg(o.desktop ? 'd' : '-').arg(o.fileTypes ? 'f' : '-').arg(o.path ? 'p' : '-');
	QStringList quoted;
	for (const QString &a : args) {
		quoted << QLatin1Char('"') + a + QLatin1Char('"');
	}
	const std::wstring file = QDir::toNativeSeparators(QApplication::applicationFilePath()).toStdWString();
	const std::wstring params = quoted.join(QLatin1Char(' ')).toStdWString();
	SHELLEXECUTEINFOW info { sizeof(info) };
	info.fMask = SEE_MASK_NOCLOSEPROCESS;
	info.lpVerb = L"runas";
	info.lpFile = file.c_str();
	info.lpParameters = params.c_str();
	info.nShow = SW_SHOWNORMAL;
	if (!ShellExecuteExW(&info) || !info.hProcess) {
		return; // the user said no to the permission prompt
	}
	// The elevated copy does the work; wait for it so the setup files stay in place.
	hide();
	auto *timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, [process = info.hProcess] {
		if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
			DWORD code = 0;
			GetExitCodeProcess(process, &code);
			CloseHandle(process);
			QApplication::exit(int(code));
		}
	});
	timer->start(200);
}

void SetupWindow::finish(bool ok, const QString &error)
{
	m_busy = false;
	if (!ok) {
		if (error == QLatin1String("Cancelled")) {
			QApplication::exit(2);
			return;
		}
		notice(m_launch.mode == Mode::Uninstall ? S("Uninstall failed") : S("Installation failed"), error, { { S("Close"), [] { QApplication::exit(1); } } });
		return;
	}
	m_done = true;
	m_bar->animateTo(100);
	if (m_launch.silent) {
		QTimer::singleShot(400, qApp, [] { QApplication::exit(0); });
		return;
	}
	const bool uninstall = m_launch.mode == Mode::Uninstall;
	m_doneTitle->setText(uninstall ? S("RYTE was removed") : isUpdate() ? S("RYTE is updated") : S("RYTE is installed"));
	m_doneText->setText(uninstall ? S("Thank you for using RYTE.") : S("Open a folder or a file and start writing code."));
	m_launchCheck->setVisible(!uninstall);
	m_finishButton->setText(uninstall ? S("Close") : S("Finish"));
	QTimer::singleShot(350, this, [this] { showPage(m_donePage); });
}

void SetupWindow::notice(const QString &title, const QString &text, const QList<QPair<QString, std::function<void()>>> &buttons)
{
	delete m_overlay;
	// A dimmed layer with a card, inside the window (no system message boxes).
	m_overlay = new QWidget(this);
	m_overlay->setObjectName(QStringLiteral("Overlay"));
	m_overlay->setAttribute(Qt::WA_StyledBackground);
	m_overlay->setGeometry(rect().adjusted(1, 1, -1, -1));
	auto *outer = new QVBoxLayout(m_overlay);
	auto *card = new QWidget(m_overlay);
	card->setObjectName(QStringLiteral("Card"));
	card->setAttribute(Qt::WA_StyledBackground);
	card->setFixedWidth(440);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(26, 24, 26, 20);
	layout->setSpacing(8);
	auto *heading = label(QStringLiteral("Heading"), card);
	heading->setText(title);
	auto *body = label(QStringLiteral("Muted"), card);
	body->setText(text);
	layout->addWidget(heading);
	layout->addWidget(body);
	layout->addSpacing(14);
	auto *row = new QHBoxLayout;
	row->addStretch();
	for (int i = 0; i < buttons.size(); ++i) {
		auto *b = button(i == buttons.size() - 1 ? QStringLiteral("Primary") : QString(), card);
		b->setText(buttons[i].first);
		const auto action = buttons[i].second;
		connect(b, &QPushButton::clicked, this, [this, action] {
			m_overlay->deleteLater();
			m_overlay = nullptr;
			action();
		});
		row->addWidget(b);
	}
	layout->addLayout(row);
	outer->addStretch();
	outer->addWidget(card, 0, Qt::AlignHCenter);
	outer->addStretch();
	m_overlay->show();
	m_overlay->raise();
}

void SetupWindow::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QPainterPath path;
	path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);
	p.fillPath(path, kBackground);
	p.setPen(QPen(kBorder, 1));
	p.drawPath(path);
}

void SetupWindow::mousePressEvent(QMouseEvent *event)
{
	// The title bar area drags the frameless window.
	if (event->button() == Qt::LeftButton && event->position().y() < 46 && windowHandle()) {
		windowHandle()->startSystemMove();
	}
	QWidget::mousePressEvent(event);
}

void SetupWindow::closeEvent(QCloseEvent *event)
{
	if (m_busy) {
		event->ignore();
		if (m_launch.mode == Mode::Install) {
			notice(S("Cancel the installation?"), S("RYTE will not be installed."),
				{ { S("Continue Installing"), [] {} }, { S("Cancel Installation"), [this] { m_setup->cancel(); } } });
		}
		return;
	}
	event->accept();
	QApplication::exit(m_done || m_launch.mode == Mode::Uninstall ? 0 : 2);
}
