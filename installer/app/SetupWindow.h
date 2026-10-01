#pragma once

#include "Setup.h"

#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPropertyAnimation;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

// Thin rounded progress bar whose value glides to new values.
class SetupBar : public QWidget
{
	Q_OBJECT
	Q_PROPERTY(qreal value READ value WRITE setValue)

public:
	explicit SetupBar(QWidget *parent = nullptr);
	qreal value() const { return m_value; }
	void setValue(qreal value);
	void animateTo(qreal value);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	qreal m_value = 0;
	QPropertyAnimation *m_animation;
};

// RYTE Setup's window: frameless and dark like RYTE, in four steps
// (welcome, options, progress, done) or the uninstall flow.
class SetupWindow : public QWidget
{
	Q_OBJECT

public:
	enum class Mode { Install, Uninstall };

	struct Launch
	{
		Mode mode = Mode::Install;
		bool silent = false;    // no questions, close when done
		bool autoStart = false; // relaunched with administrator rights: install right away
		Setup::Options options;
		QStringList forwardArgs; // setup arguments for an elevated relaunch
		bool fromTemp = false;   // uninstaller copy running from %TEMP%
	};

	SetupWindow(Setup *setup, const Launch &launch, QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void closeEvent(QCloseEvent *event) override;

private:
	QWidget *buildWelcome();
	QWidget *buildOptions();
	QWidget *buildProgress();
	QWidget *buildDone();
	QWidget *buildUninstall();
	void retranslate();
	void showPage(QWidget *page);
	void updateSpace();
	void startInstall();
	void startUninstall();
	void relaunchElevated();
	void finish(bool ok, const QString &error);
	void notice(const QString &title, const QString &text, const QList<QPair<QString, std::function<void()>>> &buttons);
	Setup::Options currentOptions() const;
	bool isUpdate() const;

	Setup *m_setup;
	Launch m_launch;
	bool m_wasInstalled; // updating an existing install
	bool m_busy = false;
	bool m_done = false;

	QStackedWidget *m_pages;
	QWidget *m_welcome;
	QWidget *m_optionsPage;
	QWidget *m_progressPage;
	QWidget *m_donePage;
	QWidget *m_uninstallPage;
	QWidget *m_overlay = nullptr;

	QLabel *m_caption;
	QLabel *m_welcomeTitle;
	QLabel *m_welcomeText;
	QLabel *m_languageLabel;
	QComboBox *m_language;
	QPushButton *m_optionsButton;
	QPushButton *m_installButton;

	QLabel *m_optionsTitle;
	QLabel *m_locationLabel;
	QLineEdit *m_location;
	QPushButton *m_browse;
	QLabel *m_space;
	QCheckBox *m_startMenu;
	QCheckBox *m_desktop;
	QCheckBox *m_fileTypes;
	QCheckBox *m_path;
	QPushButton *m_backButton;
	QPushButton *m_installButton2;

	QLabel *m_progressTitle;
	QLabel *m_progressFile;
	SetupBar *m_bar;
	QPushButton *m_cancelButton;

	QLabel *m_doneTitle;
	QLabel *m_doneText;
	QCheckBox *m_launchCheck;
	QPushButton *m_finishButton;

	QLabel *m_uninstallTitle;
	QLabel *m_uninstallText;
	QCheckBox *m_removeData;
	QPushButton *m_keepButton;
	QPushButton *m_removeButton;
};
