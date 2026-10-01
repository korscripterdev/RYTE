#pragma once

#include "editor/EditorTab.h"

#include <QUrl>

class QLineEdit;
class QProgressBar;
class QSplitter;
class QToolButton;
class QWebEngineView;
class QWebEnginePage;

namespace RyteWeb {
class WebPage;
}

// A web browser tab styled like the rest of RYTE: address/search bar (Google by
// default), back/forward/reload/home, find in page, zoom and Chromium DevTools.
class BrowserTab : public EditorTab
{
	Q_OBJECT

public:
	explicit BrowserTab(const QUrl &url = QUrl(), QWidget *parent = nullptr);

	QString title() const override;
	QString iconName() const override { return QStringLiteral("globe"); }
	void reload() override;

	QWebEnginePage *page() const;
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

	QWebEngineView *m_view;
	QWebEngineView *m_devTools = nullptr;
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
