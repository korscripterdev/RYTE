#pragma once

#include "editor/EditorTab.h"
#include "http/ApiSpec.h"

#include <QElapsedTimer>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTcpServer;
class QTreeWidget;
class QWebSocket;

// API workbench: open an OpenAPI / Swagger file, a GraphQL endpoint (read by introspection) or
// a gRPC server (through grpcurl), pick an operation to get a filled-in request, send it, and
// serve the OpenAPI examples from a local mock server; or talk to a WebSocket server.
class ApiView : public EditorTab
{
	Q_OBJECT

public:
	explicit ApiView(const QString &root, const QString &specFile = QString(), QWidget *parent = nullptr);
	~ApiView() override;
	QString title() const override { return tr("API Workbench"); }
	QString iconName() const override { return QStringLiteral("api"); }

private:
	enum Kind { OpenApi, GraphQl, Grpc, WebSocket };
	Kind kind() const;
	void kindChanged();
	void load();
	void loadOpenApi();
	void loadGraphQl();
	void loadGrpc();
	void showOperations();
	void pick();
	void send();
	void sendGrpc();
	void showAnswer(int status, const QByteArray &body, qint64 ms, const QString &error);
	void toggleMock();
	void serveMock();
	QStringList grpcBase() const;
	void connectSocket(); // WebSocket: connect or disconnect m_source
	void socketLog(const QString &line);

	QString m_root;
	ApiSpec::Spec m_spec;
	QComboBox *m_kind;
	QLineEdit *m_source;
	QPushButton *m_browse;
	QPushButton *m_loadButton;
	QCheckBox *m_plaintext;
	QTreeWidget *m_operations;
	QComboBox *m_method;
	QLineEdit *m_url;
	QPlainTextEdit *m_headers;
	QPlainTextEdit *m_body;
	QLabel *m_status;
	QPlainTextEdit *m_answer;
	QSpinBox *m_port;
	QPushButton *m_mockButton;
	QLabel *m_mockStatus;
	QNetworkAccessManager *m_network;
	QPointer<QNetworkReply> m_reply;
	QElapsedTimer m_timer;
	QTcpServer *m_mock = nullptr;
	QWebSocket *m_socket = nullptr;
};
