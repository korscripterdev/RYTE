#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

// "New Extension…": picks a built-in template and where to create the extension.
class NewExtensionDialog : public QDialog
{
	Q_OBJECT

public:
	explicit NewExtensionDialog(QWidget *parent = nullptr);

	QString templateId() const;
	QString name() const;        // folder and manifest name (lower-case, dashes)
	QString displayName() const;
	QString publisher() const;
	QString parentFolder() const;
	bool openInNewWindow() const;

private:
	void validate();

	QListWidget *m_templates;
	QLineEdit *m_displayName;
	QLineEdit *m_name;
	QLineEdit *m_publisher;
	QLineEdit *m_folder;
	QComboBox *m_open;
	QLabel *m_preview;
	QPushButton *m_create = nullptr;
	bool m_nameEdited = false;
};
