#include "forensic/ForensicView.h"

#include "forensic/HashId.h"
#include "forensic/JwtScan.h"
#include "forensic/LogScan.h"
#include "forensic/YaraScan.h"

#include <QBoxLayout>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTreeWidget>

namespace {
constexpr int kVuln = 0xe05555;
constexpr int kWarn = 0xc8a24a;
} // namespace

ForensicView::ForensicView(int mode, QWidget *parent)
	: EditorTab(parent)
{
	auto *lay = new QVBoxLayout(this);

	auto *row = new QHBoxLayout;
	m_mode = new QComboBox;
	m_mode->addItem(tr("Attack Log"));
	m_mode->addItem(tr("YARA Scan"));
	m_mode->addItem(tr("Hash Tool"));
	m_mode->addItem(tr("JWT Inspector"));
	row->addWidget(m_mode);
	m_run = new QPushButton(tr("Run"));
	row->addWidget(m_run);
	row->addStretch(1);
	lay->addLayout(row);

	m_stack = new QStackedWidget;

	// Page 0: log text.
	m_logText = new QPlainTextEdit;
	m_logText->setPlaceholderText(tr("Paste access-log lines (Common/Combined Log Format)."));
	m_stack->addWidget(m_logText);

	// Page 1: YARA rules + file picker.
	auto *yaraPage = new QWidget;
	auto *yaraLay = new QVBoxLayout(yaraPage);
	yaraLay->setContentsMargins(0, 0, 0, 0);
	m_rules = new QPlainTextEdit;
	m_rules->setPlaceholderText(tr("YARA rules — text and hex strings with any/all/N of them."));
	yaraLay->addWidget(m_rules);
	auto *pickFiles = new QPushButton(tr("Choose Files to Scan…"));
	connect(pickFiles, &QPushButton::clicked, this, &ForensicView::pickTargets);
	yaraLay->addWidget(pickFiles);
	m_stack->addWidget(yaraPage);

	// Page 2: hash + wordlist.
	auto *hashPage = new QWidget;
	auto *hashLay = new QVBoxLayout(hashPage);
	hashLay->setContentsMargins(0, 0, 0, 0);
	m_hash = new QLineEdit;
	m_hash->setPlaceholderText(tr("Paste a hash to identify, then choose a wordlist to crack it."));
	hashLay->addWidget(m_hash);
	auto *pickList = new QPushButton(tr("Choose Wordlist…"));
	connect(pickList, &QPushButton::clicked, this, &ForensicView::pickWordlist);
	hashLay->addWidget(pickList);
	hashLay->addStretch(1);
	m_stack->addWidget(hashPage);

	// Page 3: JWT + wordlist.
	auto *jwtPage = new QWidget;
	auto *jwtLay = new QVBoxLayout(jwtPage);
	jwtLay->setContentsMargins(0, 0, 0, 0);
	m_jwt = new QPlainTextEdit;
	m_jwt->setPlaceholderText(tr("Paste a JWT (header.payload.signature)."));
	jwtLay->addWidget(m_jwt);
	auto *pickJwtList = new QPushButton(tr("Choose Wordlist…"));
	connect(pickJwtList, &QPushButton::clicked, this, &ForensicView::pickWordlist);
	jwtLay->addWidget(pickJwtList);
	m_stack->addWidget(jwtPage);

	lay->addWidget(m_stack);

	m_results = new QTreeWidget;
	m_results->setColumnCount(2);
	m_results->setHeaderLabels({ tr("Finding"), tr("Detail") });
	m_results->header()->setStretchLastSection(true);
	lay->addWidget(m_results, 1);

	m_status = new QLabel(tr("Local analysis only — files never leave your machine."));
	lay->addWidget(m_status);

	connect(m_mode, &QComboBox::currentIndexChanged, m_stack, &QStackedWidget::setCurrentIndex);
	connect(m_run, &QPushButton::clicked, this, &ForensicView::run);
	setMode(mode);
}

void ForensicView::setMode(int mode)
{
	m_mode->setCurrentIndex(mode >= Log && mode <= Jwt ? mode : Log);
}

void ForensicView::pickTargets()
{
	m_targetFiles = QFileDialog::getOpenFileNames(this, tr("Files to Scan"));
	if (!m_targetFiles.isEmpty()) {
		m_status->setText(tr("%1 file(s) chosen.").arg(m_targetFiles.size()));
	}
}

void ForensicView::pickWordlist()
{
	const QString f = QFileDialog::getOpenFileName(this, tr("Wordlist"));
	if (!f.isEmpty()) {
		m_wordlist = f;
		m_status->setText(tr("Wordlist: %1").arg(QFileInfo(f).fileName()));
	}
}

void ForensicView::run()
{
	m_results->clear();
	switch (m_mode->currentIndex()) {
	case Yara: runYara(); break;
	case Hash: runHash(); break;
	case Jwt: runJwt(); break;
	default: runLog(); break;
	}
}

