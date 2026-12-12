#include "core/EnvProfiles.h"

#include <QDir>
#include <QFile>
#include <QSettings>

namespace EnvProfiles {

namespace {
QString key(const QString &root)
{
	return QStringLiteral("envProfiles/") + QString::fromLatin1(QDir::cleanPath(root).toUtf8().toBase64(QByteArray::Base64UrlEncoding));
}

QMap<QString, QString> read(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? parse(QString::fromUtf8(f.readAll())) : QMap<QString, QString>();
}
} // namespace

QStringList profiles(const QString &root)
{
	QStringList out;
	if (root.isEmpty()) return out;
	for (const QString &name : QDir(root).entryList({ QStringLiteral(".env.*") }, QDir::Files | QDir::Hidden, QDir::Name)) {
		const QString profile = name.mid(5);
		static const QStringList templates { QStringLiteral("example"), QStringLiteral("sample"), QStringLiteral("template"), QStringLiteral("dist"), QStringLiteral("defaults") };
		if (!profile.isEmpty() && !templates.contains(profile.toLower())) out << profile;
	}
	return out;
}

QMap<QString, QString> parse(const QString &text)
{
	QMap<QString, QString> out;
	for (QString line : text.split(QLatin1Char('\n'))) {
		line = line.trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
		if (line.startsWith(QLatin1String("export "))) line = line.mid(7).trimmed();
		const qsizetype eq = line.indexOf(QLatin1Char('='));
		if (eq <= 0) continue;
		const QString name = line.left(eq).trimmed();
		QString value = line.mid(eq + 1).trimmed();
		if (value.size() >= 2 && (value.front() == QLatin1Char('"') || value.front() == QLatin1Char('\''))) {
			const QChar quote = value.front();
			const qsizetype end = value.indexOf(quote, 1);
			value = end > 0 ? value.mid(1, end - 1) : value.mid(1);
			if (quote == QLatin1Char('"')) value.replace(QLatin1String("\\n"), QLatin1String("\n"));
		} else if (const qsizetype hash = value.indexOf(QLatin1String(" #")); hash >= 0) {
			value = value.left(hash).trimmed(); // an inline comment after an unquoted value
		}
		out.insert(name, value);
	}
	return out;
}

bool risky(const QString &profile)
{
	const QString p = profile.toLower();
	return p == QLatin1String("prod") || p == QLatin1String("production") || p == QLatin1String("live") || p.startsWith(QLatin1String("prod."));
}

QString active(const QString &root)
{
	const QString p = QSettings().value(key(root)).toString();
	return profiles(root).contains(p) ? p : QString();
}

void setActive(const QString &root, const QString &profile)
{
	QSettings s;
	profile.isEmpty() ? s.remove(key(root)) : s.setValue(key(root), profile);
}

QMap<QString, QString> variables(const QString &root, const QString &profile)
{
	if (profile.isEmpty()) return {};
	QMap<QString, QString> vars = read(root + QStringLiteral("/.env"));
	const QMap<QString, QString> own = read(root + QStringLiteral("/.env.") + profile);
	for (auto it = own.cbegin(); it != own.cend(); ++it) vars.insert(it.key(), it.value());
	return vars;
}

} // namespace EnvProfiles
