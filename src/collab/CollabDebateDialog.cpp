#include "collab/CollabDebateDialog.h"
#include "ai/AiCli.h"
#include "ai/AiProtocol.h"
#include "collab/CollabCliAgent.h"
#include "collab/CollabDebate.h"
#include "core/Env.h"
#include "core/Settings.h"
#include "terminal/TerminalWidget.h"
#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QSaveFile>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextBrowser>
#include <QTimer>
#include <QUrl>

CollabDebateDialog::CollabDebateDialog(CollabDebate *debate, const QString &fileContext, QWidget *parent, bool embedded)
	: QDialog(parent), m_debate(debate), m_agent(new CollabCliAgent(this)), m_fileContext(fileContext.left(6000))
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(tr("AI Debate"));
	setObjectName(QStringLiteral("CollabDebateDialog"));
	resize(700, 700);
	auto *layout = new QVBoxLayout(this);
	auto *privacy = new QLabel(tr("Each participant uses their own signed-in CLI account. Joining starts your selected "
								  "CLI locally; login credentials are never shared."),
							   this);
	privacy->setWordWrap(true);
	layout->addWidget(privacy);
	auto *models = new QHBoxLayout;
	models->addWidget(new QLabel(tr("My CLI agent"), this));
	m_providers = new QComboBox(this);
	m_providers->setObjectName(QStringLiteral("DebateProvider"));
	for (const auto &cli : AiCli::all())
		if (AgentWork::supported(cli.id))
			m_providers->addItem(cli.name, cli.id);
	m_providers->setCurrentIndex(qMax(0, m_providers->findData(Settings::stringValue("collab.debate.cli"))));
	m_models = new QComboBox(this);
	m_models->setEditable(true);
	m_models->setInsertPolicy(QComboBox::NoInsert);
	m_models->setObjectName(QStringLiteral("DebateModel"));
	m_models->lineEdit()->setPlaceholderText(tr("Use CLI default, or type a model ID"));
	m_models->lineEdit()->setMaxLength(200);
	const auto updateModels = [this] {
		m_models->clear();
		m_models->addItem(tr("CLI default model"));
		const auto backend = m_providers->currentData().toString();
		if (backend == QLatin1String("claude"))
			m_models->addItems({QStringLiteral("sonnet"), QStringLiteral("opus"), QStringLiteral("haiku")});
		const auto saved = Settings::rawValue("collab.debate.model." + backend).toString();
		if (saved.isEmpty())
			m_models->setCurrentIndex(0);
		else
			m_models->setEditText(saved);
	};
	updateModels();
	m_connect = new QPushButton(tr("Connect Account"), this);
	m_connect->setObjectName(QStringLiteral("DebateConnect"));
	models->addWidget(m_providers);
	models->addWidget(m_models, 1);
	models->addWidget(m_connect);
	layout->addLayout(models);
	connect(m_providers, &QComboBox::currentIndexChanged, this, [this, updateModels] {
		updateModels();
		refresh();
	});
	connect(m_connect, &QPushButton::clicked, this, &CollabDebateDialog::connectAccount);
	m_topic = new QLineEdit(this);
	m_topic->setPlaceholderText(tr("Topic for the agents to debate"));
	m_topic->setMaxLength(2000);
	m_topic->setObjectName(QStringLiteral("DebateTopic"));
	layout->addWidget(m_topic);
	m_stance = new QLineEdit(this);
	m_stance->setPlaceholderText(tr("My agent's stance or role (optional, e.g. performance, security)"));
	m_stance->setMaxLength(200);
	m_stance->setObjectName(QStringLiteral("DebateStance"));
	layout->addWidget(m_stance);
	auto *options = new QHBoxLayout;
	m_include = new QCheckBox(tr("Include current file (up to 6000 characters)"), this);
	options->addWidget(m_include);
	options->addStretch();
	options->addWidget(new QLabel(tr("Rounds"), this));
	m_rounds = new QSpinBox(this);
	m_rounds->setRange(1, 6);
	m_rounds->setValue(2);
	options->addWidget(m_rounds);
	layout->addLayout(options);
	m_context = new QPlainTextEdit(this);
	m_context->setReadOnly(true);
	m_context->setAccessibleName(tr("Shared context"));
	m_context->setMaximumHeight(110);
	layout->addWidget(m_context);
	m_roster = new QLabel(this);
	m_roster->setWordWrap(true);
	layout->addWidget(m_roster);
	m_transcript = new QTextBrowser(this);
	m_transcript->setObjectName(QStringLiteral("DebateTranscript"));
	layout->addWidget(m_transcript, 1);
	m_status = new QLabel(this);
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	m_error = new QLabel(this);
	m_error->setWordWrap(true);
	m_error->setTextFormat(Qt::PlainText);
	layout->addWidget(m_error);
	auto *buttons = new QDialogButtonBox(embedded ? QDialogButtonBox::NoButton : QDialogButtonBox::Close, this);
	m_start = buttons->addButton(tr("Start Debate"), QDialogButtonBox::ActionRole);
	m_start->setObjectName(QStringLiteral("DebateStart"));
	m_join = buttons->addButton(tr("Join with My AI"), QDialogButtonBox::ActionRole);
	m_join->setObjectName(QStringLiteral("DebateJoin"));
	m_stop = buttons->addButton(tr("Stop"), QDialogButtonBox::ActionRole);
	m_export = buttons->addButton(tr("Export…"), QDialogButtonBox::ActionRole);
	m_export->setObjectName(QStringLiteral("DebateExport"));
	connect(m_export, &QPushButton::clicked, this, &CollabDebateDialog::exportTranscript);
	m_apply = buttons->addButton(tr("Apply to Code"), QDialogButtonBox::ActionRole);
	m_apply->setObjectName(QStringLiteral("DebateApply"));
	connect(m_apply, &QPushButton::clicked, this, [this] {
		if (!m_debate || m_debate->entries().isEmpty())
			return;
		emit applyToChat(
			QStringLiteral("Apply this collaborative AI debate's conclusion to the code in this project. "
						   "Use your tools to make the change.\n\nTopic: %1\n\nConclusion:\n%2\n\nFull debate:\n%3")
				.arg(m_debate->topic(), m_debate->entries().last().text, m_debate->transcript()));
	});
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
	connect(m_include, &QCheckBox::toggled, this, &CollabDebateDialog::refresh);
	connect(m_topic, &QLineEdit::textChanged, this, &CollabDebateDialog::refresh);
	connect(m_start, &QPushButton::clicked, this, [this] {
		if (!m_debate || !chooseLocalAgent())
			return;
		if (!m_debate->propose(m_topic->text(), m_include->isChecked() ? m_fileContext : QString(),
							   m_rounds->value())) {
			m_error->setText(tr("Connect 2–6 participants and enter a topic."));
			return;
		}
		approve();
	});
	connect(m_join, &QPushButton::clicked, this, [this] {
		if (chooseLocalAgent())
			approve();
	});
	connect(m_stop, &QPushButton::clicked, this, [this] {
		if (m_debate)
			m_debate->stop(m_debate->phase() == CollabDebate::Phase::Approval && !m_debate->locallyReady()
							   ? QStringLiteral("declined")
							   : QStringLiteral("stopped"));
	});
	connect(debate, &CollabDebate::changed, this, &CollabDebateDialog::refresh);
	connect(debate, &CollabDebate::cancelTurn, this, [this] {
		m_token.clear();
		m_answer.clear();
		m_agent->stop();
		if (m_login)
			m_login->close();
	});
	connect(debate, &QObject::destroyed, this, [this] {
		m_agent->stop();
		if (m_login)
			m_login->close();
		close();
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key != QLatin1String("ai.enabled"))
			return;
		if (!Settings::boolValue("ai.enabled") && m_debate)
			m_debate->stop("ai-disabled");
		refresh();
	});
	connect(debate, &CollabDebate::turnRequested, this, [this](const QString &token, const QString &prompt) {
		if (!m_debate)
			return;
		if (!Settings::boolValue("ai.enabled") || m_approvedId != m_debate->id()) {
			m_debate->fail(token);
			return;
		}
		m_token = token;
		m_answer.clear();
		m_error->clear();
		QString error;
		if (!m_agent->start(m_program, m_backend, m_model, prompt, &error)) {
			m_token.clear();
			m_error->setText(error);
			m_debate->fail(token);
		}
	});
	connect(m_agent, &CollabCliAgent::delta, this, [this](const QString &text) {
		if (!m_debate || m_token.isEmpty())
			return;
		m_answer += text;
		m_debate->delta(m_token, m_answer);
	});
	connect(m_agent, &CollabCliAgent::finished, this,
			[this](bool success, bool stopped, const QString &text, const QString &error) {
				if (!m_debate || m_token.isEmpty()) {
					refresh();
					return;
				}
				const auto token = m_token;
				m_token.clear();
				m_answer.clear();
				if (success)
					m_debate->complete(token, text);
				else {
					m_error->setText(error);
					m_debate->fail(token);
					static const QRegularExpression login(
						QStringLiteral("not (logged|signed) in|not authenticated|authentication required|login required|please "
									   "(log|sign) in|no credentials|invalid_grant|auth method|run .*login|unauthenticated"),
						QRegularExpression::CaseInsensitiveOption);
					if (!stopped && login.match(error).hasMatch())
						QTimer::singleShot(0, this, [this] {
							if (isVisible() && Settings::boolValue("ai.enabled"))
								connectAccount();
						});
				}
				refresh();
			});
	refresh();
}

