#pragma once

#include "editor/EditorTab.h"
#include "translate/TranslationFiles.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;

namespace Ai { class Client; }

// Translation files side by side: a row per string, a column per language, missing ones
// marked, filled in by hand or by the AI chat's model, saved in each file's own format.
class TranslationEditor : public EditorTab
{
	Q_OBJECT

public:
	explicit TranslationEditor(const QString &root, const QString &path = QString(), QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("translate"); }
	bool isModified() const override;
	bool save() override;
	void reload() override;

private:
	void open(const QString &path);
	void fill();
	void applyFilter();
	void edited(QTableWidgetItem *item);
	void fillWithAi();
	void updateStatus();
	int fileOfColumn(int column) const;

	QString m_root;
	QString m_path;
	Translations::Set m_set;
	QTableWidget *m_table;
	QLineEdit *m_filter;
	QCheckBox *m_onlyMissing;
	QPushButton *m_ai;
	QPushButton *m_save;
	QLabel *m_status;
	Ai::Client *m_client = nullptr;
	bool m_filling = false;
};
