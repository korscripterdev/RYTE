#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Data shared by every part of the offline completion engine. Plain Qt Core types only, so the
// engine runs on worker threads and can be reused outside the Qt GUI (tests, the terminal IDE
// through ryte_completion_c.h).
namespace Completion {

enum class SymbolKind : quint8 {
	Unknown,
	Variable,
	Parameter,
	Field,
	Function,
	Method,
	Constructor,
	Class,
	Struct,
	Enum,
	EnumMember,
	Interface,
	Namespace,
	Module,
	Constant,
	Macro,
	TypeAlias,
	Keyword,
	Property,
};

enum class Access : quint8 { Public, Protected, Private };

// A declaration found in the code: in the current file's scopes or in the project index.
struct Symbol {
	QString name;
	SymbolKind kind = SymbolKind::Unknown;
	QString type;		// declared or inferred type ("std::vector<Item>", "list[str]"); return type for functions
	QString signature;	// the declaration as written, one line
	QString container;	// enclosing class / namespace / module
	QString doc;		// doc comment above the declaration
	QStringList params; // "type name" or "name: type" as written
	Access access = Access::Public;
	bool isStatic = false;
	bool isConst = false;
	int line = -1;		// 0-based line of the declaration
	int position = -1;	// offset in the text it was parsed from (local symbols)
	QString file;		// project symbols
};

// Where a candidate came from: kept internally to rank, to dedupe and to learn, and so AI
// suggestions are never mixed up with the engine's.
enum class Origin : quint8 {
	Scope,		// a local, parameter or member visible at the caret
	Member,		// a member of the receiver's type
	Project,	// declared elsewhere in the project
	Keyword,
	Synthesis,	// built by a code generation rule
	Prediction, // next line / block from patterns seen before
	Retrieval,	// a similar piece of project code
	Lsp,		// a language server's item (adapted)
	Extension,	// an extension's completion or inline provider
	Ai,			// an AI model (never produced by this engine)
};
QString originName(Origin origin);
QString kindName(SymbolKind kind);
bool isCallable(SymbolKind kind);
bool isTypeKind(SymbolKind kind);

struct Candidate {
	QString label;		// shown in the list
	QString insertText; // text inserted at the caret (may contain '\n' for multi-line ghost text)
	QString detail;		// type or signature
	QString documentation;
	SymbolKind kind = SymbolKind::Unknown;
	Origin origin = Origin::Scope;
	QString rule;		 // the synthesis rule or predictor that made it ("forEach", "nextLine:analogy" …)
	double score = 0;	 // ranking score (higher first)
	double confidence = 0; // 0..1, calibrated; only confident ones become ghost text
	bool snippet = false;  // insertText uses $1 / ${1:x} placeholders
	int replaceBefore = 0; // characters before the caret the insert replaces (the typed prefix)
	int caretOffset = -1;  // where the caret goes inside insertText after accepting (-1: at the end)
	QString context;	   // the learning context it was ranked in (set by the ranker)

	bool isMultiLine() const { return insertText.contains(QLatin1Char('\n')); }
};

enum class Mode : quint8 {
	List,	// the suggestion list (identifiers, members, keywords)
	Inline, // ghost text: rest of the line, next line or a block
};

struct Request {
	QString languageId;
	QString filePath;
	QString text;		 // the document (a copy: requests run on worker threads)
	int position = 0;	 // caret offset in text
	int version = 0;	 // document revision, to drop stale answers
	Mode mode = Mode::List;
	bool explicitRequest = false; // Ctrl+Space / Alt+\ rather than typing
	int maxLines = 8;			  // the most lines one inline candidate may have
	int budgetMs = 1000;		  // analysis time limit
	QString projectRoot;
	QString indentUnit = QStringLiteral("    "); // from EditorConfig / editor settings
};

struct Result {
	QList<Candidate> candidates; // best first
	int version = 0;
	int position = 0;
	bool partial = false;	// the quick first pass; a refined result may follow
	bool timedOut = false;	// stopped at the time budget
	qint64 elapsedMs = 0;
	QString profile;		// Eco / Balanced / Full used for it
};

} // namespace Completion
