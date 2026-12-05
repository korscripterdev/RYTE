#include "log/LogBookmarks.h"

#include "log/LogStorage.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace Log::Bookmarks {

namespace {

QString file(const QString &root)
{
	return LogStorage::sub(root, QStringLiteral("metadata/bookmarks.json"));
}

QJsonObject read(const QString &root)
{
	QFile f(file(root));
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

} // namespace

QSet<quint64> load(const QString &root, const QString &session)
{
	QSet<quint64> ids;
	for (const QJsonValue &v : read(root).value(session).toArray()) ids.insert(v.toString().toULongLong());
	return ids;
}

void save(const QString &root, const QString &session, const QSet<quint64> &ids)
{
	QJsonObject all = read(root);
	QList<quint64> sorted(ids.begin(), ids.end());
	std::sort(sorted.begin(), sorted.end());
	QJsonArray list;
	for (quint64 id : sorted) list.append(QString::number(id));
	if (list.isEmpty()) {
		all.remove(session);
	} else {
		all.insert(session, list);
	}
	QDir().mkpath(LogStorage::sub(root, QStringLiteral("metadata")));
	QSaveFile f(file(root));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(all).toJson(QJsonDocument::Indented));
		f.commit();
	}
}

} // namespace Log::Bookmarks
