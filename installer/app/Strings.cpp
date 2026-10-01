#include "Strings.h"

#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

namespace Strings {

namespace {

QString g_language = QStringLiteral("en");

const QJsonObject &table()
{
	static const QJsonObject all = [] {
		QFile file(QStringLiteral(":/strings.json"));
		file.open(QIODevice::ReadOnly);
		return QJsonDocument::fromJson(file.readAll()).object();
	}();
	return all;
}

} // namespace

QList<QPair<QString, QString>> languages()
{
	return {
		{ QStringLiteral("en"), QStringLiteral("English") },
		{ QStringLiteral("ko"), QStringLiteral("한국어") },
		{ QStringLiteral("ja"), QStringLiteral("日本語") },
		{ QStringLiteral("zh_CN"), QStringLiteral("简体中文") },
		{ QStringLiteral("zh_TW"), QStringLiteral("繁體中文") },
		{ QStringLiteral("es"), QStringLiteral("Español") },
		{ QStringLiteral("fr"), QStringLiteral("Français") },
		{ QStringLiteral("de"), QStringLiteral("Deutsch") },
		{ QStringLiteral("ru"), QStringLiteral("Русский") },
		{ QStringLiteral("pt_BR"), QStringLiteral("Português (Brasil)") },
	};
}

QString systemLanguage()
{
	const QLocale locale = QLocale::system();
	if (locale.language() == QLocale::Chinese) {
		const bool traditional = locale.script() == QLocale::TraditionalChineseScript || locale.territory() == QLocale::Taiwan
			|| locale.territory() == QLocale::HongKong || locale.territory() == QLocale::Macao;
		return traditional ? QStringLiteral("zh_TW") : QStringLiteral("zh_CN");
	}
	if (locale.language() == QLocale::Portuguese) {
		return QStringLiteral("pt_BR");
	}
	const QString code = locale.name().section(QLatin1Char('_'), 0, 0);
	for (const auto &lang : languages()) {
		if (lang.first == code) {
			return code;
		}
	}
	return QStringLiteral("en");
}

QString language()
{
	return g_language;
}

void setLanguage(const QString &code)
{
	g_language = code;
}

QString get(const char *english)
{
	const QString key = QString::fromUtf8(english);
	const QString value = table().value(g_language).toObject().value(key).toString();
	return value.isEmpty() ? key : value;
}

} // namespace Strings
