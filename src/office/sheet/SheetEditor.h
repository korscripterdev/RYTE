#pragma once

#include "editor/EditorTab.h"
#include "office/common/Scriptable.h"
#include "office/sheet/Workbook.h"

#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QTabBar;
class QTableView;
class QUndoStack;
class SheetModel;

// Designer Studio › sheets: a spreadsheet. XLSX (formulas, styles, widths, merges kept), XLS
// (values), CSV and TSV; formulas with about 140 Excel functions, fill, sort, filter, charts.
class SheetEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit SheetEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("layout"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error);

	QString scriptKind() const override { return QStringLiteral("sheet"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// For tests and the offscreen driver.
	const Sheets::Workbook &workbook() const { return m_wb; }
	// Formulas again (an extension function answered); not an undo step.
	void recalculateNow();

private:
	void buildToolbar();
	// One undo step: `fn` changes the workbook, then formulas are recalculated and the view refreshed.
	void edit(const QString &label, const std::function<void(Sheets::Workbook &)> &fn);
	void setInput(int row, int col, const QString &input);
	QRect selectedRange() const; // the selection's bounding box; the current cell when nothing else
	void styleSelection(const std::function<void(Sheets::Style &)> &fn);
	void refresh(bool structure);
	void applyViewState(); // widths, heights, merges, hidden rows of the current sheet
	void updateFormulaBar();
	void updateStatus();
	void commitFormulaBar();
	void copy(bool cut);
	void paste();
	void fill(bool down);
	void fillSeries();
	void autoSum(const QString &function);
	void insertRows(bool rows, bool remove);
	void sort(bool ascending);
	void filter();
	void chart();
	void findReplace();
	void setSheet(int index);
	void exportAs();

	QString m_path;
	bool m_nativeSave = true;
	bool m_modified = false;
	Sheets::Workbook m_wb;
	SheetModel *m_model;
	QTableView *m_view;
	QLineEdit *m_nameBox;
	QLineEdit *m_formula;
	QComboBox *m_numberFormat;
	QTabBar *m_tabs;
	QLabel *m_status;
	QLabel *m_notice;
	QUndoStack *m_undo;
	bool m_updating = false;
};
