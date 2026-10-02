#include "core/LocalHistory.h"

#include "core/Settings.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace LocalHistory {

namespace {

QString folderFor(const QString &path)
{
	const QString key = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
	const QByteArray hash = QCryptographicHash::hash(key.toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
#else
	const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
#endif
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/History/") + QString::fromLatin1(hash);
}

QJsonObject readIndex(const QString &folder)
{
	QFile f(folder + QStringLiteral("/entries.json"));
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

void writeIndex(const QString &folder, const QJsonObject &index)
{
	QFile f(folder + QStringLiteral("/entries.json"));
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(index).toJson(QJsonDocument::Indented));
	}
}

} // namespace

Notifier *notifier()
{
	static Notifier n;
	return &n;
}

void record(const QString &path, const QByteArray &contents, const QString &source)
{
	if (!Settings::boolValue("workbench.localHistory.enabled") || path.isEmpty()) {
		return;
	}
	if (contents.size() > qint64(Settings::intValue("workbench.localHistory.maxFileSize")) * 1024) {
		return;
	}
	const QString folder = folderFor(path);
	QDir().mkpath(folder);
	QJsonObject index = readIndex(folder);
	QJsonArray list = index.value(QStringLiteral("entries")).toArray();
	// Saving the same contents again doesn't make a new entry.
	if (!list.isEmpty()) {
		QFile last(folder + QLatin1Char('/') + list.last().toObject().value(QStringLiteral("id")).toString());
		if (last.open(QIODevice::ReadOnly) && last.readAll() == contents) {
			return;
		}
	}
	const QDateTime now = QDateTime::currentDateTime();
	const QString id = QString::number(now.toMSecsSinceEpoch()) + QLatin1Char('.') + (QFileInfo(path).suffix().isEmpty() ? QStringLiteral("txt") : QFileInfo(path).suffix());
	QFile out(folder + QLatin1Char('/') + id);
	if (!out.open(QIODevice::WriteOnly)) {
		return;
	}
	out.write(contents);
	out.close();
	QJsonObject entry;
	entry.insert(QStringLiteral("id"), id);
	entry.insert(QStringLiteral("timestamp"), now.toMSecsSinceEpoch());
	entry.insert(QStringLiteral("source"), source);
	list.append(entry);
	const int max = qMax(1, Settings::intValue("workbench.localHistory.maxFileEntries"));
	while (list.size() > max) {
		QFile::remove(folder + QLatin1Char('/') + list.first().toObject().value(QStringLiteral("id")).toString());
		list.removeFirst();
	}
	index.insert(QStringLiteral("resource"), QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
	index.insert(QStringLiteral("entries"), list);
	writeIndex(folder, index);
	emit notifier()->changed(path);
}

QList<Entry> entries(const QString &path)
{
	QList<Entry> result;
	const QString folder = folderFor(path);
	const QJsonArray list = readIndex(folder).value(QStringLiteral("entries")).toArray();
	for (const QJsonValue &v : list) {
		const QJsonObject o = v.toObject();
		Entry e;
		e.file = folder + QLatin1Char('/') + o.value(QStringLiteral("id")).toString();
		e.time = QDateTime::fromMSecsSinceEpoch(qint64(o.value(QStringLiteral("timestamp")).toDouble()));
		e.source = o.value(QStringLiteral("source")).toString();
		if (QFile::exists(e.file)) {
			result.prepend(e);
		}
	}
	return result;
}

QByteArray contents(const Entry &entry)
{
	QFile f(entry.file);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void remove(const Entry &entry)
{
	const QString folder = QFileInfo(entry.file).absolutePath();
	const QString id = QFileInfo(entry.file).fileName();
	QJsonObject index = readIndex(folder);
	QJsonArray list = index.value(QStringLiteral("entries")).toArray();
	for (int i = 0; i < list.size(); ++i) {
		if (list.at(i).toObject().value(QStringLiteral("id")).toString() == id) {
			list.removeAt(i);
			break;
		}
	}
	QFile::remove(entry.file);
	index.insert(QStringLiteral("entries"), list);
	writeIndex(folder, index);
	emit notifier()->changed(index.value(QStringLiteral("resource")).toString());
}

void clear(const QString &path)
{
	QDir(folderFor(path)).removeRecursively();
	emit notifier()->changed(path);
}

} // namespace LocalHistory
