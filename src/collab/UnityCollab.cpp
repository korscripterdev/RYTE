#include "collab/UnityCollab.h"
#include "collab/Collab.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUuid>
#include <QtConcurrent>
#include <algorithm>

namespace
{
constexpr qint64 Chunk = 32768;
qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
bool digest(const QString &value)
{
	static const QRegularExpression re("^[a-f0-9]{64}$");
	return value.isEmpty() || re.match(value).hasMatch();
}
bool identifier(const QString &value) { return !QUuid(value).isNull(); }
QJsonObject packet(const char *kind) { return {{"v", 1}, {"kind", QLatin1String(kind)}}; }
} // namespace
UnityCollab::UnityCollab(CollabSession *session, UnityProject::Kind kind)
	: QObject(session), m_kind(kind), m_session(session)
{
	m_poll.setInterval(2000);
	connect(&m_poll, &QTimer::timeout, this, &UnityCollab::maintain);
	connect(session, &CollabSession::unityMessage, this, &UnityCollab::receive);
	connect(session, &CollabSession::sessionClosed, this, &UnityCollab::stop);
	connect(session, &CollabSession::peersChanged, this, [this] {
		if (!isHost())
			return;
		QSet<QString> peers{"host"};
		for (const auto &p : m_session->admittedPeers())
			peers.insert(p.id);
		for (auto it = m_locks.begin(); it != m_locks.end();)
			if (!peers.contains(it->owner))
				it = m_locks.erase(it);
			else
				++it;
		for (const auto &id : QSet<QString>(m_clients))
			if (!peers.contains(id)) {
				m_clients.remove(id);
				m_clientNonce.remove(id);
				m_in.remove(id);
				m_out.remove(id);
			}
		broadcastLocks();
		emit changed();
	});
	connect(&m_scan, &QFutureWatcher<UnityProject::Snapshot>::finished, this, [this] {
		if (!m_enabled) {
			emit changed();
			return;
		}
		if (m_blocked) {
			emit changed();
			return;
		}
		if (m_scanningEpoch != m_epoch) {
			refresh();
			return;
		}
		const auto result = m_scan.result();
		if (!result.error.isEmpty()) {
			m_status = result.error;
			emit changed();
			return;
		}
		if (!m_version.isEmpty() && result.version != m_version) {
			m_status = "version-mismatch";
			m_auto = false;
			m_blocked = true;
			emit changed();
			return;
		}
		m_local = result;
		if (isHost()) {
			m_version = result.version;
			advertise();
		} else
			reconcile();
		if (m_blocked) {
			emit changed();
			return;
		}
		m_status = isHost() || m_ready ? "ready" : "waiting-for-host";
		emit changed();
		pump();
	});
}
bool UnityCollab::isHost() const { return m_session && m_session->isHost(); }
bool UnityCollab::configure(const QString &root, QString *error)
{
	const auto fail = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	if (!m_session || !m_session->isActive() || m_session->myId().isEmpty())
		return fail("join-first");
	if (busy())
		return fail("busy");
	const auto canonical = QFileInfo(root).canonicalFilePath();
	if (canonical.isEmpty() || !QFileInfo(canonical).isDir())
		return fail("invalid-folder");
	const auto editor = UnityProject::version(canonical, m_kind);
	if (isHost() && (editor.isEmpty() || canonical != QFileInfo(m_session->root()).canonicalFilePath()))
		return fail("open-host-project");
	if (!isHost() && editor.isEmpty()) {
		auto entries = QDir(canonical).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
		entries.removeAll(".DS_Store");
		if (!entries.isEmpty())
			return fail("empty-or-unity-folder");
	}
	stop();
	m_nonce = QUuid::createUuid().toString(QUuid::WithoutBraces);
	m_root = canonical;
	m_descriptor = UnityProject::descriptor(canonical, m_kind);
	m_version = editor;
	m_enabled = true;
	if (isHost())
		m_session->setDocumentFilter([this](const QString &path) {
			return UnityProject::liveText(path, m_kind) && UnityProject::portablePath(path, m_kind) &&
				   !UnityProject::safePath(m_root, path, m_kind).isEmpty();
		});
	m_status = isHost() ? "scanning" : "waiting-for-host";
	m_poll.start();
	if (isHost() || !editor.isEmpty())
		refresh();
	if (!isHost()) {
		auto message = packet("hello");
		message["editor"] = editor;
		send("host", message);
	}
	emit changed();
	return true;
}
void UnityCollab::stop()
{
	if (m_enabled && m_session && m_session->isActive()) {
		if (isHost()) {
			auto message = packet("disabled");
			for (const auto &peer : m_clients)
				send(peer, message);
		} else
			send("host", packet("bye"));
	}
	++m_epoch;
	m_enabled = m_auto = m_ready = m_blocked = false;
	if (m_session)
		m_session->setDocumentFilter({});
	m_poll.stop();
	m_in.clear();
	m_out.clear();
	m_queue.clear();
	m_clients.clear();
	m_clientNonce.clear();
	m_locks.clear();
	m_ownLocks.clear();
	m_conflicts.clear();
	m_base.clear();
	m_remote.clear();
	m_local = {};
	m_version.clear();
	m_status = "stopped";
	emit changed();
}
bool UnityCollab::send(const QString &peer, QJsonObject message)
{
	message["engine"] = UnityProject::engineName(m_kind);
	message["client"] = isHost() ? m_clientNonce.value(peer) : m_nonce;
	return m_session && m_session->sendUnityMessage(message, peer);
}
void UnityCollab::refresh() { beginScan(true); }
void UnityCollab::beginScan(bool full)
{
	if (!m_enabled || m_blocked || !m_session || !m_session->isActive() || m_scan.isRunning() ||
		!m_in.isEmpty())
		return;
	if (UnityProject::version(m_root, m_kind).isEmpty())
		return;
	m_scanningEpoch = m_epoch;
	m_status = "scanning";
	m_scan.setFuture(QtConcurrent::run([root = m_root,
										previous = full ? QMap<QString, UnityProject::File>() : m_local.files,
										kind = m_kind] { return UnityProject::scan(root, previous, kind); }));
	emit changed();
}
void UnityCollab::synchronize()
{
	if (!m_enabled)
		return;
	m_auto = true;
	if (!isHost()) {
		auto message = packet("hello");
		message["editor"] = m_version;
		send("host", message);
		reconcile();
		pump();
	}
	refresh();
}
QMap<QString, QString> UnityCollab::reservations() const
{
	QMap<QString, QString> result;
	for (auto it = m_locks.cbegin(); it != m_locks.cend(); ++it)
		if (it->until > now())
			result[it.key()] = it->owner;
	return result;
}
QString UnityCollab::ownerName(const QString &id) const
{
	if (!m_session)
		return {};
	if (id == m_session->myId())
		return m_session->myName();
	for (const auto &peer : m_session->admittedPeers())
		if (peer.id == id)
			return peer.name;
	return {};
}
bool UnityCollab::canAttachText(const QString &path, const QString &text)
{
	if (!m_enabled)
		return true;
	if (!UnityProject::liveText(path, m_kind) || UnityProject::safePath(m_root, path, m_kind).isEmpty())
		return false;
	if (m_kind == UnityProject::Kind::Unity &&
		!QFileInfo::exists(UnityProject::safePath(m_root, path + ".meta", m_kind))) {
		m_status = "initial-sync-first";
		emit changed();
		return false;
	}
	QString issue;
	const auto current = UnityProject::hash(m_root, path, &issue, m_kind);
	QFile file(UnityProject::safePath(m_root, path, m_kind));
	if (issue.isEmpty() && file.open(QIODevice::ReadOnly)) {
		auto local = QString::fromUtf8(file.readAll());
		local.replace("\r\n", "\n");
		auto remote = text;
		remote.replace("\r\n", "\n");
		if (local == remote || (!m_conflicts.contains(path) && current == m_base.value(path)))
			return true;
	}
	m_conflicts.insert(path);
	m_status = "conflict";
	emit changed();
	return false;
}
QStringList UnityCollab::members(const QString &asset) const
{
	QStringList result;
	for (const auto &path : UnityProject::candidates(asset, m_kind))
		if (m_local.files.contains(path) || m_remote.contains(path) || m_base.contains(path))
			result << path;
	return result;
}
QJsonObject UnityCollab::bases(const QString &asset, bool current) const
{
	QJsonObject result;
	for (const auto &path : members(asset))
		result[path] = current ? UnityProject::hash(m_root, path, nullptr, m_kind) : m_base.value(path);
	return result;
}
void UnityCollab::advertise(const QString &peer)
{
	if (!m_enabled || !isHost() || m_version.isEmpty() || !m_local.files.contains(descriptor()))
		return;
	auto message = packet("manifest");
	message["editor"] = m_version;
	QJsonObject files;
	for (auto it = m_local.files.cbegin(); it != m_local.files.cend(); ++it)
		files[it.key()] = QJsonObject{{"hash", it->hash}, {"size", double(it->size)}};
	message["files"] = files;
	if (!peer.isEmpty())
		send(peer, message);
	else
		for (const auto &id : m_clients)
			send(id, message);
}
void UnityCollab::reconcile()
{
	if (isHost() || !m_ready || m_scan.isRunning())
		return;
	QMap<QString, QString> spellings;
	for (const auto &files : {m_remote, m_local.files})
		for (auto it = files.cbegin(); it != files.cend(); ++it) {
			QString prefix;
			for (const auto &part : it.key().split('/')) {
				prefix = prefix.isEmpty() ? part : prefix + '/' + part;
				const auto folded = prefix.toCaseFolded();
				if (spellings.contains(folded) && spellings.value(folded) != prefix) {
					m_status = "case-collision: " + prefix;
					m_blocked = true;
					m_queue.clear();
					return;
				}
				spellings[folded] = prefix;
			}
		}
	QSet<QString> groups;
	for (const auto &path : m_remote.keys())
		groups.insert(UnityProject::group(path, m_kind));
	for (const auto &path : m_base.keys())
		groups.insert(UnityProject::group(path, m_kind));
	auto ordered = groups.values();
	ordered.sort();
	ordered.removeAll(descriptor());
	ordered.prepend(descriptor());
	for (const auto &asset : ordered) {
		bool localChanged = false, remoteChanged = false, equal = true;
		for (const auto &path : members(asset)) {
			const auto local = m_local.files.value(path).hash, remote = m_remote.value(path).hash;
			equal &= local == remote;
			localChanged |= local != m_base.value(path);
			remoteChanged |= remote != m_base.value(path);
		}
		if (equal) {
			for (const auto &path : members(asset))
				m_base[path] = m_remote.value(path).hash;
			m_conflicts.remove(asset);
		} else if (localChanged && remoteChanged)
			m_conflicts.insert(asset);
		else if (remoteChanged && needsLock(asset) && reservations().value(asset) == m_session->myId()) {
			// Unity can have an unsaved scene in memory. A local reservation must
			// not advance its base behind the editor by auto-pulling a host save.
			m_conflicts.insert(asset);
		} else if (m_auto && remoteChanged && !localChanged && !m_queue.contains(asset) && m_in.isEmpty() &&
				   m_out.isEmpty())
			m_queue.enqueue(asset);
	}
}
void UnityCollab::pump()
{
	if (!m_enabled || m_blocked || isHost() || m_scan.isRunning() || !m_in.isEmpty() || !m_out.isEmpty() ||
		m_queue.isEmpty())
		return;
	pull(m_queue.dequeue());
}
bool UnityCollab::pull(const QString &asset, bool discardLocal)
{
	if (!m_enabled || m_blocked || isHost() || !m_ready || !m_in.isEmpty() || !m_out.isEmpty() ||
		!UnityProject::portablePath(asset, m_kind))
		return false;
	if (!discardLocal && m_conflicts.contains(asset))
		return false;
	auto message = packet("pull");
	message["asset"] = asset;
	message["base"] = bases(asset, discardLocal);
	m_status = "receiving";
	// A pending pull is an authorization for precisely this asset and these base hashes.
	Transfer pending;
	pending.explicitPull = discardLocal;
	pending.asset = asset;
	pending.peer = "host";
	pending.deadline = now() + 30000;
	const auto expected = message["base"].toObject();
	for (auto it = expected.begin(); it != expected.end(); ++it) {
		UnityProject::Staged file;
		file.path = it.key();
		file.base = it.value().toString();
		pending.files << file;
	}
	m_in["host"] = pending;
	if (!send("host", message)) {
		m_in.remove("host");
		m_status = "connection-busy";
		return false;
	}
	emit changed();
	return true;
}
bool UnityCollab::publish(const QString &asset, bool replaceRemote)
{
	if (!m_enabled || m_blocked || !UnityProject::portablePath(asset, m_kind) || !m_in.isEmpty() ||
		!m_out.isEmpty())
		return false;
	if (isHost()) {
		refresh();
		return true;
	}
	if (!m_ready)
		return false;
	if (needsLock(asset) && reservations().value(asset) != m_session->myId()) {
		m_status = "reserve-first";
		emit changed();
		return false;
	}
	QJsonObject base;
	for (const auto &path : members(asset))
		base[path] = replaceRemote ? m_remote.value(path).hash : m_base.value(path);
	// New local files may not yet have appeared in a background scan.
	for (const auto &path : UnityProject::candidates(asset, m_kind))
		if (!UnityProject::hash(m_root, path, nullptr, m_kind).isEmpty() && !base.contains(path))
			base[path] = "";
	offer("host", asset, base);
	return m_out.contains("host");
}
void UnityCollab::reserve(const QString &asset, bool release)
{
	if (!m_enabled || m_blocked || !UnityProject::portablePath(asset, m_kind))
		return;
	auto message = packet(release ? "unlock" : "lock");
	message["asset"] = asset;
	if (isHost())
		receive("host", message);
	else
		send("host", message);
}
void UnityCollab::broadcastLocks()
{
	if (!isHost())
		return;
	auto message = packet("locks");
	QJsonObject owners;
	for (auto it = m_locks.cbegin(); it != m_locks.cend(); ++it)
		if (it->until > now())
			owners[it.key()] = it->owner;
	message["owners"] = owners;
	for (const auto &id : m_clients)
		send(id, message);
}
void UnityCollab::maintain()
{
	if (!m_enabled || m_blocked)
		return;
	for (const auto &peer : m_in.keys())
		if (m_in[peer].deadline < now()) {
			m_in.remove(peer);
			m_status = "transfer-timeout";
			emit changed();
		}
	for (const auto &peer : m_out.keys())
		if (m_out[peer].deadline < now()) {
			m_out.remove(peer);
			m_status = "transfer-timeout";
			emit changed();
		}
	if (isHost()) {
		for (auto it = m_locks.begin(); it != m_locks.end();)
			if (it->until < now())
				it = m_locks.erase(it);
			else {
				if (it->owner == "host")
					it->until = now() + 120000;
				++it;
			}
		broadcastLocks();
	} else {
		if (!m_ready) {
			auto message = packet("hello");
			message["editor"] = m_version;
			send("host", message);
		}
		for (const auto &asset : m_ownLocks) {
			auto message = packet("lock");
			message["asset"] = asset;
			send("host", message);
		}
	}
	if (!busy())
		beginScan(false);
	pump();
}
void UnityCollab::reject(const QString &peer, const QString &id, const QString &why)
{
	if (!id.isEmpty() && m_in.contains(peer) && (m_in[peer].id.isEmpty() || m_in[peer].id == id))
		m_in.remove(peer);
	auto message = packet("error");
	message["id"] = id;
	message["reason"] = why.section(':', 0, 0).left(80);
	send(peer, message);
	m_status = why;
	emit changed();
}
void UnityCollab::offer(const QString &peer, const QString &asset, const QJsonObject &base)
{
	if (m_out.contains(peer) || !UnityProject::portablePath(asset, m_kind) ||
		base.size() > (m_kind == UnityProject::Kind::Unreal ? 4 : 2)) {
		reject(peer, {}, "busy-or-invalid");
		return;
	}
	Transfer transfer;
	transfer.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	transfer.peer = peer;
	transfer.asset = asset;
	transfer.deadline = now() + 30000;
	QSet<QString> paths;
	for (auto it = base.begin(); it != base.end(); ++it)
		paths.insert(it.key());
	for (const auto &path : UnityProject::candidates(asset, m_kind))
		if (QFileInfo(UnityProject::safePath(m_root, path, m_kind)).isFile())
			paths.insert(path);
	QJsonArray files;
	for (const auto &path : paths) {
		if (UnityProject::group(path, m_kind) != asset || !UnityProject::portablePath(path, m_kind) ||
			!digest(base.value(path).toString())) {
			reject(peer, {}, "invalid-group");
			return;
		}
		UnityProject::Staged file;
		file.path = path;
		file.base = base.value(path).toString();
		QString issue;
		file.hash = UnityProject::hash(m_root, path, &issue, m_kind);
		if (!issue.isEmpty()) {
			reject(peer, {}, issue);
			return;
		}
		file.removed = file.hash.isEmpty();
		file.size = file.removed ? 0 : QFileInfo(UnityProject::safePath(m_root, path, m_kind)).size();
		transfer.files << file;
	}
	if (transfer.files.isEmpty() || transfer.files.size() > (m_kind == UnityProject::Kind::Unreal ? 4 : 2)) {
		reject(peer, {}, "invalid-group");
		return;
	}
	std::stable_sort(transfer.files.begin(), transfer.files.end(), [](const auto &a, const auto &b) {
		return a.path.endsWith(".meta") > b.path.endsWith(".meta");
	});
	for (const auto &file : transfer.files)
		files.append(QJsonObject{{"path", file.path},
								 {"hash", file.hash},
								 {"base", file.base},
								 {"size", double(file.size)},
								 {"removed", file.removed}});
	m_out[peer] = transfer;
	m_status = "sending";
	auto message = packet("offer");
	message["id"] = transfer.id;
	message["asset"] = asset;
	message["files"] = files;
	if (!send(peer, message)) {
		m_out.remove(peer);
		m_status = "connection-busy";
	}
	emit changed();
}
void UnityCollab::receive(const QString &peer, const QJsonObject &message)
{
	if (!m_enabled || message.value("v").toInt() != 1 || !m_session)
		return;
	const auto kind = message.value("kind").toString(), id = message.value("id").toString(),
			   asset = message.value("asset").toString();
	if (!isHost() && peer != "host")
		return;
	const auto client = message.value("client").toString();
	if (!isHost() && client != m_nonce)
		return;
	const auto engine = message.value("engine").toString("unity");
	if (engine != UnityProject::engineName(m_kind)) {
		if (!isHost()) {
			m_status = "engine-mismatch";
			m_blocked = true;
			emit changed();
		} else if (kind == "hello" && identifier(client)) {
			m_clientNonce[peer] = client;
			reject(peer, {}, "engine-mismatch");
		}
		return;
	}
	if (kind == "hello" && isHost()) {
		if (!identifier(client))
			return;
		if (m_clientNonce.value(peer) != client) {
			m_in.remove(peer);
			m_out.remove(peer);
			for (auto it = m_locks.begin(); it != m_locks.end();)
				if (it->owner == peer)
					it = m_locks.erase(it);
				else
					++it;
			m_clientNonce[peer] = client;
		}
		const auto editor = message.value("editor").toString();
		if (!editor.isEmpty() && !m_version.isEmpty() && editor != m_version) {
			reject(peer, {}, "version-mismatch");
			return;
		}
		m_clients.insert(peer);
		advertise(peer);
		broadcastLocks();
		return;
	}
	if (isHost() && peer != "host" && !m_clients.contains(peer))
		return;
	if (isHost() && peer != "host" && client != m_clientNonce.value(peer))
		return;
	if (kind == "bye" && isHost()) {
		m_clients.remove(peer);
		m_clientNonce.remove(peer);
		m_in.remove(peer);
		m_out.remove(peer);
		for (auto it = m_locks.begin(); it != m_locks.end();)
			if (it->owner == peer)
				it = m_locks.erase(it);
			else
				++it;
		broadcastLocks();
		emit changed();
		return;
	}
	if (kind == "disabled" && !isHost()) {
		stop();
		return;
	}
	if (kind == "manifest" && !isHost()) {
		const auto editor = message.value("editor").toString();
		const auto files = message.value("files").toObject();
		if (editor.isEmpty() || editor.size() > 80 || files.size() > UnityProject::MaxFiles ||
			(!m_version.isEmpty() && editor != m_version)) {
			m_status = "version-mismatch";
			m_blocked = true;
			emit changed();
			return;
		}
		QMap<QString, UnityProject::File> remote;
		QSet<QString> names;
		QMap<QString, QString> spellings;
		qint64 total = 0;
		for (auto it = files.begin(); it != files.end(); ++it) {
			const auto file = it.value().toObject();
			const auto hash = file.value("hash").toString();
			const auto amount = file.value("size").toDouble(-1);
			if (!UnityProject::portablePath(it.key(), m_kind) || names.contains(it.key().toCaseFolded()) ||
				hash.isEmpty() || !digest(hash) || amount < 0 || amount > UnityProject::MaxFile ||
				amount != qint64(amount)) {
				m_status = "invalid-manifest";
				emit changed();
				return;
			}
			QString prefix;
			for (const auto &part : it.key().split('/')) {
				prefix = prefix.isEmpty() ? part : prefix + '/' + part;
				const auto folded = prefix.toCaseFolded();
				if (spellings.contains(folded) && spellings.value(folded) != prefix) {
					m_status = "case-collision";
					emit changed();
					return;
				}
				spellings[folded] = prefix;
			}
			names.insert(it.key().toCaseFolded());
			total += qint64(amount);
			remote[it.key()] = {hash, qint64(amount)};
		}
		QStringList descriptors;
		for (const auto &path : remote.keys())
			if (!path.contains('/') && path.endsWith(".uproject"))
				descriptors << path;
		// Unity and Godot have a fixed descriptor path; Unreal's is the single .uproject.
		const bool fixedDescriptor = m_kind != UnityProject::Kind::Unreal;
		if (total > UnityProject::MaxProject ||
			(fixedDescriptor
				 ? !remote.contains(descriptor())
				 : descriptors.size() != 1 ||
					   (!m_descriptor.isEmpty() && descriptors.first() != m_descriptor))) {
			m_status = "invalid-manifest";
			emit changed();
			return;
		}
		for (auto it = remote.cbegin(); it != remote.cend(); ++it)
			if (m_kind == UnityProject::Kind::Unity && it.key().startsWith("Assets/") &&
				!it.key().endsWith(".meta") && !remote.contains(it.key() + ".meta")) {
				m_status = "missing-meta";
				emit changed();
				return;
			}
		if (m_kind == UnityProject::Kind::Unreal)
			m_descriptor = descriptors.first();
		m_version = editor;
		m_remote = remote;
		m_ready = true;
		reconcile();
		if (m_blocked) {
			emit changed();
			return;
		}
		if (!m_conflicts.isEmpty())
			m_status = "conflict";
		else if (m_local.files.isEmpty() && !m_auto)
			m_status = "sync-required";
		pump();
		emit changed();
		return;
	}
	if ((kind == "lock" || kind == "unlock") && isHost()) {
		if (!UnityProject::portablePath(asset, m_kind))
			return;
		auto lease = m_locks.value(asset);
		if (kind == "unlock") {
			if (lease.owner == peer)
				m_locks.remove(asset);
		} else if (lease.owner == peer || lease.owner.isEmpty() || lease.until < now())
			m_locks[asset] = {peer, now() + 120000};
		broadcastLocks();
		emit changed();
		return;
	}
	if (kind == "locks" && !isHost()) {
		const auto owners = message.value("owners").toObject();
		if (owners.size() > UnityProject::MaxFiles)
			return;
		m_locks.clear();
		m_ownLocks.clear();
		for (auto it = owners.begin(); it != owners.end(); ++it)
			if (UnityProject::portablePath(it.key(), m_kind) && it.value().isString() &&
				it.value().toString().size() <= 80) {
				m_locks[it.key()] = {it.value().toString(), now() + 120000};
				if (it.value().toString() == m_session->myId())
					m_ownLocks.insert(it.key());
			}
		emit changed();
		return;
	}
	if (kind == "pull" && isHost()) {
		const auto base = message.value("base").toObject();
		for (auto it = base.begin(); it != base.end(); ++it)
			if (UnityProject::group(it.key(), m_kind) != asset || !digest(it.value().toString())) {
				reject(peer, {}, "invalid-group");
				return;
			}
		offer(peer, asset, base);
		return;
	}
	if (kind == "offer") {
		const auto files = message.value("files").toArray();
		if (!identifier(id) || !UnityProject::portablePath(asset, m_kind) || files.isEmpty() ||
			files.size() > (m_kind == UnityProject::Kind::Unreal ? 4 : 2)) {
			reject(peer, id, "invalid-group");
			return;
		}
		QMap<QString, QString> permitted;
		if (isHost()) {
			if (m_in.contains(peer)) {
				reject(peer, id, "busy");
				return;
			}
			if (needsLock(asset) && reservations().value(asset) != peer) {
				reject(peer, id, "reserve-first");
				return;
			}
			for (const auto &path : members(asset))
				permitted[path] = {};
		} else {
			if (!m_in.contains(peer) || !m_in[peer].id.isEmpty() || m_in[peer].asset != asset)
				return;
			for (const auto &file : m_in[peer].files)
				permitted[file.path] = file.base;
		}
		Transfer transfer;
		if (!isHost())
			transfer.explicitPull = m_in[peer].explicitPull;
		transfer.id = id;
		transfer.asset = asset;
		transfer.peer = peer;
		transfer.deadline = now() + 30000;
		transfer.staging = std::make_shared<QTemporaryDir>();
		if (!transfer.staging->isValid()) {
			reject(peer, id, "staging-failed");
			return;
		}
		QSet<QString> paths;
		for (const auto &value : files) {
			const auto row = value.toObject();
			UnityProject::Staged file;
			file.path = row.value("path").toString();
			file.hash = row.value("hash").toString();
			file.base = row.value("base").toString();
			file.removed = row.value("removed").toBool();
			const auto amount = row.value("size").toDouble(-1);
			if (!UnityProject::portablePath(file.path, m_kind) ||
				UnityProject::group(file.path, m_kind) != asset || paths.contains(file.path) ||
				!digest(file.hash) || !digest(file.base) || file.removed != file.hash.isEmpty() ||
				amount < 0 || amount > UnityProject::MaxFile || amount != qint64(amount) ||
				(!isHost() && file.base != permitted.value(file.path))) {
				reject(peer, id, "invalid-group");
				return;
			}
			file.size = qint64(amount);
			if (file.removed && file.size != 0) {
				reject(peer, id, "invalid-group");
				return;
			}
			QString issue;
			const auto existing = UnityProject::hash(m_root, file.path, &issue, m_kind);
			if (!issue.isEmpty() || existing != file.base || (unsaved && unsaved(file.path))) {
				m_conflicts.insert(asset);
				reject(peer, id, "conflict");
				if (!isHost())
					m_in.remove(peer);
				return;
			}
			file.source = QDir(transfer.staging->path()).filePath(file.path);
			QDir().mkpath(QFileInfo(file.source).absolutePath());
			if (!file.removed) {
				QFile out(file.source);
				if (!out.open(QIODevice::WriteOnly)) {
					reject(peer, id, "staging-failed");
					return;
				}
			}
			paths.insert(file.path);
			transfer.files << file;
		}
		for (const auto &path : permitted.keys())
			if (!paths.contains(path)) {
				reject(peer, id, "incomplete-group");
				return;
			}
		if (m_kind == UnityProject::Kind::Unity && asset.startsWith("Assets/") && paths.contains(asset) &&
			!transfer.files[paths.size() > 1 && transfer.files[0].path != asset ? 1 : 0].removed &&
			!paths.contains(asset + ".meta")) {
			reject(peer, id, "missing-meta");
			return;
		}
		m_in[peer] = transfer;
		auto want = packet("want");
		want["id"] = id;
		want["index"] = 0;
		want["offset"] = 0;
		send(peer, want);
		m_status = "receiving";
		emit changed();
		return;
	}
	if (kind == "want" && m_out.contains(peer) && m_out[peer].id == id) {
		auto &transfer = m_out[peer];
		const int index = message.value("index").toInt(-1);
		const auto offset = message.value("offset").toDouble(-1);
		if (index != transfer.index || offset != transfer.offset || index >= transfer.files.size())
			return;
		const auto file = transfer.files[index];
		QByteArray data;
		if (!file.removed) {
			QFile source(UnityProject::safePath(m_root, file.path, m_kind));
			if (!source.open(QIODevice::ReadOnly) || !source.seek(transfer.offset)) {
				reject(peer, id, "read-failed");
				m_out.remove(peer);
				return;
			}
			data = source.read(qMin(Chunk, file.size - transfer.offset));
			if (data.isEmpty() && transfer.offset < file.size) {
				reject(peer, id, "source-changed");
				m_out.remove(peer);
				return;
			}
		}
		auto response = packet("data");
		response["id"] = id;
		response["index"] = index;
		response["offset"] = offset;
		response["bytes"] = QString::fromLatin1(data.toBase64());
		transfer.offset += data.size();
		if (transfer.offset == file.size) {
			++transfer.index;
			transfer.offset = 0;
		}
		transfer.deadline = now() + 30000;
		QTimer::singleShot(5, this, [this, peer, id, response] {
			if (m_enabled && m_out.contains(peer) && m_out[peer].id == id)
				send(peer, response);
		});
		return;
	}
	if (kind == "data" && m_in.contains(peer) && m_in[peer].id == id) {
		auto &transfer = m_in[peer];
		const int index = message.value("index").toInt(-1);
		const auto offset = message.value("offset").toDouble(-1);
		const auto encoded = message.value("bytes").toString().toLatin1();
		if (index != transfer.index || offset != transfer.offset || index >= transfer.files.size() ||
			encoded.size() > 45000)
			return;
		const auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
		if (!decoded || decoded.decoded.size() > Chunk)
			return;
		auto &file = transfer.files[index];
		const auto &data = decoded.decoded;
		if (transfer.offset + data.size() > file.size || (data.isEmpty() && transfer.offset < file.size))
			return;
		if (!file.removed) {
			QFile out(file.source);
			if (!out.open(QIODevice::WriteOnly | QIODevice::Append) || out.write(data) != data.size()) {
				reject(peer, id, "write-failed");
				m_in.remove(peer);
				return;
			}
		}
		transfer.offset += data.size();
		transfer.deadline = now() + 30000;
		if (transfer.offset == file.size) {
			++transfer.index;
			transfer.offset = 0;
		}
		if (transfer.index == transfer.files.size()) {
			finishIncoming(peer);
			return;
		}
		auto want = packet("want");
		want["id"] = id;
		want["index"] = transfer.index;
		want["offset"] = double(transfer.offset);
		send(peer, want);
		return;
	}
	if (kind == "done" && m_out.contains(peer) && m_out[peer].id == id) {
		const auto transfer = m_out.take(peer);
		if (!isHost())
			for (const auto &file : transfer.files)
				m_base[file.path] = file.hash;
		m_conflicts.remove(transfer.asset);
		m_status = "ready";
		refresh();
		emit changed();
		return;
	}
	if (kind == "error") {
		QString failedAsset;
		if (m_out.contains(peer) && (id.isEmpty() || m_out[peer].id == id))
			failedAsset = m_out.take(peer).asset;
		if (m_in.contains(peer) && (id.isEmpty() || m_in[peer].id == id || m_in[peer].id.isEmpty()))
			failedAsset = m_in.take(peer).asset;
		m_status = message.value("reason").toString().left(120);
		if (m_status == "version-mismatch") {
			m_blocked = true;
			m_ready = false;
		}
		if (m_status == "conflict" && !failedAsset.isEmpty())
			m_conflicts.insert(failedAsset);
		m_auto = false;
		m_queue.clear();
		emit changed();
		return;
	}
}
void UnityCollab::finishIncoming(const QString &peer)
{
	const auto transfer = m_in.take(peer);
	QString error;
	if (!isHost() && !transfer.explicitPull && needsLock(transfer.asset) &&
		reservations().value(transfer.asset) == m_session->myId())
		error = "conflict";
	if (isHost() && needsLock(transfer.asset) && reservations().value(transfer.asset) != peer)
		error = "reserve-first";
	for (const auto &file : transfer.files)
		if (unsaved && unsaved(file.path))
			error = "conflict";
	if (transfer.asset == descriptor() &&
		UnityProject::version(transfer.staging->path(), m_kind) != m_version)
		error = "version-mismatch";
	if (m_kind == UnityProject::Kind::Unity && transfer.asset == "Packages/manifest.json") {
		QString packageSource;
		for (const auto &entry : transfer.files)
			if (entry.path == transfer.asset)
				packageSource = entry.source;
		QFile file(packageSource);
		if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
			error = "invalid-packages";
		else {
			QJsonParseError parse;
			const auto doc = QJsonDocument::fromJson(file.readAll(), &parse);
			if (parse.error != QJsonParseError::NoError || !doc.isObject())
				error = "invalid-packages";
			const auto dependencies = doc.object().value("dependencies").toObject();
			for (auto it = dependencies.begin(); it != dependencies.end(); ++it)
				if (it.value().toString().startsWith("file:"))
					error = "local-package";
		}
	}
	if (error.isEmpty())
		UnityProject::apply(m_root, transfer.files, &error, m_kind);
	if (!error.isEmpty()) {
		m_conflicts.insert(transfer.asset);
		reject(peer, transfer.id, error);
		return;
	}
	QStringList paths;
	for (const auto &file : transfer.files) {
		paths << file.path;
		m_base[file.path] = file.hash;
		if (file.removed)
			m_local.files.remove(file.path);
		else
			m_local.files[file.path] = {file.hash, file.size};
	}
	m_conflicts.remove(transfer.asset);
	m_status = "ready";
	++m_epoch;
	auto response = packet("done");
	response["id"] = transfer.id;
	send(peer, response);
	emit applied(paths);
	emit changed();
	if (isHost()) {
		advertise();
		refresh();
	} else {
		reconcile();
		pump();
		if (m_in.isEmpty() && m_queue.isEmpty())
			refresh();
	}
}

QString UnityCollab::descriptor() const
{
	if (m_kind == UnityProject::Kind::Unity)
		return QStringLiteral("ProjectSettings/ProjectVersion.txt");
	if (m_kind == UnityProject::Kind::Godot)
		return QStringLiteral("project.godot");
	return m_descriptor;
}
