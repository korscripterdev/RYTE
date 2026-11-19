#pragma once

#include "completion/semantic/FileModel.h"

namespace Completion {

// What is visible at an offset of a parsed file: locals and parameters of the enclosing blocks
// declared before the caret, members of the enclosing class, and file-level declarations.
class ScopeQuery
{
public:
	explicit ScopeQuery(const FileModel &model);

	struct Visible {
		const Symbol *symbol = nullptr;
		int distance = 0; // 0 = innermost scope, growing outward; members and file level are larger
	};
	QList<Visible> visibleAt(int offset) const;
	// The closest visible declaration of a name, or nullptr.
	const Symbol *find(const QString &name, int offset) const;
	// The scopes enclosing offset, innermost first.
	QList<int> chain(int offset) const;
	// The class whose body or method the offset is in (empty outside classes).
	QString classAt(int offset) const;
	// The function the offset is in (its scope index), or -1.
	int functionAt(int offset) const;

private:
	const FileModel &m_model;
};

} // namespace Completion
