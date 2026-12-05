#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

// The `ryte.log` extension API on RYTE's side: extensions write structured events into the RYTE
// log (category Extension or their own), register categories (removed when the extension stops),
// ask the level in effect, and listen to the general (de-identified) log. Listeners get events in
// batches; events an extension writes from its own listener are not sent back to listeners, so two
// listening extensions can't feed each other forever.
class ExtensionLog : public QObject
{
	Q_OBJECT

public:
	using Deliver = std::function<void(const QJsonArray &events, int dropped)>;
	explicit ExtensionLog(Deliver deliver, QObject *parent = nullptr);
	~ExtensionLog() override;

	// ryte/log/* requests; false when `method` isn't one of them.
	bool handle(const QString &method, const QJsonObject &params, const QString &extension, QJsonValue *result, QString *error);
	// console.* and host messages of an extension (or the host itself when `extension` is empty).
	static void hostMessage(const QString &level, const QString &extension, const QString &message);
	void extensionStopped(const QString &extension);
	void hostRestarted(); // listeners in the old host are gone

private:
	struct Listening {
		int minimum = 0;
		QStringList categories;
	};
	void updateSubscription();
	void deliverPending();

	struct State;
	std::shared_ptr<State> m_state;
	Deliver m_deliver;
	QHash<QString, QHash<QString, Listening>> m_listeners; // extension -> listener id -> options
	int m_subscription = -1;
};
