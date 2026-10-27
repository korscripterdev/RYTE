#pragma once

#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

namespace KSyntaxHighlighting {
class Repository;
class Definition;
}

struct OutlineRule {
	QRegularExpression pattern;
	int nameGroup = 1;
	int kindGroup = 0; // capture group whose text names the kind; 0 = use kind
	int kind = 12;     // LSP SymbolKind
};

struct RunRule {
	QString tool;      // executable that must be on PATH (empty = always)
	QString platform;  // windows | mac | unix | empty
	QString extension; // only for this file extension
	QString command;   // template with ${file}, ${exe}, ...
};

// Everything the editor knows about a language. Built at runtime from the bundled
// KSyntaxHighlighting definitions plus resources/languages/languages.json — no
// language is described in code.
struct LanguageDef {
	QString id;             // LSP languageId / stable slug
	QString name;           // display name
	QString definitionName; // KSyntaxHighlighting definition
	QString textMateScope;  // TextMate grammar, used when there is no KSyntaxHighlighting definition
	QString section;
	QString server;         // language server id, if any
	QString iconColorKey;   // theme color used for file icons
	QStringList extensions;
	QSet<QString> keywords; // filled lazily by Languages::keywords()
	bool keywordsLoaded = false;
	QStringList lineComments;
	QString blockCommentStart;
	QString blockCommentEnd;
	QStringList autoClosePairs; // two-character strings like "()"
	QStringList indentAfter;    // line endings that indent the next line (e.g. ":" for Python)
	bool markup = false;
	bool indentationFolding = false;
	QList<OutlineRule> outline;
	QList<RunRule> run;
	QJsonObject debug; // debug adapter configuration (languages.json)

	QChar closingFor(QChar open) const;
	bool autoCloses(QChar ch) const;
};

// A language contributed by an extension ("contributes.languages"). With the id of a
// known language it adds file extensions and comment / bracket settings to it;
// otherwise it is a new language (highlighted when its grammar is a KSyntaxHighlighting
// definition, see addSyntaxFolder).
struct ExtensionLanguage {
	QString id;
	QString name;
	QStringList extensions; // without the dot
	QStringList filenames;
	QStringList lineComments;
	QString blockCommentStart;
	QString blockCommentEnd;
	QStringList autoClosePairs;
	QString definitionName; // KSyntaxHighlighting definition from the extension's grammar
	QString textMateScope;  // or a TextMate grammar's scope name (source.x)
};

namespace Languages {

KSyntaxHighlighting::Repository &repository();
const LanguageDef &forFile(const QString &filePath);
// The theme color key of a file's icon (LanguageDef::iconColorKey) without loading the
// syntax definition; cheap enough to call while painting the explorer.
QString iconColorKeyForFile(const QString &filePath);
const LanguageDef &byId(const QString &idOrName);
const LanguageDef &plainText();
QList<const LanguageDef *> all(); // every visible language, sorted by name
int count();
const QSet<QString> &keywords(const LanguageDef &language); // for completion without a language server
int symbolKindForWord(const QString &word);                // "class" -> LSP SymbolKind

// Extensions
void setExtensionLanguages(const QList<ExtensionLanguage> &languages);
// A folder with syntax/*.xml grammars (KSyntaxHighlighting format); call before editors open.
void addSyntaxFolder(const QString &folder);

bool isFontFile(const QString &filePath);
bool isImageFile(const QString &filePath);
bool isAudioFile(const QString &filePath);
bool isVideoFile(const QString &filePath);
// Heuristic used before opening a file as text (NUL bytes / mostly unprintable data).
bool looksBinary(const QString &filePath);

}
