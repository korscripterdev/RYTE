#include "http/HttpClient.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

// ---------------------------------------------------------------------------
// The response tab
// ---------------------------------------------------------------------------

HttpResponseView::HttpResponseView(QWidget *parent)
	: EditorTab(parent)
	, m_network(new QNetworkAccessManager(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	layout->setSpacing(6);
	auto *bar = new QHBoxLayout;
	m_status = new QLabel(this);
	QFont bold = m_status->font();
	bold.setBold(true);
	bold.setPixelSize(bold.pixelSize() > 0 ? bold.pixelSize() + 2 : 15);
	m_status->setFont(bold);
	m_meta = new QLabel(this);
	m_meta->setObjectName(QStringLiteral("Muted"));
	m_cancel = new QToolButton(this);
	m_cancel->setText(tr("Cancel"));
	auto *again = new QToolButton(this);
	again->setIcon(RYTE_THEME.icon(QStringLiteral("repeat")));
	again->setText(tr("Send Again"));
	again->setToolTip(again->text());
	again->setAutoRaise(true);
	auto *copy = new QToolButton(this);
	copy->setIcon(RYTE_THEME.icon(QStringLiteral("copy")));
	copy->setText(tr("Copy Body"));
	copy->setToolTip(copy->text());
	copy->setAutoRaise(true);
	auto *saveBody = new QToolButton(this);
	saveBody->setIcon(RYTE_THEME.icon(QStringLiteral("save")));
	saveBody->setText(tr("Save Body…"));
	saveBody->setToolTip(saveBody->text());
	saveBody->setAutoRaise(true);
	bar->addWidget(m_status);
	bar->addWidget(m_meta, 1);
	bar->addWidget(m_cancel);
	bar->addWidget(again);
	bar->addWidget(copy);
	bar->addWidget(saveBody);
	layout->addLayout(bar);
	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	layout->addWidget(m_tabs, 1);
	m_imageScroll = new QScrollArea(this);
	m_image = new QLabel(m_imageScroll);
	m_image->setAlignment(Qt::AlignCenter);
	m_imageScroll->setWidget(m_image);
	m_imageScroll->setWidgetResizable(true);
	m_imageScroll->hide();
	m_headers = new QTreeWidget(this);
	m_headers->hide();
	m_headers->setHeaderLabels({ tr("Header"), tr("Value") });
	m_headers->setRootIsDecorated(false);
	m_headers->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

	connect(m_cancel, &QToolButton::clicked, this, [this] {
		if (m_reply) {
			m_reply->abort();
		}
	});
	connect(again, &QToolButton::clicked, this, &HttpResponseView::sendAgainRequested);
	connect(copy, &QToolButton::clicked, this, [this] { QApplication::clipboard()->setText(QString::fromUtf8(m_bodyBytes)); });
	connect(saveBody, &QToolButton::clicked, this, [this] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Save Body"), QDir::home().filePath(QStringLiteral("response")));
		QFile f(path);
		if (!path.isEmpty() && f.open(QIODevice::WriteOnly)) {
			f.write(m_bodyBytes);
		}
	});
}

QString HttpResponseView::title() const
{
	return m_title.isEmpty() ? tr("Response") : m_title;
}

void HttpResponseView::send(const HttpRequest &request)
{
	m_request = request;
	if (m_reply) {
		m_reply->abort();
	}
	QNetworkRequest req { QUrl::fromUserInput(request.url) };
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setTransferTimeout(60000);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/%1").arg(QStringLiteral(RYTE_VERSION)));
	for (const auto &h : request.headers) {
		req.setRawHeader(h.first.toUtf8(), h.second.toUtf8());
	}
	m_status->setText(tr("Sending…"));
	m_status->setStyleSheet(QString());
	m_meta->setText(QStringLiteral("%1 %2").arg(request.method, request.url));
	m_cancel->show();
	m_title = tr("Response: %1").arg(request.name.isEmpty() ? QUrl::fromUserInput(request.url).path() : request.name);
	emit titleChanged();
	m_timer.start();
	m_reply = m_network->sendCustomRequest(req, request.method.toUtf8(), request.body);
	QNetworkReply *reply = m_reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply] { finished(reply); });
}

