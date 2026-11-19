#include "completion/core/Types.h"

namespace Completion {

QString originName(Origin origin)
{
	switch (origin) {
	case Origin::Scope:
		return QStringLiteral("scope");
	case Origin::Member:
		return QStringLiteral("member");
	case Origin::Project:
		return QStringLiteral("project");
	case Origin::Keyword:
		return QStringLiteral("keyword");
	case Origin::Synthesis:
		return QStringLiteral("synthesis");
	case Origin::Prediction:
		return QStringLiteral("prediction");
	case Origin::Retrieval:
		return QStringLiteral("retrieval");
	case Origin::Lsp:
		return QStringLiteral("lsp");
	case Origin::Extension:
		return QStringLiteral("extension");
	case Origin::Ai:
		return QStringLiteral("ai");
	}
	return QString();
}

QString kindName(SymbolKind kind)
{
	static const char *names[] = { "unknown", "variable", "parameter", "field", "function", "method", "constructor", "class", "struct", "enum",
		"enumMember", "interface", "namespace", "module", "constant", "macro", "typeAlias", "keyword", "property" };
	const int i = int(kind);
	return i >= 0 && i < int(sizeof(names) / sizeof(*names)) ? QString::fromLatin1(names[i]) : QString();
}

bool isCallable(SymbolKind kind)
{
	return kind == SymbolKind::Function || kind == SymbolKind::Method || kind == SymbolKind::Constructor || kind == SymbolKind::Macro;
}

bool isTypeKind(SymbolKind kind)
{
	return kind == SymbolKind::Class || kind == SymbolKind::Struct || kind == SymbolKind::Enum || kind == SymbolKind::Interface
		|| kind == SymbolKind::TypeAlias;
}

} // namespace Completion
