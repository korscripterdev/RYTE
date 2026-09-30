#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

struct LanguageDef {
	QString id;           // also used as the LSP languageId
	QString name;
	QStringList extensions;
	QStringList fileNames;
	QSet<QString> keywords;
	QSet<QString> types;
	QSet<QString> constants;
	QStringList lineComments;
	QString blockCommentStart;
	QString blockCommentEnd;
	bool tripleQuotes = false;     // """ strings (python, kotlin, java text blocks, groovy, c# raw)
	bool singleQuoteStrings = true;
	bool backtickStrings = false;
	bool preprocessor = false;     // #directives at line start
	bool annotations = false;      // @Annotation / @decorator
	bool capitalizedAreTypes = false;
	bool markup = false;           // xml / html tags
	bool keyValue = false;         // json/yaml/toml/ini keys
	bool caseInsensitive = false;
	bool indentAfterColon = false; // python
};

namespace Languages {

const LanguageDef &forFile(const QString &filePath);
const LanguageDef &byId(const QString &id);
const LanguageDef &plainText();
QList<const LanguageDef *> all();

bool isFontFile(const QString &filePath);
bool isImageFile(const QString &filePath);

}
