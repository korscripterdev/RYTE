#pragma once

#include "editor/EditorTab.h"

class QVBoxLayout;

class WelcomePage : public EditorTab
{
	Q_OBJECT

public:
	explicit WelcomePage(QWidget *parent = nullptr);
	QString title() const override { return tr("Workspace Home"); }
	QString iconName() const override { return QStringLiteral("logo"); }
	void refreshRecent();

signals:
	void openFolder();
	void openFile();
	void newFile();
	void cloneRepository();
	void openRecent(const QString &path);
	void openThemeStudio();
	void openCommandPalette();
	void runCommand(const QString &commandId); // "Try It" on a tip
	void openWhatsNew();

private:
	void showTip(int step);
	QVBoxLayout *m_recent;
	class QLineEdit *m_recentFilter = nullptr;
	class QLabel *m_tipText = nullptr;
	class QPushButton *m_tipTry = nullptr;
	QWidget *m_tipBox = nullptr;
	int m_tip = -1;
};
