#pragma once

#include "editor/EditorTab.h"

#include <QAbstractScrollArea>
#include <QByteArray>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTreeWidget;

// The bytes of a file: offset, hex and text columns. Typing hex digits (or characters in the
// text column) overwrites bytes; changed bytes are colored until saved.
class HexView : public QAbstractScrollArea
{
	Q_OBJECT

public:
	explicit HexView(QWidget *parent = nullptr);
	void setBytes(const QByteArray &bytes);
	const QByteArray &bytes() const { return m_bytes; }
	void setBytesPerRow(int count);
	qint64 cursor() const { return m_cursor; }
	void setCursor(qint64 offset, bool select = false);
	qint64 selectionStart() const { return qMin(m_anchor, m_cursor); }
	qint64 selectionEnd() const { return qMax(m_anchor, m_cursor) + 1; } // past the last byte
	QByteArray selectedBytes() const;
	bool isModified() const { return !m_undo.isEmpty() || m_savedChanges; }
	void markSaved();
	void undo();
	void redo();
	void writeBytes(qint64 offset, const QByteArray &bytes); // overwrite, one undo step
	void setReadOnly(bool on) { m_readOnly = on; }

signals:
	void cursorMoved();
	void edited();

protected:
	void paintEvent(QPaintEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;
	bool focusNextPrevChild(bool) override { return false; } // Tab switches hex / text

private:
	struct Change
	{
		qint64 offset;
		QByteArray before;
		QByteArray after;
	};
	qint64 offsetAt(const QPoint &pos, bool *textColumn) const;
	void updateScrollBars();
	void ensureVisible();
	int rowHeight() const;
	qreal charWidth() const;
	qreal hexLeft() const;
	qreal textLeft() const;

	QByteArray m_bytes;
	QByteArray m_saved;
	int m_perRow = 16;
	qint64 m_cursor = 0;
	qint64 m_anchor = 0;
	bool m_lowNibble = false;  // the next hex digit goes to the low half of the byte
	bool m_textColumn = false; // typing goes to the text column
	bool m_readOnly = false;
	bool m_savedChanges = false;
	QList<Change> m_undo;
	QList<Change> m_redo;
};

// A file opened as bytes: go to an offset, find hex or text, read the bytes at the cursor as
// numbers (little or big endian) and characters, save.
class HexEditor : public EditorTab
{
	Q_OBJECT

public:
	explicit HexEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file-code"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	void showFind();
	void goToOffset();
	void jumpTo(qint64 offset) { m_view->setCursor(offset); }

private:
	void updateInspector();
	void find(bool backwards);

	QString m_path;
	HexView *m_view;
	QTreeWidget *m_inspector;
	QLineEdit *m_find;
	QComboBox *m_findMode;
	QComboBox *m_width;
	QCheckBox *m_bigEndian;
	QLabel *m_status;
	bool m_wasModified = false;
};
