#pragma once

#include "editor/EditorTab.h"

class QVBoxLayout;

class WelcomePage : public EditorTab
{
	Q_OBJECT

public:
	explicit WelcomePage(QWidget *parent = nullptr);
	QString title() const override { return tr("Welcome"); }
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

private:
	QVBoxLayout *m_recent;
};
