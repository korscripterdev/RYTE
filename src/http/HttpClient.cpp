#include "http/HttpClient.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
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
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {

const QRegularExpression &requestLine()
{
	static const QRegularExpression re(QStringLiteral("^(GET|POST|PUT|PATCH|DELETE|HEAD|OPTIONS|TRACE|CONNECT)\\s+(\\S+)(?:\\s+HTTP/[\\d.]+)?\\s*$"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

bool isComment(const QString &line)
{
	const QString t = line.trimmed();
	return t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1String("//"));
}

QString dotenvValue(const QString &dir, const QString &name)
{
	QFile f(QDir(dir).filePath(QStringLiteral(".env")));
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
		const QString t = line.trimmed();
		if (t.startsWith(name + QLatin1Char('='))) {
			QString v = t.mid(name.size() + 1).trimmed();
			if (v.size() >= 2 && (v.startsWith(QLatin1Char('"')) || v.startsWith(QLatin1Char('\''))) && v.endsWith(v.at(0))) {
				v = v.mid(1, v.size() - 2);
			}
			return v;
		}
	}
	return QString();
}

QString substitute(QString text, const QHash<QString, QString> &variables, const QString &dir)
{
	static const QRegularExpression placeholder(QStringLiteral("\\{\\{\\s*([^}]+?)\\s*\\}\\}"));
	for (int guard = 0; guard < 10 && text.contains(QLatin1String("{{")); ++guard) {
		QString out;
		qsizetype last = 0;
		bool changed = false;
		auto it = placeholder.globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			const QString expr = m.captured(1);
			const QStringList parts = expr.split(QLatin1Char(' '), Qt::SkipEmptyParts);
			QString value;
			bool known = true;
			if (expr == QLatin1String("$timestamp")) {
				value = QString::number(QDateTime::currentSecsSinceEpoch());
			} else if (expr == QLatin1String("$isoTimestamp") || expr == QLatin1String("$datetime iso8601")) {
				value = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
			} else if (expr == QLatin1String("$uuid") || expr == QLatin1String("$guid")) {
				value = QUuid::createUuid().toString(QUuid::WithoutBraces);
			} else if (parts.value(0) == QLatin1String("$randomInt") && parts.size() >= 3) {
				const int low = parts.at(1).toInt();
				const int high = parts.at(2).toInt();
				value = QString::number(high > low ? QRandomGenerator::global()->bounded(low, high) : low);
			} else if (parts.value(0) == QLatin1String("$processEnv") && parts.size() >= 2) {
				value = qEnvironmentVariable(parts.at(1).toLocal8Bit().constData());
			} else if (parts.value(0) == QLatin1String("$dotenv") && parts.size() >= 2) {
				value = dotenvValue(dir, parts.at(1));
			} else if (variables.contains(expr)) {
				value = variables.value(expr);
			} else {
				known = false;
			}
			out += text.mid(last, m.capturedStart() - last) + (known ? value : m.captured(0));
			last = m.capturedEnd();
			changed = changed || known;
		}
		out += text.mid(last);
		text = out;
		if (!changed) {
			break;
		}
	}
	return text;
}

QString shellQuoted(const QString &text)
{
	return QLatin1Char('\'') + QString(text).replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

// Splits a shell command line into words (quotes, backslashes, line continuations).
QStringList shellWords(const QString &command)
{
	QStringList words;
	QString word;
	bool inWord = false;
	QChar quote;
	for (int i = 0; i < command.size(); ++i) {
		const QChar c = command.at(i);
		if (!quote.isNull()) {
			if (c == quote) {
				quote = QChar();
			} else if (c == QLatin1Char('\\') && quote == QLatin1Char('"') && i + 1 < command.size()) {
				word += command.at(++i);
			} else {
				word += c;
			}
			continue;
		}
		if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
			quote = c;
			inWord = true;
		} else if (c == QLatin1Char('\\') && i + 1 < command.size()) {
			const QChar next = command.at(++i);
			if (next != QLatin1Char('\n') && next != QLatin1Char('\r')) {
				word += next;
				inWord = true;
			}
		} else if (c == QLatin1Char('^') && i + 1 < command.size() && (command.at(i + 1) == QLatin1Char('\n') || command.at(i + 1) == QLatin1Char('\r'))) {
			++i; // Windows cmd line continuation
		} else if (c.isSpace()) {
			if (inWord) {
				words << word;
				word.clear();
				inWord = false;
			}
		} else {
			word += c;
			inWord = true;
		}
	}
	if (inWord) {
		words << word;
	}
	return words;
}

} // namespace

