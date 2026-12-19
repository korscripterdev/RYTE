#include "websec/WebSecView.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

WebSecView::WebSecView(int mode, const QString &url, QWidget *parent)
	: EditorTab(parent)
	, m_xss(new Xss::Scanner(this))
	, m_sql(new Sql::Scanner(this))
	, m_expose(new Expose::Scanner(this))
	, m_inject(new Inject::Scanner(this))
	, m_misconfig(new Misconfig::Scanner(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 16, 16, 12);
	layout->setSpacing(8);

	auto *heading = new QLabel(tr("Web Security Scanner"), this);
	heading->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 700;"));
	layout->addWidget(heading);
	auto *note = new QLabel(tr("Injects probes into each query parameter to find reflected XSS and SQL "
							   "injection. Only test targets you own or are allowed to analyse."),
		this);
	note->setObjectName(QStringLiteral("Muted"));
	note->setWordWrap(true);
	layout->addWidget(note);

	auto *row = new QHBoxLayout;
	m_mode = new QComboBox(this);
	m_mode->addItem(tr("Reflected XSS"));
	m_mode->addItem(tr("SQL Injection"));
	m_mode->addItem(tr("Secret Exposure"));
	m_mode->addItem(tr("Injection (redirect / LFI / cmd)"));
	m_mode->addItem(tr("Misconfiguration"));
	row->addWidget(m_mode);
	m_url = new QLineEdit(url, this);
	m_url->setPlaceholderText(QStringLiteral("https://example.com/search?q=test"));
	row->addWidget(m_url, 1);
	m_scan = new QPushButton(tr("Scan"), this);
	m_scan->setDefault(true);
	row->addWidget(m_scan);
	layout->addLayout(row);
	setMode(mode);

	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_status);

	m_results = new QTreeWidget(this);
	m_results->setColumnCount(3);
	m_results->setHeaderLabels({ tr("Parameter"), tr("Result"), tr("Payload") });
	m_results->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	m_results->setRootIsDecorated(false);
	layout->addWidget(m_results, 1);

	connect(m_scan, &QPushButton::clicked, this, &WebSecView::startOrStop);
	connect(m_url, &QLineEdit::returnPressed, this, &WebSecView::startOrStop);

	const QColor vulnColor(QStringLiteral("#e05555"));
	const QColor warnColor(QStringLiteral("#c8a24a"));

	connect(m_xss, &Xss::Scanner::finding, this, [this, vulnColor, warnColor](const Xss::Finding &f) {
		const bool vuln = f.verdict == Xss::Verdict::Vulnerable;
		auto *item = new QTreeWidgetItem(m_results,
			{ f.param, vuln ? tr("Vulnerable (unescaped)") : tr("Reflected (escaped)"), f.payload });
		item->setForeground(1, vuln ? vulnColor : warnColor);
	});
	connect(m_sql, &Sql::Scanner::finding, this, [this, vulnColor](const Sql::Finding &f) {
		auto *item = new QTreeWidgetItem(m_results,
			{ f.param, f.verdict == Sql::Verdict::ErrorBased ? tr("SQL injection (error-based)")
														     : tr("SQL injection (blind/boolean)"),
				f.payload });
		item->setForeground(1, vulnColor);
	});
	connect(m_expose, &Expose::Scanner::finding, this, [this, vulnColor, warnColor](const Expose::Finding &f) {
		QString label;
		bool high = false;
		switch (f.kind) {
		case Expose::Kind::CookieNoHttpOnly: label = tr("Cookie missing HttpOnly"); high = true; break;
		case Expose::Kind::CookieNoSecure: label = tr("Cookie missing Secure"); break;
		case Expose::Kind::CookieNoSameSite: label = tr("Cookie missing SameSite"); break;
		case Expose::Kind::ExposedSecret: label = tr("Exposed secret / token"); high = true; break;
		case Expose::Kind::ExposedSerial: label = tr("Exposed serial / licence key"); high = true; break;
		case Expose::Kind::SecretInUrl: label = tr("Token in URL"); high = true; break;
		}
		auto *item = new QTreeWidgetItem(m_results, { f.subject, label, QString() });
		item->setForeground(1, high ? vulnColor : warnColor);
	});
	connect(m_inject, &Inject::Scanner::finding, this, [this, vulnColor](const Inject::Finding &f) {
		QString label;
		switch (f.kind) {
		case Inject::Kind::OpenRedirect: label = tr("Open redirect"); break;
		case Inject::Kind::PathTraversal: label = tr("Path traversal (LFI)"); break;
		case Inject::Kind::CommandInjection: label = tr("Command injection"); break;
		}
		auto *item = new QTreeWidgetItem(m_results, { f.param, label, f.payload });
		item->setForeground(1, vulnColor);
	});
	connect(m_misconfig, &Misconfig::Scanner::finding, this, [this, vulnColor, warnColor](const Misconfig::Finding &f) {
		QString label;
		bool high = true;
		switch (f.kind) {
		case Misconfig::Kind::MissingHeader: label = tr("Missing security header"); high = false; break;
		case Misconfig::Kind::CorsReflectsOrigin: label = tr("CORS reflects any origin"); break;
		case Misconfig::Kind::CorsWildcardCreds: label = tr("CORS wildcard with credentials"); break;
		case Misconfig::Kind::SensitiveFile: label = tr("Exposed sensitive file"); break;
		case Misconfig::Kind::CertExpired: label = tr("TLS certificate expired"); break;
		case Misconfig::Kind::CertExpiringSoon: label = tr("TLS certificate expiring soon (days)"); break;
		}
		auto *item = new QTreeWidgetItem(m_results, { f.subject, label, QString() });
		item->setForeground(1, high ? vulnColor : warnColor);
	});

	auto onProgress = [this](int done, int total) { m_status->setText(tr("Scanning… %1 / %2").arg(done).arg(total)); };
	connect(m_xss, &Xss::Scanner::progress, this, onProgress);
	connect(m_sql, &Sql::Scanner::progress, this, onProgress);
	connect(m_expose, &Expose::Scanner::progress, this, onProgress);
	connect(m_inject, &Inject::Scanner::progress, this, onProgress);
	connect(m_misconfig, &Misconfig::Scanner::progress, this, onProgress);

	auto onFinished = [this](int vulnerable) {
		m_scan->setText(tr("Scan"));
		m_status->setText(vulnerable > 0
				? tr("Done — %n issue(s) found.", nullptr, vulnerable)
				: tr("Done — nothing found."));
	};
	connect(m_xss, &Xss::Scanner::finished, this, onFinished);
	connect(m_sql, &Sql::Scanner::finished, this, onFinished);
	connect(m_expose, &Expose::Scanner::finished, this, onFinished);
	connect(m_inject, &Inject::Scanner::finished, this, onFinished);
	connect(m_misconfig, &Misconfig::Scanner::finished, this, onFinished);

	auto onFailed = [this](const QString &why) {
		m_scan->setText(tr("Scan"));
		m_status->setText(why);
	};
	connect(m_xss, &Xss::Scanner::failed, this, onFailed);
	connect(m_sql, &Sql::Scanner::failed, this, onFailed);
	connect(m_expose, &Expose::Scanner::failed, this, onFailed);
	connect(m_inject, &Inject::Scanner::failed, this, onFailed);
	connect(m_misconfig, &Misconfig::Scanner::failed, this, onFailed);
}

void WebSecView::setMode(int mode)
{
	m_mode->setCurrentIndex(mode >= Xss && mode <= Misconfig ? mode : Xss);
}

bool WebSecView::scanning() const
{
	return m_xss->running() || m_sql->running() || m_expose->running() || m_inject->running() || m_misconfig->running();
}

void WebSecView::startOrStop()
{
	if (scanning()) {
		m_xss->stop();
		m_sql->stop();
		m_expose->stop();
		m_inject->stop();
		m_misconfig->stop();
		m_scan->setText(tr("Scan"));
		m_status->setText(tr("Stopped."));
		return;
	}
	m_results->clear();
	m_status->setText(tr("Scanning…"));
	m_scan->setText(tr("Stop"));
	const QUrl url = QUrl::fromUserInput(m_url->text().trimmed());
	switch (m_mode->currentIndex()) {
	case Sql: m_sql->start(url); break;
	case Expose: m_expose->start(url); break;
	case Inject: m_inject->start(url); break;
	case Misconfig: m_misconfig->start(url); break;
	default: m_xss->start(url); break;
	}
}
