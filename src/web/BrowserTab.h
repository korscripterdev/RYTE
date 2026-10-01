#pragma once

#include "editor/EditorTab.h"

#include <QUrl>

class NativeWebView;
class QLineEdit;
class QProgressBar;
class QSplitter;
class QToolButton;

// A web browser tab styled like the rest of RYTE: address/search bar (Google by
// default), back/forward/reload/home, find in page, zoom and developer tools.
// The page itself is the system's web view (see NativeWebView).
class BrowserTab : public EditorTab
{
	Q_OBJECT

public:
	explicit BrowserTab(const QUrl &url = QUrl(), QWidget *parent = nullptr);

	QString title() const override;
	QString iconName() const override { return QStringLiteral("globe"); }
	void reload() override;

	void load(const QUrl &url);
	void showStartPage();
	void focusAddressBar();
	void showFind();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void navigateFromAddressBar();
	void toggleDevTools(bool on);
	void updateButtons();
	void findInPage(bool backwards);
	bool isStartPage(const QUrl &url) const;

	NativeWebView *m_view;
	QWidget *m_devTools = nullptr;
	QSplitter *m_split;
	QLineEdit *m_address;
	QLineEdit *m_find;
	QProgressBar *m_progress;
	QToolButton *m_back;
	QToolButton *m_forward;
	QToolButton *m_reload;
	QToolButton *m_devButton;
	bool m_loading = false;
	bool m_onStartPage = false;
};
