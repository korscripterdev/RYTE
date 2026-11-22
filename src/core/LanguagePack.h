#pragma once

// Your own wording for RYTE's interface, over the built-in language pack. The changes live in their
// own file (keyed by the English text), so an update of RYTE never overwrites or conflicts with them:
// new texts simply use RYTE's translation until you change them too.
#include <QMap>
#include <QString>
#include <QTranslator>

namespace LanguagePack {

QString overridesFile(const QString &language);
QMap<QString, QString> loadOverrides(const QString &language);
bool saveOverrides(const QString &language, const QMap<QString, QString> &overrides, QString *error);
// RYTE's own translations of every text for `language` (the English text itself for "en").
QMap<QString, QString> builtIn(const QString &language);

// Answers with the user's wording when there is one; installed last so it is asked first.
class OverrideTranslator : public QTranslator
{
public:
	explicit OverrideTranslator(const QString &language, QObject *parent = nullptr);
	QString translate(const char *context, const char *sourceText, const char *disambiguation, int n) const override;
	bool isEmpty() const override { return m_overrides.isEmpty(); }
	void reload();

private:
	QString m_language;
	QMap<QString, QString> m_overrides;
};

} // namespace LanguagePack
