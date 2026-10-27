#pragma once

#include <QIcon>
#include <QListWidget>
#include <QPointer>

class EditorTab;

// OPEN EDITORS section of the explorer: every open tab (by editor group), with
// unsaved markers; click to switch, the × or middle click to close.
class OpenEditorsView : public QListWidget
{
	Q_OBJECT

public:
	struct Item
	{
		EditorTab *tab = nullptr;
		QString title;
		QString detail; // folder of the file, muted
		QString icon;
		QIcon themedIcon; // from a file icon theme; wins over icon when set
		bool modified = false;
		bool active = false;
		int group = 0;
	};

	explicit OpenEditorsView(QWidget *parent = nullptr);
	void setItems(const QList<Item> &items, int groupCount);

signals:
	void activateRequested(EditorTab *tab);
	void closeRequested(EditorTab *tab);
	void closeOthersRequested(EditorTab *tab);
	void closeAllRequested();
	void saveRequested(EditorTab *tab);

protected:
	void mouseReleaseEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	EditorTab *tabAt(const QPoint &pos) const;
};
