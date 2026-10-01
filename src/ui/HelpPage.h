#pragma once

#include "editor/EditorTab.h"

#include <QList>

class QAction;
class QLineEdit;
class ReadableBrowser;
class QTreeWidgetItem;
class QTreeWidget;

// RYTE Help: the guide in resources/help/<language>.md followed by reference
// sections generated from the live command list and the settings schema, so
// they always match the program.
class HelpPage : public EditorTab
{
	Q_OBJECT

public:
	HelpPage(const QList<QAction *> &commands, QWidget *parent = nullptr);

	QString title() const override { return tr("Help"); }
	QString iconName() const override { return QStringLiteral("help"); }

	void showSection(const QString &anchor);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QString guideMarkdown() const;
	QString shortcutsMarkdown(const QList<QAction *> &commands) const;
	QString settingsMarkdown() const;
	void buildToc();
	void find(bool backwards);
	void applyStyle();

	QLineEdit *m_search;
	QTreeWidget *m_toc;
	ReadableBrowser *m_view;
	void syncTocToScroll();
	bool m_scrollingFromToc = false;
};
