#pragma once

#include <QSet>
#include <QString>

// Events the user bookmarked in the Log Center, per session, in <logs>/metadata/bookmarks.json.
namespace Log::Bookmarks {

QSet<quint64> load(const QString &root, const QString &session);
void save(const QString &root, const QString &session, const QSet<quint64> &ids);

} // namespace Log::Bookmarks
