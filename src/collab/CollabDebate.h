#pragma once
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

class CollabSession;

// Host coordinates authenticated turns; every participant executes ONLY its own
// approved turn locally. This class never receives an API key or provider URL.
class CollabDebate : public QObject
{
	Q_OBJECT
  public:
	enum class Phase { Idle, Approval, Running, Finished };
	Q_ENUM(Phase)
	struct Participant {
		QString id, name, provider, model, stance;
		bool ready = false;
	};
	struct Entry {
		int turn;
		QString speaker, text;
	};
	explicit CollabDebate(CollabSession *session);
	Phase phase() const
	{
		return m_phase;
	}
	bool active() const
	{
		return m_phase == Phase::Approval || m_phase == Phase::Running;
	}
	bool isHost() const;
	bool locallyReady() const;
	QString id() const
	{
		return m_id;
	}
	QString topic() const
	{
		return m_topic;
	}
	QString context() const
	{
		return m_context;
	}
	QString reason() const
	{
		return m_reason;
	}
	QString partial() const
	{
		return m_partial;
	}
	QString speaker() const;
	QString transcript() const;
	QList<Participant> participants() const
	{
		return m_participants;
	}
	QList<Entry> entries() const
	{
		return m_entries;
	}
	int rounds() const
	{
		return m_rounds;
	}
	int availableParticipants() const;
	bool propose(const QString &topic, const QString &context = {}, int rounds = 2);
	bool approve(const QString &provider, const QString &model, const QString &stance = {});
	void stop(const QString &reason = QStringLiteral("stopped"));
	void delta(const QString &token, const QString &cumulativeText);
	bool complete(const QString &token, const QString &text);
	void fail(const QString &token);
	void setTimeouts(int approvalMs, int turnMs); // bounded; also permits fast deterministic tests
  signals:
	void invited();
	void changed();
	void turnRequested(const QString &token, const QString &prompt);
	void cancelTurn();

  private:
	void receive(const QString &sender, const QJsonObject &message);
	void invite(const QJsonObject &message);
	void nextTurn();
	void applyTurn(const QJsonObject &message);
	void applyEntry(const QJsonObject &message);
	void finish(const QString &reason, bool broadcast);
	void flushPartial();
	bool send(const QJsonObject &message);
	bool localTurn(const QString &token) const;
	QString speakerAt(int turn) const; // host moderates the final verdict turn
	int debateTurns() const;           // rounds * participants (the verdict is one more)
	QString token() const;
	int indexOf(const QString &id) const;
	QJsonObject packet(const QString &kind) const;
	QPointer<CollabSession> m_session;
	Phase m_phase = Phase::Idle;
	bool m_localApproved = false;
	QString m_id, m_topic, m_context, m_reason, m_partial, m_pendingPartial;
	QList<Participant> m_participants;
	QList<Entry> m_entries;
	int m_rounds = 2, m_turn = -1, m_approvalMs = 120000, m_turnMs = 300000;
	QTimer m_deadline, m_partialTimer;
};
