#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Finds credentials written into source text: provider keys and tokens by their known shapes
// (AWS, GitHub, GitLab, Slack, Stripe, Google, OpenAI, Anthropic, npm, PyPI …), private key
// blocks, URLs with a password in them, and random-looking values assigned to names like
// password / secret / token. A line with "ryte:ignore-secret" is skipped.
namespace SecretScanner {

struct Finding
{
	int line = 0;   // 0-based
	int column = 0; // where the secret value starts
	int length = 0;
	QString rule;   // id, e.g. "github-token"
	QString name;   // shown to the user, e.g. "GitHub token"
	QString value;  // the matched secret
	QString variable; // the name it is assigned to, when there is one (API_KEY = "…")
};

QList<Finding> scan(const QString &text);

// Shannon entropy in bits per character; random keys are above ~3.5, words below.
double entropy(const QString &text);

// Secrets on the added lines of a unified diff (git diff -U0), with line set to the line in the
// new file, as "path:line  kind" entries. Paths matching ignoreGlobs are skipped.
QStringList scanDiff(const QString &diff, const QStringList &ignoreGlobs = {});

// Paths from .ryte/secrets-ignore (one glob per line, # comments), relative to the root.
QStringList ignoreGlobs(const QString &root);
bool isIgnored(const QString &relativePath, const QStringList &globs);

// "••••" of the same length as value, for showing a line without the secret.
QString masked(const QString &value);

} // namespace SecretScanner
