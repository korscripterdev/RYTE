#pragma once

#include "editor/EditorTab.h"
#include "reverse/BinaryFile.h"

class QLabel;
class QTabWidget;
class QTreeWidget;

// What an executable or library is made of: headers, sections with entropy, symbols, imports,
// exports, linked libraries and strings. Double-click a row to see its bytes in the hex editor.
class BinaryView : public EditorTab
{
	Q_OBJECT

public:
	explicit BinaryView(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file-code"); }
	void reload() override;

signals:
	void openHexRequested(const QString &path, qint64 offset);
	void reverseRequested(const QString &path);

private:
	QTreeWidget *addTable(const QString &title, const QStringList &columns);
	void fill();

	QString m_path;
	BinaryFile::Info m_info;
	QLabel *m_summary;
	QTabWidget *m_tabs;
	QTreeWidget *m_sections;
	QTreeWidget *m_symbols;
	QTreeWidget *m_imports;
	QTreeWidget *m_exports;
	QTreeWidget *m_libraries;
	QTreeWidget *m_strings;
};
