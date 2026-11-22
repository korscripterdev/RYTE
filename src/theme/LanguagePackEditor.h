#pragma once

#include <QDialog>

class QLineEdit;
class QCheckBox;
class QTableWidget;

// Change any text of RYTE's interface in your language; the changes survive updates.
class LanguagePackEditor : public QDialog
{
	Q_OBJECT
public:
	explicit LanguagePackEditor(QWidget *parent = nullptr);

private:
	void filter();
	bool save();
	QString m_language;
	QLineEdit *m_search = nullptr;
	QCheckBox *m_onlyMine = nullptr;
	QTableWidget *m_table = nullptr;
};