void HttpResponseView::finished(QNetworkReply *reply)
{
	reply->deleteLater();
	m_cancel->hide();
	const qint64 ms = m_timer.elapsed();
	const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
	m_bodyBytes = reply->readAll();
	const Theme &t = RYTE_THEME.theme();
	if (code == 0) {
		m_status->setText(tr("No response"));
		m_status->setStyleSheet(QStringLiteral("color: %1;").arg(t.color("error").name()));
		m_meta->setText(reply->errorString() + QStringLiteral("  ·  %1 ms").arg(ms));
	} else {
		m_status->setText(QStringLiteral("%1 %2").arg(code).arg(reason));
		const char *color = code < 300 ? "success" : code < 400 ? "accent" : code < 500 ? "warning" : "error";
		m_status->setStyleSheet(QStringLiteral("color: %1;").arg(t.color(QString::fromLatin1(color)).name()));
		const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
		m_meta->setText(QStringLiteral("%1 ms  ·  %2%3").arg(ms).arg(QLocale().formattedDataSize(m_bodyBytes.size()), type.isEmpty() ? QString() : QStringLiteral("  ·  ") + type));
	}
	m_title = QStringLiteral("%1 · %2").arg(code ? QString::number(code) : QStringLiteral("—"),
		m_request.name.isEmpty() ? QUrl::fromUserInput(m_request.url).path() : m_request.name);
	emit titleChanged();

	// Body: an image, pretty JSON, or the text as it came.
	const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
	while (m_tabs->count() > 0) {
		QWidget *w = m_tabs->widget(0);
		m_tabs->removeTab(0);
		if (w != m_imageScroll && w != m_headers) {
			w->deleteLater();
		}
	}
	if (type.startsWith(QLatin1String("image/"))) {
		QPixmap pixmap;
		pixmap.loadFromData(m_bodyBytes);
		m_image->setPixmap(pixmap);
		m_tabs->addTab(m_imageScroll, tr("Body"));
	} else {
		QString text = QString::fromUtf8(m_bodyBytes);
		QString language = QStringLiteral("plaintext");
		const QJsonDocument json = QJsonDocument::fromJson(m_bodyBytes);
		if (!json.isNull()) {
			text = QString::fromUtf8(json.toJson(QJsonDocument::Indented));
			language = QStringLiteral("json");
		} else if (type.contains(QLatin1String("html"))) {
			language = QStringLiteral("html");
		} else if (type.contains(QLatin1String("xml"))) {
			language = QStringLiteral("xml");
		} else if (type.contains(QLatin1String("javascript"))) {
			language = QStringLiteral("javascript");
		} else if (type.contains(QLatin1String("css"))) {
			language = QStringLiteral("css");
		}
		if (m_bodyBytes.size() > 5 * 1024 * 1024) {
			text = text.left(5 * 1024 * 1024) + QLatin1Char('\n') + tr("(the rest is not shown; use Save Body)");
		}
		m_body = new CodeEditorTab(tr("Body"), text, language);
		m_tabs->addTab(m_body, tr("Body"));
	}
	m_headers->clear();
	for (const auto &pair : reply->rawHeaderPairs()) {
		auto *item = new QTreeWidgetItem(m_headers);
		item->setText(0, QString::fromUtf8(pair.first));
		item->setText(1, QString::fromUtf8(pair.second));
	}
	m_tabs->addTab(m_headers, tr("Headers (%1)").arg(reply->rawHeaderPairs().size()));
	QString sent = QStringLiteral("%1 %2\n").arg(m_request.method, m_request.url);
	for (const auto &h : m_request.headers) {
		sent += h.first + QStringLiteral(": ") + h.second + QLatin1Char('\n');
	}
	if (!m_request.body.isEmpty()) {
		sent += QLatin1Char('\n') + QString::fromUtf8(m_request.body) + QLatin1Char('\n');
	}
	sent += QStringLiteral("\n# curl\n# ") + m_request.toCurl() + QLatin1Char('\n');
	m_sent = new CodeEditorTab(tr("Request"), sent, QStringLiteral("plaintext"));
	m_tabs->addTab(m_sent, tr("Request"));
}
