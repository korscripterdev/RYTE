#include "collab/CollabDebate.h"
#include "ai/AiProtocol.h"
#include "collab/Collab.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <algorithm>

namespace
{
constexpr int kTextBytes = 8192, kHistoryBytes = 128 * 1024;
bool publicProfile(const QString &provider, const QString &model)
{
	return !provider.trimmed().isEmpty() && provider.size() <= 100 && !model.isEmpty() && model.size() <= 200 &&
		   !model.contains(QRegularExpression(QStringLiteral("\\s"))) && !Ai::looksLikeApiKey(model) &&
		   !Ai::looksLikeApiKey(provider);
}
bool validStop(const QString &reason)
{
	return QStringList{"stopped", "declined", "agent-error", "ai-disabled", "dialog-closed", "timeout", "overflow"}
		.contains(reason);
}
} // namespace

CollabDebate::CollabDebate(CollabSession *session) : QObject(session), m_session(session)
{
	m_deadline.setSingleShot(true);
	m_partialTimer.setSingleShot(true);
	m_partialTimer.setInterval(100);
	connect(session, &CollabSession::debateMessage, this, &CollabDebate::receive);
	connect(session, &CollabSession::sessionClosed, this, [this] { finish("disconnected", false); });
	connect(session, &CollabSession::peersChanged, this, [this] {
		if (!active() || !m_session) {
			emit changed();
			return;
		}
		QSet<QString> present{m_session->myId()};
		for (const auto &peer : m_session->admittedPeers())
			present.insert(peer.id);
		for (const auto &person : m_participants)
			if (!present.contains(person.id)) {
				finish("peer-left", isHost());
				return;
			}
	});
	connect(&m_deadline, &QTimer::timeout, this, [this] { stop("timeout"); });
	connect(&m_partialTimer, &QTimer::timeout, this, &CollabDebate::flushPartial);
}
bool CollabDebate::isHost() const
{
	return m_session && m_session->isHost();
}
int CollabDebate::availableParticipants() const
{
	return m_session && m_session->isActive() && !m_session->myId().isEmpty()
			   ? int(m_session->admittedPeers().size()) + 1
			   : 0;
}
int CollabDebate::indexOf(const QString &id) const
{
	for (int i = 0; i < m_participants.size(); ++i)
		if (m_participants[i].id == id)
			return i;
	return -1;
}
bool CollabDebate::locallyReady() const
{
	const auto index = m_session ? indexOf(m_session->myId()) : -1;
	return m_localApproved && index >= 0 && m_participants[index].ready;
}
int CollabDebate::debateTurns() const
{
	return m_rounds * m_participants.size();
}
QString CollabDebate::speakerAt(int turn) const
{
	if (m_participants.isEmpty())
		return QString();
	// After the debate rounds, the host speaks once more as the neutral moderator (verdict).
	return turn >= debateTurns() ? m_participants.first().id : m_participants[turn % m_participants.size()].id;
}
QString CollabDebate::speaker() const
{
	return m_turn >= 0 ? speakerAt(m_turn) : QString();
}
QString CollabDebate::token() const
{
	return m_id + QLatin1Char(':') + QString::number(m_turn);
}
QJsonObject CollabDebate::packet(const QString &kind) const
{
	return {{"v", 1}, {"kind", kind}, {"id", m_id}};
}
bool CollabDebate::send(const QJsonObject &message)
{
	if (!m_session)
		return false;
	if (!isHost())
		return m_session->sendDebateMessage(message);
	// A newly admitted editor waits for the next invitation. Do not disclose a
	// running debate to it or let its backpressure interrupt existing speakers.
	bool ok = true;
	for (const auto &person : m_participants)
		if (person.id != m_session->myId() && !m_session->sendDebateMessage(message, person.id))
			ok = false;
	return ok;
}
void CollabDebate::setTimeouts(int approvalMs, int turnMs)
{
	if (!active()) {
		m_approvalMs = qBound(10, approvalMs, 300000);
		m_turnMs = qBound(10, turnMs, 300000);
	}
}
bool CollabDebate::propose(const QString &topic, const QString &context, int rounds)
{
	if (active() || !isHost() || !m_session->isActive() || topic.trimmed().isEmpty() || topic.toUtf8().size() > 8192 ||
		context.toUtf8().size() > 24576)
		return false;
	auto peers = m_session->admittedPeers();
	if (peers.isEmpty() || peers.size() > 5 || rounds < 1 || rounds * (peers.size() + 1) > 12)
		return false;
	std::sort(peers.begin(), peers.end(), [](const CollabPeer &a, const CollabPeer &b) { return a.id < b.id; });
	QJsonArray people;
	people.append(QJsonObject{{"id", m_session->myId()}, {"name", m_session->myName().left(60)}});
	for (const auto &peer : peers)
		people.append(QJsonObject{{"id", peer.id}, {"name", peer.name.left(60)}});
	QJsonObject message{{"v", 1},
						{"kind", "invite"},
						{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
						{"topic", topic.trimmed()},
						{"context", context},
						{"rounds", rounds},
						{"people", people}};
	invite(message);
	if (m_phase != Phase::Approval)
		return false;
	if (!send(message)) {
		finish("disconnected", true);
		return false;
	}
	return m_phase == Phase::Approval;
}
void CollabDebate::invite(const QJsonObject &message)
{
	const auto id = message.value("id").toString(), topic = message.value("topic").toString(),
			   context = message.value("context").toString();
	const auto people = message.value("people").toArray();
	const int rounds = message.value("rounds").toInt();
	if (active() || id == m_id || message.value("v").toInt() != 1 || !m_session || QUuid(id).isNull() ||
		topic.trimmed().isEmpty() || topic.toUtf8().size() > 8192 || context.toUtf8().size() > 24576 ||
		people.size() < 2 || people.size() > 6 || rounds < 1 || rounds * people.size() > 12)
		return;
	QList<Participant> participants;
	QSet<QString> ids;
	for (const auto &value : people) {
		const auto person = value.toObject();
		const auto peer = person.value("id").toString();
		if (peer.isEmpty() || peer.size() > 80 || ids.contains(peer))
			return;
		ids.insert(peer);
		participants.append({peer, person.value("name").toString().left(60), {}, {}, {}, false});
	}
	if (!ids.contains(m_session->myId()) || participants.first().id != QLatin1String("host"))
		return;
	m_id = id;
	m_topic = topic;
	m_context = context;
	m_rounds = rounds;
	m_participants = participants;
	m_turn = -1;
	m_localApproved = false;
	m_entries.clear();
	m_reason.clear();
	m_partial.clear();
	m_pendingPartial.clear();
	m_phase = Phase::Approval;
	m_deadline.start(m_approvalMs);
	emit changed();
	emit invited();
}
bool CollabDebate::approve(const QString &provider, const QString &model, const QString &stance)
{
	if (m_phase != Phase::Approval || locallyReady() || !publicProfile(provider, model) || !m_session)
		return false;
	const auto role = stance.left(200);
	auto message = packet("ready");
	message["provider"] = provider;
	message["model"] = model;
	message["stance"] = role;
	const auto index = indexOf(m_session->myId());
	if (index < 0)
		return false;
	m_localApproved = true;
	if (isHost())
		receive(m_session->myId(), message);
	else {
		if (!send(message)) {
			m_localApproved = false;
			finish("disconnected", false);
			return false;
		}
		m_participants[index].provider = provider;
		m_participants[index].model = model;
		m_participants[index].stance = role;
		m_participants[index].ready = true;
		emit changed();
	}
	return true;
}
void CollabDebate::receive(const QString &sender, const QJsonObject &message)
{
	const auto kind = message.value("kind").toString();
	if (message.value("v").toInt() != 1)
		return;
	if (!isHost() && sender == QLatin1String("host") && kind == QLatin1String("invite")) {
		invite(message);
		return;
	}
	if (!active() || message.value("id").toString() != m_id)
		return;
	if (isHost()) {
		const auto person = indexOf(sender);
		if (person < 0)
			return;
		if (kind == QLatin1String("cancel")) {
			const auto reason = message.value("reason").toString();
			finish(validStop(reason) ? reason : QStringLiteral("stopped"), true);
			return;
		}
		if (kind == QLatin1String("ready") && m_phase == Phase::Approval && !m_participants[person].ready) {
			const auto provider = message.value("provider").toString(), model = message.value("model").toString();
			const auto stance = message.value("stance").toString().left(200);
			if (!publicProfile(provider, model))
				return;
			m_participants[person].provider = provider;
			m_participants[person].model = model;
			m_participants[person].stance = stance;
			m_participants[person].ready = true;
			auto ready = packet("profile");
			ready["speaker"] = sender;
			ready["provider"] = provider;
			ready["model"] = model;
			ready["stance"] = stance;
			if (!send(ready)) {
				finish("disconnected", true);
				return;
			}
			emit changed();
			if (std::all_of(m_participants.begin(), m_participants.end(),
							[](const Participant &p) { return p.ready; })) {
				m_phase = Phase::Running;
				m_deadline.stop();
				auto begin = packet("begin");
				if (!send(begin)) {
					finish("disconnected", true);
					return;
				}
				emit changed();
				QTimer::singleShot(0, this, [this, id = m_id] {
					if (m_id == id && m_phase == Phase::Running && m_turn < 0)
						nextTurn();
				});
			}
			return;
		}
		if (m_phase != Phase::Running || sender != speaker() || message.value("turn").toInt(-1) != m_turn ||
			m_turn != m_entries.size())
			return;
		const auto text = message.value("text").toString();
		if (text.toUtf8().size() > kTextBytes) {
			finish("overflow", true);
			return;
		}
		if (kind == QLatin1String("delta")) {
			m_partial = text;
			auto partial = packet("partial");
			partial["speaker"] = sender;
			partial["turn"] = m_turn;
			partial["text"] = text;
			if (!send(partial)) {
				finish("disconnected", true);
				return;
			}
			emit changed();
		} else if (kind == QLatin1String("done")) {
			if (text.trimmed().isEmpty()) {
				finish("agent-error", true);
				return;
			}
			auto entry = packet("entry");
			entry["speaker"] = sender;
			entry["turn"] = m_turn;
			entry["text"] = text;
			if (!send(entry)) {
				finish("disconnected", true);
				return;
			}
			applyEntry(entry);
			if (transcript().toUtf8().size() > kHistoryBytes) {
				finish("overflow", true);
				return;
			}
			QTimer::singleShot(0, this, [this, id = m_id, turn = m_turn] {
				if (m_id == id && m_phase == Phase::Running && m_turn == turn && m_entries.size() == turn + 1)
					nextTurn();
			});
		}
		return;
	}
	if (sender != QLatin1String("host"))
		return;
	if (kind == QLatin1String("profile") && m_phase == Phase::Approval) {
		const auto person = indexOf(message.value("speaker").toString());
		const auto provider = message.value("provider").toString(), model = message.value("model").toString();
		if (person >= 0 && publicProfile(provider, model)) {
			m_participants[person].provider = provider;
			m_participants[person].model = model;
			m_participants[person].stance = message.value("stance").toString().left(200);
			m_participants[person].ready = true;
			emit changed();
		}
	} else if (kind == QLatin1String("begin") && m_phase == Phase::Approval) {
		if (!locallyReady() ||
			!std::all_of(m_participants.begin(), m_participants.end(), [](const Participant &p) { return p.ready; }))
			return;
		m_phase = Phase::Running;
		m_deadline.stop();
		emit changed();
	} else if (kind == QLatin1String("turn"))
		applyTurn(message);
	else if (kind == QLatin1String("entry"))
		applyEntry(message);
	else if (kind == QLatin1String("partial") && m_phase == Phase::Running &&
			 message.value("turn").toInt(-1) == m_turn && message.value("speaker").toString() == speaker()) {
		const auto text = message.value("text").toString();
		if (text.toUtf8().size() <= kTextBytes) {
			m_partial = text;
			emit changed();
		}
	} else if (kind == QLatin1String("finish"))
		finish(message.value("reason").toString().left(60), false);
}
void CollabDebate::nextTurn()
{
	if (!isHost() || m_phase != Phase::Running)
		return;
	const int turn = m_entries.size();
	if (turn >= debateTurns() + 1) { // debate rounds + one moderator verdict turn
		finish("complete", true);
		return;
	}
	auto message = packet("turn");
	message["turn"] = turn;
	message["speaker"] = speakerAt(turn);
	if (!send(message)) {
		finish("disconnected", true);
		return;
	}
	applyTurn(message);
}
void CollabDebate::applyTurn(const QJsonObject &message)
{
	const int turn = message.value("turn").toInt(-1);
	if (m_phase != Phase::Running || turn != m_entries.size() || turn != m_turn + 1 || turn >= debateTurns() + 1 ||
		message.value("speaker").toString() != speakerAt(turn))
		return;
	m_turn = turn;
	m_partial.clear();
	m_pendingPartial.clear();
	m_partialTimer.stop();
	m_deadline.start(m_turnMs);
	emit changed();
	if (!m_session || speaker() != m_session->myId() || !locallyReady())
		return;
	const auto person = m_participants[indexOf(speaker())];
	QString prompt;
	if (turn >= debateTurns()) // verdict: the host sums up and recommends, instead of taking a side
		prompt = QStringLiteral("You are the neutral moderator of this debate, which has now ended. Summarize the "
								"strongest point each participant made, note where they agreed and disagreed, and end "
								"with a single clear final recommendation. Be concise. Reply in the topic's language."
								"\n\nTopic: %1")
					 .arg(m_topic);
	else {
		prompt = QStringLiteral(
					 "You are %1's AI (%2 / %3), debating with the other participants' independently running agents. "
					 "Respond to their actual preceding statements; do not invent their replies. Keep your turn to "
					 "one short concrete paragraph. Reply in the topic's language.\n\nTopic: %4")
					 .arg(person.name, person.provider, person.model, m_topic);
		if (!person.stance.isEmpty())
			prompt += QStringLiteral("\n\nYour assigned stance/role: ") + person.stance;
	}
	if (!m_context.isEmpty())
		prompt += QStringLiteral("\n\nShared file context:\n") + m_context;
	if (!m_entries.isEmpty())
		prompt += QStringLiteral("\n\nDebate so far:\n") + transcript();
	emit turnRequested(token(), prompt);
}
void CollabDebate::applyEntry(const QJsonObject &message)
{
	if (m_phase != Phase::Running || message.value("turn").toInt(-1) != m_turn || m_turn != m_entries.size() ||
		message.value("speaker").toString() != speaker())
		return;
	const auto text = message.value("text").toString();
	if (text.trimmed().isEmpty() || text.toUtf8().size() > kTextBytes)
		return;
	m_entries.append({m_turn, speaker(), text});
	m_partial.clear();
	m_pendingPartial.clear();
	m_partialTimer.stop();
	m_deadline.stop();
	emit changed();
}
bool CollabDebate::localTurn(const QString &token) const
{
	return m_phase == Phase::Running && m_session && m_session->isActive() && locallyReady() &&
		   speaker() == m_session->myId() && token == this->token() && m_turn == m_entries.size();
}
void CollabDebate::delta(const QString &token, const QString &text)
{
	if (!localTurn(token))
		return;
	if (text.toUtf8().size() > kTextBytes) {
		stop("overflow");
		return;
	}
	m_pendingPartial = text;
	if (!m_partialTimer.isActive())
		m_partialTimer.start();
}
void CollabDebate::flushPartial()
{
	if (!localTurn(token()) || m_pendingPartial.isEmpty())
		return;
	auto message = packet("delta");
	message["turn"] = m_turn;
	message["text"] = m_pendingPartial;
	if (isHost())
		receive(m_session->myId(), message);
	else if (!send(message))
		finish("disconnected", false);
}
bool CollabDebate::complete(const QString &token, const QString &text)
{
	if (!localTurn(token))
		return false;
	m_partialTimer.stop();
	if (text.trimmed().isEmpty()) {
		fail(token);
		return false;
	}
	if (text.toUtf8().size() > kTextBytes) {
		stop("overflow");
		return false;
	}
	auto message = packet("done");
	message["turn"] = m_turn;
	message["text"] = text;
	if (isHost())
		receive(m_session->myId(), message);
	else if (!send(message)) {
		finish("disconnected", false);
		return false;
	}
	return true;
}
void CollabDebate::fail(const QString &token)
{
	if (localTurn(token))
		stop("agent-error");
}
void CollabDebate::stop(const QString &reason)
{
	if (!active())
		return;
	const auto safe = validStop(reason) ? reason : QStringLiteral("stopped");
	if (isHost())
		finish(safe, true);
	else {
		auto message = packet("cancel");
		message["reason"] = safe;
		send(message);
		finish(safe, false);
	}
}
void CollabDebate::finish(const QString &reason, bool broadcast)
{
	if (!active())
		return;
	if (broadcast) {
		auto message = packet("finish");
		message["reason"] = reason;
		send(message);
	}
	m_phase = Phase::Finished;
	m_reason = reason;
	m_partial.clear();
	m_pendingPartial.clear();
	m_deadline.stop();
	m_partialTimer.stop();
	emit cancelTurn();
	emit changed();
}
QString CollabDebate::transcript() const
{
	QString text;
	for (const auto &entry : m_entries) {
		const int person = indexOf(entry.speaker);
		if (person < 0)
			continue;
		const auto &p = m_participants[person];
		text += QStringLiteral("%1 [%2 / %3]:\n%4\n\n").arg(p.name, p.provider, p.model, entry.text);
	}
	return text;
}