// ---------------------------------------------------------------------------
// Parsing
// ---------------------------------------------------------------------------

HttpRequest HttpRequest::at(const QString &text, int line, const QString &filePath)
{
	HttpRequest r;
	const QStringList lines = text.split(QLatin1Char('\n'));
	const QString dir = QFileInfo(filePath).absolutePath();
	int from = 0;
	int to = int(lines.size());
	for (int i = qMin(line, int(lines.size()) - 1); i >= 0; --i) {
		if (lines.at(i).trimmed().startsWith(QLatin1String("###"))) {
			from = i + 1;
			if (i == line) {
				break; // on the separator itself: the request below it
			}
			break;
		}
	}
	for (int i = qMax(from, line + 1); i < lines.size(); ++i) {
		if (lines.at(i).trimmed().startsWith(QLatin1String("###"))) {
			to = i;
			break;
		}
	}
	if (from > 0) {
		r.name = lines.at(from - 1).trimmed().mid(3).trimmed();
	}
	// File variables (@name = value), each may use the ones before it.
	QHash<QString, QString> variables;
	static const QRegularExpression variable(QStringLiteral("^\\s*@([A-Za-z_][\\w.-]*)\\s*=\\s*(.*?)\\s*$"));
	for (int i = 0; i < to; ++i) {
		const QRegularExpressionMatch m = variable.match(lines.at(i));
		if (m.hasMatch()) {
			variables.insert(m.captured(1), substitute(m.captured(2), variables, dir));
		}
	}
	static const QRegularExpression nameComment(QStringLiteral("^\\s*(?:#|//)\\s*@name\\s+(\\S+)"));
	int i = from;
	for (; i < to; ++i) {
		const QString l = lines.at(i);
		if (const QRegularExpressionMatch m = nameComment.match(l); m.hasMatch()) {
			r.name = m.captured(1);
			continue;
		}
		if (l.trimmed().isEmpty() || isComment(l) || variable.match(l).hasMatch()) {
			continue;
		}
		break;
	}
	if (i >= to) {
		r.error = QCoreApplication::translate("HttpClient", "No request here: write a line like GET https://example.com");
		return r;
	}
	r.line = i;
	const QString first = substitute(lines.at(i).trimmed(), variables, dir);
	if (const QRegularExpressionMatch m = requestLine().match(first); m.hasMatch()) {
		r.method = m.captured(1).toUpper();
		r.url = m.captured(2);
	} else if (first.startsWith(QLatin1String("http://")) || first.startsWith(QLatin1String("https://"))) {
		r.url = first.section(QLatin1Char(' '), 0, 0);
	} else {
		r.error = QCoreApplication::translate("HttpClient", "The first line of a request is METHOD URL, e.g. POST https://api.example.com/items");
		return r;
	}
	++i;
	// Query lines that continue the URL (?a=1 / &b=2), then headers until an empty line.
	for (; i < to && (lines.at(i).trimmed().startsWith(QLatin1Char('?')) || lines.at(i).trimmed().startsWith(QLatin1Char('&'))); ++i) {
		r.url += substitute(lines.at(i).trimmed(), variables, dir);
	}
	for (; i < to; ++i) {
		const QString l = lines.at(i);
		if (l.trimmed().isEmpty()) {
			++i;
			break;
		}
		if (isComment(l)) {
			continue;
		}
		const int colon = int(l.indexOf(QLatin1Char(':')));
		if (colon > 0) {
			r.headers << qMakePair(l.left(colon).trimmed(), substitute(l.mid(colon + 1).trimmed(), variables, dir));
		}
	}
	QStringList body;
	for (; i < to; ++i) {
		body << lines.at(i);
	}
	while (!body.isEmpty() && body.last().trimmed().isEmpty()) {
		body.removeLast();
	}
	// "< ./file.json" sends that file.
	if (body.size() == 1 && body.first().trimmed().startsWith(QLatin1Char('<'))) {
		QFile f(QDir(dir).filePath(body.first().trimmed().mid(1).trimmed()));
		if (f.open(QIODevice::ReadOnly)) {
			r.body = f.readAll();
		} else {
			r.error = QCoreApplication::translate("HttpClient", "Could not read the body file %1").arg(f.fileName());
		}
	} else {
		r.body = substitute(body.join(QLatin1Char('\n')), variables, dir).toUtf8();
	}
	return r;
}

