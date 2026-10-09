#pragma once

#include "editor/EditorTab.h"
#include "http/HttpRequest.h"

#include <QElapsedTimer>
#include <QList>
#include <QPair>
#include <QPointer>

class CodeEditorTab;
class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QTabWidget;
class QTreeWidget;
class QToolButton;

// The answer to a request: status, time and size, the body (pretty-printed JSON, images shown),
// headers and what was sent. Send Again repeats the request.
class HttpResponseView : public EditorTab
{
	Q_OBJECT

public:
	explicit HttpResponseView(QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("globe"); }
	void send(const HttpRequest &request);

signals:
	void sendAgainRequested();

private:
	void finished(QNetworkReply *reply);

	QNetworkAccessManager *m_network;
	HttpRequest m_request;
	QPointer<QNetworkReply> m_reply;
	QElapsedTimer m_timer;
	QLabel *m_status;
	QLabel *m_meta;
	QToolButton *m_cancel;
	QTabWidget *m_tabs;
	CodeEditorTab *m_body = nullptr;
	QLabel *m_image;
	class QScrollArea *m_imageScroll;
	QTreeWidget *m_headers;
	CodeEditorTab *m_sent = nullptr;
	QByteArray m_bodyBytes;
	QString m_title;
};
