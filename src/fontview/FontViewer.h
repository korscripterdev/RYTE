#pragma once

#include "editor/EditorTab.h"
#include "fontview/FontDecoder.h"

#include <QAbstractScrollArea>
#include <QRawFont>

class QLineEdit;
class QTextEdit;
class QSlider;
class QSpinBox;
class QLabel;
class QComboBox;
class QTabWidget;

class GlyphGrid : public QAbstractScrollArea
{
	Q_OBJECT

public:
	explicit GlyphGrid(QWidget *parent = nullptr);
	void setFont(const QRawFont &font, const QList<uint> &codepoints);
	void setFilter(const QString &filter);

signals:
	void glyphSelected(uint codepoint);

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	int columns() const;
	int indexAt(const QPoint &pos) const;
	void updateScrollBar();

	QRawFont m_font;
	QList<uint> m_all;
	QList<uint> m_visible;
	int m_cell = 72;

public:
	void setCellSize(int size) { m_cell = size; m_font.setPixelSize(m_cell * 0.46); viewport()->update(); }
	int m_selected = -1;
	int m_hover = -1;
};

class WaterfallView : public QWidget
{
	Q_OBJECT

public:
	explicit WaterfallView(QWidget *parent = nullptr);
	void setFont(const QByteArray &sfnt);
	void setText(const QString &text);

protected:
	void paintEvent(QPaintEvent *event) override;
	QSize sizeHint() const override;

private:
	QByteArray m_sfnt;
	QString m_text;
	QList<int> m_sizes { 10, 12, 14, 16, 20, 24, 32, 40, 48, 64, 80, 96, 128 };

public:
	void setSizes(const QList<int> &sizes) { m_sizes = sizes; updateGeometry(); update(); }
};

class GlyphDetail : public QWidget
{
	Q_OBJECT

public:
	explicit GlyphDetail(QWidget *parent = nullptr);
	void setGlyph(const QRawFont &font, uint codepoint);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QRawFont m_font;
	uint m_codepoint = 0;
	bool m_has = false;
};

class FontViewer : public EditorTab
{
	Q_OBJECT

public:
	explicit FontViewer(const QString &filePath, QWidget *parent = nullptr);
	~FontViewer() override;

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("font"); }
	void reload() override;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void build();
	void applySample();
	void applySize(int size);
	QString infoHtml() const;

	QString m_path;
	FontFileInfo m_info;
	qint64 m_fileSize = 0;
	int m_appFontId = -1;
	QString m_family;
	QRawFont m_raw;
	QList<uint> m_codepoints;

	QLabel *m_heading = nullptr;
	QLabel *m_meta = nullptr;
	QLineEdit *m_sample = nullptr;
	QComboBox *m_presets = nullptr;
	QSlider *m_sizeSlider = nullptr;
	QSpinBox *m_sizeSpin = nullptr;
	QTextEdit *m_tester = nullptr;
	WaterfallView *m_waterfall = nullptr;
	GlyphGrid *m_grid = nullptr;
	GlyphDetail *m_detail = nullptr;
	QLabel *m_glyphLabel = nullptr;
	QTabWidget *m_tabs = nullptr;
};
