#pragma once

// RYTE's own tools as the AI chat calls them: the text tools (encode / decode, hashes, JSON / CSV,
// numbers…) and reading executables (headers, strings, disassembly). No widgets, so tests can call them.
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace AiRyteTools {

QStringList textToolNames(); // the English names, as in the Edit › Text Tools menu
// Runs one text tool (name matched without case) on `text`; empty with `error` set when it fails.
QString textTool(const QString &name, const QString &text, QString *error);

// An executable or library (ELF, PE, Mach-O): format, architecture, sections, imports, exports.
QString binaryInfo(const QByteArray &data, QString *error);
QString binaryStrings(const QByteArray &data, int minLength, int limit);
// `where`: a symbol name or an address (0x…); empty is the entry point.
QString disassemble(const QByteArray &data, const QString &where, int count, QString *error);

// The shared registry: the tools that need no window, with their JSON Schemas. The AI chat
// offers them and ryte-mcp serves the same list to command-line agents (Claude Code, Gemini
// CLI, Codex) over MCP, so both always see the same tools.
QJsonArray definitions(); // [{ name, description, inputSchema }]
// Runs one of them; `path` arguments are read from the file system as given (callers check
// where). Returns false for a name that is not in definitions().
bool run(const QString &name, const QJsonObject &arguments, const QString &path, QString *out, QString *error);
constexpr qint64 kMaxBinaryBytes = 256LL * 1024 * 1024;

} // namespace AiRyteTools
