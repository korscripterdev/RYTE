#pragma once

#include "editor/EditorTab.h"
#include "office/common/Scriptable.h"

class DocPageEdit;
class QComboBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QTextCharFormat;
class QToolButton;
class QWidget;

// Designer Studio › documents: a word processor on a page. Opens DOCX (with formatting), DOC,
// HWP, HWPX, ODT, RTF, HTML, Markdown and text; saves DOCX, ODT, PDF, HTML, Markdown and text.
// Paragraph styles, fonts, colours, lists, tables, pictures, links, page breaks, find and replace.
class DocumentEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit DocumentEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error); // a new blank .docx

	QString scriptKind() const override { return QStringLiteral("document"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

private:
	void buildToolbar();
	void mergeFormat(const QTextCharFormat &format);
	void updateControls();
	void updateStatus();
	void insertTable();
	void insertImage();
	void insertLink();
	void tableCommand(const QString &command);
	void setList(int style); // QTextListFormat::Style, 0 = off
	void indent(int delta);
	void findNext(bool backwards);
	void replaceOne();
	void replaceAll();
	void exportAs();

	QString m_path;
	bool m_nativeSave = true;
	DocPageEdit *m_edit;
	QComboBox *m_style;
	QFontComboBox *m_font;
	QComboBox *m_size;
	QToolButton *m_bold;
	QToolButton *m_italic;
	QToolButton *m_underline;
	QToolButton *m_strike;
	QToolButton *m_color;
	QToolButton *m_highlight;
	QWidget *m_findBar;
	QLineEdit *m_find;
	QLineEdit *m_replace;
	QLabel *m_status;
	QLabel *m_notice;
	bool m_updating = false;
};
