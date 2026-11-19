#pragma once

#include "completion/core/SymbolSource.h"
#include "completion/semantic/FileModel.h"

#include <memory>

namespace Completion {

// The declarations of the whole current file when only a window around the caret is parsed
// (large files): classes and functions declared far away still resolve.
class OutlineSource : public SymbolSource
{
public:
	OutlineSource(std::shared_ptr<const FileModel> model, QString filePath);
	QList<Symbol> lookup(const QString &languageId, const QString &name, int limit = 8) const override;
	QList<Symbol> members(const QString &languageId, const QString &typeName, int limit = 400) const override;
	QList<Symbol> withPrefix(const QString &languageId, const QString &prefix, int limit = 60) const override;

private:
	std::shared_ptr<const FileModel> m_model;
	QString m_file;
};

// Asks the first source, then the second (outline, then project).
class ChainedSource : public SymbolSource
{
public:
	ChainedSource(const SymbolSource *first, const SymbolSource *second);
	QList<Symbol> lookup(const QString &languageId, const QString &name, int limit = 8) const override;
	QList<Symbol> members(const QString &languageId, const QString &typeName, int limit = 400) const override;
	QList<Symbol> withPrefix(const QString &languageId, const QString &prefix, int limit = 60) const override;
	QStringList linesStartingWith(const QString &languageId, const QString &linePrefix, int limit = 8) const override;

private:
	const SymbolSource *m_first;
	const SymbolSource *m_second;
};

// Only the file-level / class-level declarations of a parsed file (what other files can see).
FileModel outlineOf(const FileModel &model);
qint64 estimateBytes(const FileModel &model);

} // namespace Completion
