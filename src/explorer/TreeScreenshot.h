#pragma once

#include <QDialog>
#include <QTimer>

class QCheckBox;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

// A picture of a folder tree for docs and posts. The left tree picks what goes in: uncheck to
// leave an entry out, expand or collapse folders; the right side shows the image as it will be
// saved. Starts from the explorer's rules: folders in explorer.expandAllExclude collapsed,
// entries marked for screenshot mode left out.
class TreeScreenshot : public QDialog
{
	Q_OBJECT

public:
	explicit TreeScreenshot(const QString &folder, QWidget *parent = nullptr);
	static void open(const QString &folder, QWidget *parent); // non-modal, deletes itself on close
	QImage image() const;

private:
	void fill(QTreeWidgetItem *parent, const QString &dir, int depth);
	void updatePreview();
	void setAllExpanded(bool expanded);

	QString m_folder;
	QTreeWidget *m_pick;
	QLabel *m_preview;
	QCheckBox *m_showRoot;
	QTimer m_timer;
	int m_count = 0;
};
