#include "extensions/ExtensionLog.h"

#include "log/Log.h"
#include "log/LogCategories.h"

#include <QHash>
#include <QMetaObject>
#include <QTimer>

#include <mutex>

namespace {

constexpr int kMaxPending = 2000;		// events waiting for the extension host
constexpr int kMaxMessage = 64 * 1024;	// characters of one message
constexpr int kBatchDelayMs = 200;
const QLatin1String kFromListener("fromLogListener");

Log::Level levelOf(const QString &name)
{
	Log::Level level = Log::Level::Info;
	if (name.compare(QLatin1String("log"), Qt::CaseInsensitive) != 0) Log::levelFromName(name, &level);
	return level;
}

QJsonObject toJs(const Log::Event &e)
{
	QJsonObject o { { "id", QString::number(e.id) }, { "time", double(e.utcMs) }, { "level", QString::fromLatin1(Log::levelName(e.level)).toLower() },
		{ "category", e.category }, { "message", e.message } };
	if (!e.module.isEmpty()) o.insert(QStringLiteral("module"), e.module);
	if (!e.studio.isEmpty()) o.insert(QStringLiteral("studio"), e.studio);
	if (!e.data.isEmpty()) o.insert(QStringLiteral("data"), e.data);
	if (!e.errorCode.isEmpty()) o.insert(QStringLiteral("code"), e.errorCode);
	if (!e.traceId.isEmpty()) o.insert(QStringLiteral("traceId"), e.traceId);
	return o;
}

} // namespace

// Shared with the engine's listener, which runs on the log writer thread and may still run once
// after unsubscribe(): it only touches this, under the lock.
struct ExtensionLog::State {
	std::mutex lock;
	QJsonArray pending;
	int dropped = 0;
	bool scheduled = false;
	ExtensionLog *owner = nullptr; // cleared when the ExtensionLog goes
};

ExtensionLog::ExtensionLog(Deliver deliver, QObject *parent)
	: QObject(parent)
	, m_state(std::make_shared<State>())
	, m_deliver(std::move(deliver))
{
	m_state->owner = this;
}

ExtensionLog::~ExtensionLog()
{
	if (m_subscription >= 0) Log::unsubscribe(m_subscription);
	std::lock_guard<std::mutex> lock(m_state->lock);
	m_state->owner = nullptr;
}

bool ExtensionLog::handle(const QString &method, const QJsonObject &params, const QString &extension, QJsonValue *result, QString *error)
{
	if (!method.startsWith(QLatin1String("ryte/log/"))) return false;
	const QString what = method.mid(9);
	if (what == QLatin1String("write")) {
		const Log::Level level = levelOf(params.value(QStringLiteral("level")).toString());
		QString category = params.value(QStringLiteral("category")).toString();
		if (category.isEmpty()) {
			category = QStringLiteral("Extension");
		} else if (!Log::Categories::contains(category) && !Log::registerCategory(category, QString(), extension)) {
			*error = tr("\"%1\" isn't a valid category name (letters, digits, . _ -)").arg(category);
			return true;
		}
		if (!Log::enabled(level, category)) {
			*result = QStringLiteral("0");
			return true;
		}
		Log::Fields f;
		f.module = extension.isEmpty() ? QStringLiteral("extension-host") : extension;
		f.data = params.value(QStringLiteral("data")).toObject();
		if (params.value(QStringLiteral("fromLogListener")).toBool()) f.data.insert(kFromListener, true);
		f.errorCode = params.value(QStringLiteral("code")).toString().left(128);
		for (const QJsonValue &v : params.value(QStringLiteral("stack")).toArray()) {
			if (f.stack.size() < 64) f.stack << v.toString().left(1024);
		}
		const QByteArray file = params.value(QStringLiteral("file")).toString().toUtf8();
		const QByteArray function = params.value(QStringLiteral("function")).toString().toUtf8();
		f.source = Log::Source { file.isEmpty() ? nullptr : file.constData(), params.value(QStringLiteral("line")).toInt(), function.isEmpty() ? nullptr : function.constData() };
		const quint64 id = Log::write(level, category, params.value(QStringLiteral("message")).toString().left(kMaxMessage), f);
		*result = QString::number(id);
		return true;
	}
	if (what == QLatin1String("registerCategory")) {
		const QString name = params.value(QStringLiteral("name")).toString();
		if (!Log::registerCategory(name, params.value(QStringLiteral("description")).toString().left(200), extension)) {
			*error = tr("The category \"%1\" is taken or isn't a valid name (letters, digits, . _ -, up to 64)").arg(name);
			return true;
		}
		*result = true;
		return true;
	}
	if (what == QLatin1String("level")) {
		const QString category = params.value(QStringLiteral("category")).toString();
		*result = QString::fromLatin1(Log::levelName(category.isEmpty() ? Log::level() : Log::levelFor(category))).toLower();
		return true;
	}
	if (what == QLatin1String("categories")) {
		QJsonArray list;
		for (const Log::Categories::Category &c : Log::Categories::all()) {
			list.append(QJsonObject { { "name", c.name }, { "description", c.description }, { "owner", c.owner }, { "enabled", c.enabled } });
		}
		*result = list;
		return true;
	}
	if (what == QLatin1String("subscribe")) {
		Listening l;
		l.minimum = int(levelOf(params.value(QStringLiteral("minimum")).toString(QStringLiteral("trace"))));
		for (const QJsonValue &v : params.value(QStringLiteral("categories")).toArray()) l.categories << v.toString();
		m_listeners[extension].insert(params.value(QStringLiteral("id")).toString(), l);
		updateSubscription();
		*result = true;
		return true;
	}
	if (what == QLatin1String("unsubscribe")) {
		auto it = m_listeners.find(extension);
		if (it != m_listeners.end()) {
			it->remove(params.value(QStringLiteral("id")).toString());
			if (it->isEmpty()) m_listeners.erase(it);
		}
		updateSubscription();
		*result = true;
		return true;
	}
	*error = tr("Unknown log request %1").arg(method);
	return true;
}