QString HttpRequest::toCurl() const
{
	QStringList parts { QStringLiteral("curl") };
	if (method != QLatin1String("GET") || !body.isEmpty()) {
		parts << QStringLiteral("-X") << method;
	}
	parts << shellQuoted(url);
	for (const auto &h : headers) {
		parts << QStringLiteral("-H") << shellQuoted(h.first + QStringLiteral(": ") + h.second);
	}
	if (!body.isEmpty()) {
		parts << QStringLiteral("--data-raw") << shellQuoted(QString::fromUtf8(body));
	}
	return parts.join(QLatin1Char(' '));
}

QString HttpRequest::fromCurl(const QString &command)
{
	const QStringList words = shellWords(command);
	if (words.isEmpty() || !words.first().endsWith(QLatin1String("curl"))) {
		return QString();
	}
	QString method;
	QString url;
	QStringList headers;
	QString body;
	for (int i = 1; i < words.size(); ++i) {
		const QString w = words.at(i);
		const auto next = [&]() { return i + 1 < words.size() ? words.at(++i) : QString(); };
		if (w == QLatin1String("-X") || w == QLatin1String("--request")) {
			method = next().toUpper();
		} else if (w == QLatin1String("-H") || w == QLatin1String("--header")) {
			headers << next();
		} else if (w == QLatin1String("-d") || w == QLatin1String("--data") || w == QLatin1String("--data-raw") || w == QLatin1String("--data-binary")
			|| w == QLatin1String("--data-ascii")) {
			body += (body.isEmpty() ? QString() : QStringLiteral("&")) + next();
		} else if (w == QLatin1String("--json")) {
			body = next();
			headers << QStringLiteral("Content-Type: application/json") << QStringLiteral("Accept: application/json");
		} else if (w == QLatin1String("-u") || w == QLatin1String("--user")) {
			headers << QStringLiteral("Authorization: Basic ") + QString::fromLatin1(next().toUtf8().toBase64());
		} else if (w == QLatin1String("-A") || w == QLatin1String("--user-agent")) {
			headers << QStringLiteral("User-Agent: ") + next();
		} else if (w == QLatin1String("-b") || w == QLatin1String("--cookie")) {
			headers << QStringLiteral("Cookie: ") + next();
		} else if (w == QLatin1String("--url")) {
			url = next();
		} else if (w.startsWith(QLatin1Char('-'))) {
			// Flags that take a value, so the value isn't taken for the URL.
			static const QStringList withValue = { QStringLiteral("-o"), QStringLiteral("--output"), QStringLiteral("-m"), QStringLiteral("--max-time"),
				QStringLiteral("--connect-timeout"), QStringLiteral("-e"), QStringLiteral("--referer"), QStringLiteral("-x"), QStringLiteral("--proxy") };
			if (withValue.contains(w)) {
				next();
			}
		} else if (url.isEmpty()) {
			url = w;
		}
	}
	if (url.isEmpty()) {
		return QString();
	}
	if (method.isEmpty()) {
		method = body.isEmpty() ? QStringLiteral("GET") : QStringLiteral("POST");
	}
	QString out = method + QLatin1Char(' ') + url + QLatin1Char('\n');
	for (const QString &h : std::as_const(headers)) {
		out += h + QLatin1Char('\n');
	}
	if (!body.isEmpty()) {
		const QJsonDocument json = QJsonDocument::fromJson(body.toUtf8());
		out += QLatin1Char('\n') + (json.isNull() ? body : QString::fromUtf8(json.toJson(QJsonDocument::Indented)).trimmed()) + QLatin1Char('\n');
	}
	return out;
}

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