void CollabDebateDialog::connectAccount()
{
	if (!Settings::boolValue("ai.enabled") || m_agent->busy() ||
		(m_debate && m_debate->active() && m_debate->locallyReady()))
		return;
	if (m_login) {
		m_login->show();
		m_login->raise();
		m_login->activateWindow();
		return;
	}
	AiCli::invalidateExecutables();
	const auto backend = m_providers->currentData().toString();
	const auto *cli = AiCli::find(backend);
	if (!cli || !AgentWork::supported(backend))
		return;
	const auto exe = AiCli::executable(*cli);
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(tr("Connect %1").arg(cli->name));
	dialog->resize(780, 500);
	m_login = dialog;
	auto *layout = new QVBoxLayout(dialog);
	auto *intro = new QLabel(
		exe.isEmpty() ? tr("%1 is not installed. Install the official CLI, then connect your account.").arg(cli->name)
					  : tr("Complete the provider's official sign-in below. A browser may open to choose your account. "
						   "RYTE does not collect passwords or session tokens."),
		dialog);
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *terminal = new TerminalWidget(dialog);
	layout->addWidget(terminal, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	auto *docs = buttons->addButton(tr("Official Documentation"), QDialogButtonBox::HelpRole);
	connect(docs, &QPushButton::clicked, dialog, [url = cli->docs] { QDesktopServices::openUrl(QUrl(url)); });
	if (exe.isEmpty()) {
		auto *install = buttons->addButton(tr("Install Official CLI"), QDialogButtonBox::ActionRole);
		connect(install, &QPushButton::clicked, dialog, [terminal, install, cli, intro] {
			install->setEnabled(false);
			intro->setText(tr("Installing %1. Close this window when finished, then connect again.").arg(cli->name));
			terminal->runCommand(cli->install, QDir::homePath());
		});
	} else {
		auto *done = buttons->addButton(tr("Done"), QDialogButtonBox::AcceptRole);
		connect(done, &QPushButton::clicked, this, [this, dialog] {
			m_error->setText(tr("Sign-in finished. Start a new debate to use this account."));
			dialog->close();
		});
	}
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
	connect(dialog, &QDialog::finished, terminal, &TerminalWidget::stop);
	connect(terminal, &TerminalWidget::commandFinished, dialog, [](const QString &, int) { AiCli::invalidateExecutables(); });
	connect(terminal, &TerminalWidget::openUrlRequested, dialog, [](const QString &address) {
		const QUrl url(address);
		if (url.scheme() == QLatin1String("https") ||
			(url.scheme() == QLatin1String("http") &&
			 (url.host() == QLatin1String("localhost") || url.host() == QLatin1String("127.0.0.1"))))
			QDesktopServices::openUrl(url);
	});
	layout->addWidget(buttons);
	dialog->show();
	if (!exe.isEmpty())
		QTimer::singleShot(0, terminal, [terminal, exe, backend] {
			terminal->runCommand(AiCli::shellCommand(exe, AgentWork::loginArguments(backend), Env::isWindows()),
								 QDir::homePath());
			terminal->focusInput();
		});
}

bool CollabDebateDialog::chooseLocalAgent()
{
	if (!Settings::boolValue("ai.enabled")) {
		m_error->setText(tr("AI features are turned off in Settings."));
		return false;
	}
	if (m_agent->busy()) {
		m_error->setText(tr("The previous CLI request is still stopping. Try again shortly."));
		return false;
	}
	m_backend = m_providers->currentData().toString();
	m_model = m_models->currentIndex() == 0 && m_models->currentText() == m_models->itemText(0)
				  ? QString()
				  : m_models->currentText().trimmed();
	if (CollabCliAgent::arguments(m_backend, m_model).isEmpty()) {
		m_error->setText(tr("Choose an installed CLI and a valid model ID."));
		return false;
	}
	const auto *cli = AiCli::find(m_backend);
	m_program = cli ? AiCli::executable(*cli) : QString();
	if (m_program.isEmpty()) {
		m_error->setText(tr("The selected CLI is no longer installed."));
		connectAccount();
		return false;
	}
	Settings::setRawValue("collab.debate.cli", m_backend);
	Settings::setRawValue("collab.debate.model." + m_backend, m_model);
	m_error->clear();
	return true;
}

void CollabDebateDialog::approve()
{
	if (!m_debate)
		return;
	if (m_login)
		m_login->close();
	m_approvedId = m_debate->id();
	if (!m_debate->approve(AiCli::find(m_backend)->name, m_model.isEmpty() ? QStringLiteral("default") : m_model,
						   m_stance->text().trimmed()))
		m_approvedId.clear();
	refresh();
}
void CollabDebateDialog::refresh()
{
	if (!m_debate)
		return;
	const bool host = m_debate->isHost(), active = m_debate->active(), approved = active && m_debate->locallyReady();
	const auto phase = m_debate->phase();
	if (!m_debate->id().isEmpty() && m_seenId != m_debate->id()) {
		m_seenId = m_debate->id();
		m_approvedId.clear();
		m_topic->setText(m_debate->topic());
		m_rounds->setValue(m_debate->rounds());
		m_error->clear();
	}
	m_topic->setReadOnly(!host || active);
	m_rounds->setEnabled(host && !active);
	m_include->setVisible(host && !m_fileContext.isEmpty());
	m_include->setEnabled(!active);
	const auto context =
		active ? m_debate->context() : (host && m_include->isChecked() ? m_fileContext : m_debate->context());
	if (m_context->toPlainText() != context)
		m_context->setPlainText(context);
	m_context->setVisible(!context.isEmpty());
	m_providers->setEnabled(!approved);
	m_models->setEnabled(!approved);
	m_stance->setEnabled(!approved);
	m_export->setEnabled(!m_debate->transcript().isEmpty());
	m_apply->setEnabled(phase == CollabDebate::Phase::Finished && !m_debate->entries().isEmpty() &&
						Settings::boolValue("ai.enabled"));
	m_connect->setEnabled(!approved && !m_agent->busy() && Settings::boolValue("ai.enabled"));
	const int count = m_debate->availableParticipants();
	m_rounds->setMaximum(qMax(1, 12 / qMax(1, active ? int(m_debate->participants().size()) : count)));
	m_start->setVisible(host);
	m_start->setEnabled(host && !active && count >= 2 && count <= 6 && !m_topic->text().trimmed().isEmpty() &&
						Settings::boolValue("ai.enabled"));
	m_join->setVisible(!host && phase == CollabDebate::Phase::Approval);
	m_join->setEnabled(!approved && Settings::boolValue("ai.enabled"));
	m_stop->setEnabled(active);
	m_stop->setText(phase == CollabDebate::Phase::Approval && !approved ? tr("Decline") : tr("Stop"));
	QStringList roster;
	int ready = 0;
	for (const auto &p : m_debate->participants()) {
		ready += p.ready;
		roster << QStringLiteral("%1 — %2").arg(p.name,
												p.ready ? p.provider + QStringLiteral(" / ") + p.model : tr("Waiting"));
	}
	m_roster->setTextFormat(Qt::PlainText);
	m_roster->setText(roster.join(QLatin1Char('\n')));
	QString text = m_debate->transcript();
	if (!m_debate->partial().isEmpty())
		for (const auto &p : m_debate->participants())
			if (p.id == m_debate->speaker())
				text += QStringLiteral("%1 [%2 / %3]:\n%4").arg(p.name, p.provider, p.model, m_debate->partial());
	if (text != m_transcript->toPlainText()) {
		auto *bar = m_transcript->verticalScrollBar();
		const int at = bar->value();
		const bool follow = at >= bar->maximum();
		m_transcript->setPlainText(text);
		bar->setValue(follow ? bar->maximum() : at);
	}
	QString status;
	if (phase == CollabDebate::Phase::Idle)
		status = host ? tr("Wait for a partner to join, then start the debate.")
					  : tr("Waiting for the host to invite your AI.");
	else if (phase == CollabDebate::Phase::Approval)
		status = tr("Waiting for approval (%1/%2).").arg(ready).arg(roster.size());
	else if (phase == CollabDebate::Phase::Running) {
		for (const auto &p : m_debate->participants())
			if (p.id == m_debate->speaker())
				status = tr("%1’s AI is responding…").arg(p.name);
	} else {
		const auto reason = m_debate->reason();
		if (reason == QLatin1String("complete"))
			status = tr("Debate complete.");
		else if (reason == QLatin1String("declined"))
			status = tr("A participant declined the debate.");
		else if (reason == QLatin1String("peer-left"))
			status = tr("A participant left the session.");
		else if (reason == QLatin1String("agent-error"))
			status = tr("A participant’s AI request failed. Check its local CLI connection.");
		else if (reason == QLatin1String("timeout"))
			status = tr("Debate timed out.");
		else if (reason == QLatin1String("disconnected"))
			status = tr("Debate disconnected.");
		else if (reason == QLatin1String("overflow"))
			status = tr("Response or history exceeded the debate size limit.");
		else
			status = tr("Debate stopped.");
	}
	m_status->setText(status);
}
void CollabDebateDialog::closeEvent(QCloseEvent *event)
{
	stopDebate();
	QDialog::closeEvent(event);
}

void CollabDebateDialog::done(int result)
{
	// Escape/reject finishes QDialog without a closeEvent. It must cancel the
	// shared debate and local subprocess just like the window's Close button.
	stopDebate();
	QDialog::done(result);
}

void CollabDebateDialog::stopDebate()
{
	if (m_debate && m_debate->active())
		m_debate->stop(m_debate->phase() == CollabDebate::Phase::Approval && !m_debate->locallyReady()
						   ? QStringLiteral("declined")
						   : QStringLiteral("dialog-closed"));
	m_token.clear();
	m_agent->stop();
	if (m_login)
		m_login->close();
}

void CollabDebateDialog::exportTranscript()
{
	if (!m_debate || m_debate->transcript().isEmpty())
		return;
	QString md = QStringLiteral("# AI Debate: %1\n\n- Date: %2\n- Rounds: %3\n")
					 .arg(m_debate->topic(), QDateTime::currentDateTime().toString(Qt::ISODate))
					 .arg(m_debate->rounds());
	QStringList who;
	for (const auto &p : m_debate->participants())
		who << (p.stance.isEmpty() ? p.name : QStringLiteral("%1 (%2)").arg(p.name, p.stance));
	md += QStringLiteral("- Participants: %1\n\n---\n\n").arg(who.join(QStringLiteral(", "))) + m_debate->transcript();
	const auto suggested = QStringLiteral("ai-debate-%1.md").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmm"));
	const auto path = QFileDialog::getSaveFileName(this, tr("Export Debate"), suggested, tr("Markdown (*.md)"));
	if (path.isEmpty())
		return;
	const auto bytes = md.toUtf8();
	QSaveFile file(path);
	m_error->setText(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()
						 ? tr("Saved to %1").arg(path)
						 : tr("Could not save the file."));
}
