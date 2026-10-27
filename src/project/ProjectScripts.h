#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Scripts a project defines, found in its manifest files: package.json scripts (npm, pnpm,
// yarn or bun, by the lock file), Makefile targets, justfile recipes, Taskfile tasks,
// composer.json and deno.json scripts, and the usual Cargo and Go commands. The folder itself
// and folders up to two levels down are scanned (monorepos), skipping dependencies.
namespace ProjectScripts {

struct Script
{
	QString group;   // "npm", "make", "just", "cargo", "go", "composer", "deno", "task"
	QString name;
	QString command; // what runs in the terminal
	QString folder;  // where it runs
	QString detail;  // the script's text, when there is one
	QString manifest; // the file that defines it
};

QList<Script> find(const QString &root);
QStringList manifests(const QString &root); // files to watch for changes

} // namespace ProjectScripts
