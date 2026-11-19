#pragma once

#include "completion/runtime/CompletionService.h"

// The application's one offline completion engine (src/completion), configured from the
// completion.engine.* settings and kept up to date with the open folder. The editor asks it for
// list and ghost text candidates; AI suggestions stay separate (InlineCompletion::AiProvider).
namespace CompletionBridge {

Completion::CompletionService &service();
// Whether the engine answers for a language (on, and the engine has rules for it).
bool enabledFor(const QString &languageId);
bool listEnabled();
bool inlineEnabled();
void setProjectRoot(const QString &root);
void fileSaved(const QString &path, const QString &text);
// Forgets what was learned (Completion: Clear Learned Suggestions).
void clearLearning();
// One line for the status / About: profile, index size, memory, latency percentiles.
QString statusText();

} // namespace CompletionBridge
