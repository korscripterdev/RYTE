#pragma once

#include "editor/EditorTab.h"

#include <QAbstractTableModel>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QTimer>

class CodeEditorTab;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTableView;

// The rows and fields of a CSV / TSV document, with where each field sits in the text so an
// edited cell replaces only its own characters.
struct CsvData
{
	struct Field
	{
		QString text;
		int start = 0; // document positions of the field as written (quotes included)
		int end = 0;
	};
	QList<QList<Field>> rows;
	QList<int> lines; // first line of each row (rows may span lines inside quotes)
	int columns = 0;
	static CsvData parse(const QString &text, QChar delimiter, int maxRows);
	static QChar guessDelimiter(const QString &text, const QString &suffix);
	static QString quoted(const QString &value, QChar delimiter);
};

class CsvModel : public QAbstractTableModel
{
	Q_OBJECT

public:
	using QAbstractTableModel::QAbstractTableModel;
	void setData(const CsvData &data, bool header);
	const CsvData &csv() const { return m_data; }
	bool hasHeader() const { return m_header; }
	int sourceRow(int row) const { return row + (m_header ? 1 : 0); }
	int rowCount(const QModelIndex &parent = QModelIndex()) const override;
	int columnCount(const QModelIndex &parent = QModelIndex()) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
	Qt::ItemFlags flags(const QModelIndex &index) const override;
	bool setData(const QModelIndex &index, const QVariant &value, int role) override;

signals:
	void cellEdited(int sourceRow, int column, const QString &value);

private:
	CsvData m_data;
	bool m_header = true;
};

// Numbers sort as numbers; the filter matches any column or one of them.
class CsvFilterModel : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	using QSortFilterProxyModel::QSortFilterProxyModel;
	void setFilter(const QString &text, int column);

protected:
	bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
	bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
	QString m_text;
	int m_column = -1;
};

// A CSV or TSV file as a table that follows its editor: sort, filter, edit cells (the text
// changes in place, one undo step per edit), copy cells as TSV, jump to the row in the source.
class CsvTableView : public EditorTab
{
	Q_OBJECT

public:
	CsvTableView(CodeEditorTab *source, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("list-tree"); }
	CodeEditorTab *source() const { return m_source; }

signals:
	void showLineRequested(CodeEditorTab *source, int line);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void reparse();
	void applyEdit(int sourceRow, int column, const QString &value);
	void updateInfo();
	void copySelection();
	QChar delimiter() const;

	QPointer<CodeEditorTab> m_source;
	CsvModel *m_model;
	CsvFilterModel *m_proxy;
	QTableView *m_table;
	QLineEdit *m_filter;
	QComboBox *m_column;
	QComboBox *m_delimiter;
	QCheckBox *m_header;
	QLabel *m_info;
	QTimer m_timer;
	bool m_editing = false;
	bool m_truncated = false;
};
