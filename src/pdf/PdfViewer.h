#pragma once

#include "editor/EditorTab.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QPdfDocument;
class QPdfSearchModel;
class QPdfView;
class QSplitter;
class QTimer;
class QToolButton;

// PDF tab in RYTE's style: page thumbnails, page number field, zoom (fit
// width / fit page / percent, Ctrl+wheel), find in document, copying page
// text and optional dark pages for dark themes.
class PdfViewer : public EditorTab
{
	Q_OBJECT

public:
	explicit PdfViewer(const QString &filePath, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("pdf"); }
	void reload() override;

	void showFind();
	void goToPage(int page);
	// View › Zoom In / Out / Reset (Ctrl+= / Ctrl+- / Ctrl+0) while this tab is active.
	void zoomBy(qreal factor);
	void resetZoom();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	bool load();
	void applyZoomMode(const QString &mode);
	void updateZoomLabel();
	void updatePageLabel();
	void applyTheme();
	void buildThumbnails();
	void renderSomeThumbnails();
	void findNext(bool backwards);
	void updateFindLabel();
	void showContextMenu(const QPoint &pos);

	QString m_path;
	QPdfDocument *m_document;
	QPdfSearchModel *m_search;
	QPdfView *m_view;
	QSplitter *m_split;
	QListWidget *m_thumbnails;
	QTimer *m_thumbnailTimer;
	int m_nextThumbnail = 0;
	QToolButton *m_thumbButton;
	QToolButton *m_prev;
	QToolButton *m_next;
	QLineEdit *m_pageField;
	QLabel *m_pageCount;
	QToolButton *m_zoomButton;
	QLineEdit *m_find;
	QLabel *m_findCount;
	QLabel *m_error;
	int m_findIndex = -1;
	QString m_password;
};