void ExtensionLog::hostMessage(const QString &level, const QString &extension, const QString &message)
{
	const Log::Level l = levelOf(level);
	if (!Log::enabled(l, "Extension")) return;
	Log::Fields f;
	f.module = extension.isEmpty() ? QStringLiteral("extension-host") : extension;
	Log::write(l, QStringLiteral("Extension"), message.left(kMaxMessage), f);
}

void ExtensionLog::extensionStopped(const QString &extension)
{
	Log::Categories::removeOwner(extension);
	if (m_listeners.remove(extension)) updateSubscription();
}

void ExtensionLog::hostRestarted()
{
	m_listeners.clear();
	updateSubscription();
}

void ExtensionLog::updateSubscription()
{
	if (m_subscription >= 0) {
		Log::unsubscribe(m_subscription);
		m_subscription = -1;
	}
	if (m_listeners.isEmpty()) return;
	int minimum = Log::kLevelCount;
	QStringList categories;
	bool all = false;
	for (const auto &byId : std::as_const(m_listeners)) {
		for (const Listening &l : byId) {
			minimum = qMin(minimum, l.minimum);
			if (l.categories.isEmpty()) all = true;
			categories += l.categories;
		}
	}
	Log::Subscription options;
	options.minimum = Log::Level(qBound(0, minimum, Log::kLevelCount - 1));
	options.categories = all ? QStringList() : categories;
	options.generalOnly = true; // extensions never see the private log
	std::shared_ptr<State> state = m_state;
	m_subscription = Log::subscribe([state](const Log::Event &e) {
		if (e.data.value(kFromListener).toBool()) return; // written by a listener: not sent around again
		std::lock_guard<std::mutex> lock(state->lock);
		if (state->pending.size() >= kMaxPending) {
			++state->dropped;
			return;
		}
		state->pending.append(toJs(e));
		if (state->scheduled || !state->owner) return;
		state->scheduled = true;
		// Dropped with the owner if it is gone before the event loop gets to it.
		ExtensionLog *owner = state->owner;
		QMetaObject::invokeMethod(owner, [owner] { QTimer::singleShot(kBatchDelayMs, owner, &ExtensionLog::deliverPending); }, Qt::QueuedConnection);
	}, options);
}

void ExtensionLog::deliverPending()
{
	QJsonArray events;
	int dropped = 0;
	{
		std::lock_guard<std::mutex> lock(m_state->lock);
		events.swap(m_state->pending);
		dropped = m_state->dropped;
		m_state->dropped = 0;
		m_state->scheduled = false;
	}
	if (!m_listeners.isEmpty() && (!events.isEmpty() || dropped) && m_deliver) m_deliver(events, dropped);
}
