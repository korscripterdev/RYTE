#include "core/I18n.h"

#include "core/LanguagePack.h"

#include <QApplication>
#include <QDir>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

namespace I18n {

namespace {

const QString kSourceLanguage = QStringLiteral("en");

QString bestMatch(const QLocale &locale, const QStringList &available)
{
	const QString full = locale.name(); // e.g. ko_KR, zh_TW, pt_BR
	if (available.contains(full)) {
		return full;
	}
	// Chinese: pick the script, not just the language.
	if (locale.language() == QLocale::Chinese) {
		const bool traditional = locale.script() == QLocale::TraditionalChineseScript
			|| locale.territory() == QLocale::Taiwan || locale.territory() == QLocale::HongKong || locale.territory() == QLocale::Macao;
		const QString code = traditional ? QStringLiteral("zh_TW") : QStringLiteral("zh_CN");
		if (available.contains(code)) {
			return code;
		}
	}
	const QString language = full.section(QLatin1Char('_'), 0, 0);
	for (const QString &code : available) {
		if (code == language || code.startsWith(language + QLatin1Char('_'))) {
			return code;
		}
	}
	return kSourceLanguage;
}

} // namespace

QStringList availableLanguages()
{
	QStringList codes { kSourceLanguage };
	const QStringList files = QDir(QStringLiteral(":/i18n")).entryList({ QStringLiteral("ryte_*.qm") }, QDir::Files, QDir::Name);
	for (const QString &file : files) {
		const QString code = file.mid(5, file.size() - 8); // ryte_<code>.qm
		if (!codes.contains(code)) {
			codes << code;
		}
	}
	return codes;
}

QString configuredLanguage()
{
	return QSettings().value(QStringLiteral("ui/language")).toString();
}

void setConfiguredLanguage(const QString &code)
{
	if (code.isEmpty()) {
		QSettings().remove(QStringLiteral("ui/language"));
	} else {
		QSettings().setValue(QStringLiteral("ui/language"), code);
	}
}

QString effectiveLanguage()
{
	const QStringList available = availableLanguages();
	// RYTE_LANGUAGE=en runs a test script in one language whatever the system's is.
	const QString configured = qEnvironmentVariableIsSet("RYTE_LANGUAGE") ? qEnvironmentVariable("RYTE_LANGUAGE") : configuredLanguage();
	if (!configured.isEmpty() && available.contains(configured)) {
		return configured;
	}
	for (const QString &ui : QLocale::system().uiLanguages()) {
		const QString match = bestMatch(QLocale(ui), available);
		if (match != kSourceLanguage || ui.startsWith(kSourceLanguage)) {
			return match;
		}
	}
	return kSourceLanguage;
}

QString displayName(const QString &code)
{
	const QLocale locale(code);
	QString name = locale.nativeLanguageName();
	if (!name.isEmpty()) {
		name[0] = name[0].toUpper();
	}
	// Distinguish regional variants that share a language (zh_CN / zh_TW, pt_BR).
	if (code.contains(QLatin1Char('_'))) {
		const QString territory = locale.nativeTerritoryName();
		if (!territory.isEmpty() && !name.contains(territory)) {
			name += QStringLiteral(" (%1)").arg(territory);
		}
	}
	return name.isEmpty() ? code : name;
}

void install(QApplication &app)
{
	const QString code = effectiveLanguage();
	QLocale::setDefault(QLocale(code));
	if (code == kSourceLanguage) {
		// English plural forms ("%n file(s)") still come from a catalog.
		auto *plurals = new QTranslator(&app);
		if (plurals->load(QStringLiteral(":/i18n/ryte_en.qm"))) {
			app.installTranslator(plurals);
		}
		installOverrides(app, code);
		return;
	}
	auto *qt = new QTranslator(&app);
	if (qt->load(QStringLiteral(":/i18n/qtbase_%1.qm").arg(code))) {
		app.installTranslator(qt);
	}
	auto *ryte = new QTranslator(&app);
	if (ryte->load(QStringLiteral(":/i18n/ryte_%1.qm").arg(code))) {
		app.installTranslator(ryte);
	}
	installOverrides(app, code);
}

void installOverrides(QApplication &app, const QString &code)
{
	// The user's own wording (Theme Studio › Language pack): installed last, so asked first.
	auto *own = new LanguagePack::OverrideTranslator(code, &app);
	own->setObjectName(QStringLiteral("ryteLanguageOverrides"));
	app.installTranslator(own);
}

}
