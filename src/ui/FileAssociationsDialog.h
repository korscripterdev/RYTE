#pragma once

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;

// Pick which file types open with RYTE (File › File Associations…).
class FileAssociationsDialog : public QDialog
{
	Q_OBJECT

public:
	explicit FileAssociationsDialog(QWidget *parent = nullptr);

private:
	void setChecked(const QStringList &extensions);
	QStringList checkedExtensions() const;
	void updateCount();

	QLineEdit *m_filter;
	QListWidget *m_list;
	QCheckBox *m_contextMenu;
	QLabel *m_count;
};