void ForensicView::runLog()
{
	const QStringList lines = m_logText->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	const auto findings = LogScan::detect(lines);
	for (const auto &f : findings) {
		QString kind;
		switch (f.kind) {
		case LogScan::Kind::Payload: kind = tr("Injection payload in URL"); break;
		case LogScan::Kind::Scanner: kind = tr("Known scanner tool"); break;
		case LogScan::Kind::Enumeration: kind = tr("404 enumeration burst"); break;
		case LogScan::Kind::BruteForce: kind = tr("Repeated auth failures"); break;
		}
		const QString detail = f.count ? tr("%1  (%2 requests)").arg(f.subject).arg(f.count) : f.subject;
		auto *item = new QTreeWidgetItem(m_results, { kind, detail });
		item->setForeground(0, QColor(f.kind == LogScan::Kind::Payload ? kVuln : kWarn));
	}
	m_status->setText(findings.isEmpty() ? tr("No attacks found in %1 line(s).").arg(lines.size())
										 : tr("%1 issue(s) in the log.").arg(findings.size()));
}

void ForensicView::runYara()
{
	QStringList errors;
	const auto rules = YaraScan::parseRules(m_rules->toPlainText(), &errors);
	if (rules.isEmpty()) {
		m_status->setText(tr("No usable rules. %1").arg(errors.join(QLatin1String("; "))));
		return;
	}
	if (m_targetFiles.isEmpty()) {
		m_status->setText(tr("Choose files to scan first."));
		return;
	}
	int matched = 0;
	for (const QString &path : m_targetFiles) {
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QStringList hits = YaraScan::scan(file.readAll(), rules);
		for (const QString &name : hits) {
			++matched;
			auto *item = new QTreeWidgetItem(m_results, { name, QFileInfo(path).fileName() });
			item->setForeground(0, QColor(kVuln));
		}
	}
	m_status->setText(tr("%1 match(es) across %2 file(s).").arg(matched).arg(m_targetFiles.size()));
}

void ForensicView::runHash()
{
	const QString hash = m_hash->text().trimmed();
	const QStringList types = HashId::identify(hash);
	if (types.isEmpty()) {
		m_status->setText(tr("Unrecognised hash format."));
		return;
	}
	new QTreeWidgetItem(m_results, { tr("Likely type"), types.join(QLatin1String(", ")) });

	if (m_wordlist.isEmpty()) {
		m_status->setText(tr("Identified. Choose a wordlist to try cracking it."));
		return;
	}
	bool ok = false;
	const auto algo = HashId::algorithmFor(types.first(), &ok);
	if (!ok) {
		m_status->setText(tr("%1 can't be cracked here (no plain digest).").arg(types.first()));
		return;
	}
	QFile file(m_wordlist);
	if (!file.open(QIODevice::ReadOnly)) {
		m_status->setText(tr("Couldn't open the wordlist."));
		return;
	}
	const QStringList words = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	const QString found = HashId::crack(hash, algo, words);
	if (found.isEmpty()) {
		m_status->setText(tr("Not found in %1 word(s).").arg(words.size()));
	} else {
		auto *item = new QTreeWidgetItem(m_results, { tr("Cracked"), found });
		item->setForeground(1, QColor(kVuln));
		m_status->setText(tr("Cracked with the wordlist."));
	}
}

void ForensicView::runJwt()
{
	const auto t = Jwt::parse(m_jwt->toPlainText());
	if (!t.ok) {
		m_status->setText(tr("Not a valid JWT."));
		return;
	}
	new QTreeWidgetItem(m_results, { tr("Algorithm"), t.alg });
	new QTreeWidgetItem(m_results, { tr("Header"), t.header });
	new QTreeWidgetItem(m_results, { tr("Payload"), t.payload });

	int issues = 0;
	if (Jwt::algNone(t.alg)) {
		auto *it = new QTreeWidgetItem(m_results, { tr("Unsigned (alg: none)"), tr("The server would accept a forged, unsigned token.") });
		it->setForeground(0, QColor(kVuln));
		++issues;
	}
	if (t.exp < 0) {
		auto *it = new QTreeWidgetItem(m_results, { tr("No expiry"), tr("Token never expires (no exp claim).") });
		it->setForeground(0, QColor(kWarn));
		++issues;
	} else if (t.exp < QDateTime::currentSecsSinceEpoch()) {
		auto *it = new QTreeWidgetItem(m_results, { tr("Expired"), QDateTime::fromSecsSinceEpoch(t.exp).toString(Qt::ISODate) });
		it->setForeground(0, QColor(kWarn));
		++issues;
	}
	if (Jwt::isHmac(t.alg) && !m_wordlist.isEmpty()) {
		QFile file(m_wordlist);
		if (file.open(QIODevice::ReadOnly)) {
			const QStringList words = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
			const QString secret = Jwt::crackHmac(t, words);
			if (!secret.isEmpty()) {
				auto *it = new QTreeWidgetItem(m_results, { tr("Secret cracked"), secret });
				it->setForeground(1, QColor(kVuln));
				++issues;
			}
		}
	}
	const QString hint = Jwt::isHmac(t.alg) && m_wordlist.isEmpty() ? tr("  Choose a wordlist to try the HMAC secret.") : QString();
	m_status->setText((issues ? tr("Decoded — %1 issue(s).").arg(issues) : tr("Decoded — no obvious issues.")) + hint);
}
