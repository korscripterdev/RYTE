#include "core/LanguagePack.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace LanguagePack {

QString overridesFile(const QString &language)
{
	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("language-pack/%1.json").arg(language));
}

QMap<QString, QString> loadOverrides(const QString &language)
{
	QMap<QString, QString> out;
	QFile f(overridesFile(language));
	if (!f.open(QIODevice::ReadOnly)) {
		return out;
	}
	const QJsonObject o = QJsonDocument::fromJson(f.read(16 * 1024 * 1024)).object();
	for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
		if (it.value().isString() && !it.value().toString().isEmpty()) {
			out.insert(it.key(), it.value().toString());
		}
	}
	return out;
}

bool saveOverrides(const QString &language, const QMap<QString, QString> &overrides, QString *error)
{
	QJsonObject o;
	for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
		if (!it.value().isEmpty()) {
			o.insert(it.key(), it.value());
		}
	}
	const QString path = overridesFile(language);
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) < 0 || !f.commit()) {
		if (error) {
			*error = f.errorString();
		}
		return false;
	}
	return true;
}

QMap<QString, QString> builtIn(const QString &language)
{
	QMap<QString, QString> out;
	QFile f(QStringLiteral(":/i18n-strings/%1.json").arg(language));
	if (!f.open(QIODevice::ReadOnly)) {
		return out;
	}
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
		// Plural texts keep their first form here ("%n file(s)" → "파일 %n개").
		out.insert(it.key(), it.value().isArray() ? it.value().toArray().first().toString() : it.value().toString());
	}
	return out;
}

OverrideTranslator::OverrideTranslator(const QString &language, QObject *parent)
	: QTranslator(parent)
	, m_language(language)
{
	reload();
}

void OverrideTranslator::reload()
{
	m_overrides = loadOverrides(m_language);
}

QString OverrideTranslator::translate(const char *, const char *sourceText, const char *, int) const
{
	if (m_overrides.isEmpty() || !sourceText) {
		return QString(); // the next translator answers
	}
	return m_overrides.value(QString::fromUtf8(sourceText));
}

} // namespace LanguagePack
