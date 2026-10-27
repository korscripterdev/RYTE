#pragma once

#include "editor/EditorTab.h"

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

// One request of a .http / .rest file (the format of VS Code's REST Client): blocks separated
// by "###", "@name = value" variables used as {{name}}, then "METHOD URL", header lines, an
// empty line and the body.
struct HttpRequest
{
	QString name;   // "### name" or "# @name name"
	QString method = QStringLiteral("GET");
	QString url;
	QList<QPair<QString, QString>> headers;
	QByteArray body;
	int line = 0;   // where the request line is
	QString error;  // why the block could not be read
	// The request around a line of the file's text; variables and {{$timestamp}}, {{$uuid}},
	// {{$randomInt a b}}, {{$processEnv NAME}}, {{$dotenv NAME}} are filled in.
	static HttpRequest at(const QString &text, int line, const QString &filePath);
	QString toCurl() const;
	static QString fromCurl(const QString &command); // a curl command line as a .http request
};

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
