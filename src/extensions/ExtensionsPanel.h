#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;

// The Extensions view (Ctrl+Shift+X): the extensions you installed yourself
// (from a .rytex / .vsix file, a folder or a download link) and the ones you are
// writing, with enable / disable / uninstall. Nothing is installed or listed
// until you add an extension.
class ExtensionsPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExtensionsPanel(QWidget *parent = nullptr);

	void focusSearch();
	void setSearch(const QString &text);
	void refresh();

	static int compareVersions(const QString &a, const QString &b);

signals:
	void detailsRequested(const QString &extensionId);
	// new, installFile, installFolder, installUrl, addDevelopmentFolder, package, reload, log, openFolder,
	// package:<folder>, settings:<id>
	void actionRequested(const QString &action);
	void message(const QString &text, bool error);

private:
	void rebuild();
	void addHeader(const QString &title, int count);
	void addInstalled(const QString &id);

	QLineEdit *m_search;
	QListWidget *m_list;
	QWidget *m_empty;
	QLabel *m_status;
};
