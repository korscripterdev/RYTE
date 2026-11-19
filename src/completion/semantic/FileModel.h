#pragma once

#include "completion/core/Types.h"

#include <QHash>
#include <QList>

namespace Completion {

// A region of code: the file, a namespace, a class, a function or a block.
struct Scope {
	enum Kind : quint8 { File, Namespace, Class, Function, Block };
	Kind kind = File;
	QString name;		 // class / function / namespace name; the keyword for blocks ("for", "if" …)
	QString owner;		 // for functions: the class they belong to (in it, or "Class::" before the name)
	QString returnType;	 // functions
	int start = 0;		 // offset of the opening brace or colon
	int end = -1;		 // offset after the closing brace; -1 while still open (the caret is inside)
	int indent = -1;	 // indentation of the header line (blocks by indentation)
	int parent = -1;	 // index into FileModel::scopes
	int headerStart = 0; // offset where the header ("for (…)", "int f(…)") starts
	bool returned = false; // a return / throw at this block's top level already ran (control flow)
	bool enumBody = false; // members are enum constants
	QString className;	   // the class this scope is in (for members and "this.x = …")
	Access access = Access::Public; // current access label in a class body
};

// Everything the parser learned from one text: declarations with the scope they live in.
struct FileModel {
	QList<Symbol> symbols;
	QList<int> symbolScope; // scope index of each symbol
	QList<int> symbolEnd;   // end offset of each symbol's statement
	QList<Scope> scopes;	// scopes[0] is the file
	QStringList imports;	// modules / headers the file uses

	// Innermost scope containing offset.
	int scopeAt(int offset) const;
	// Members of a class (fields, methods) declared in this file.
	QList<const Symbol *> membersOf(const QString &className) const;
	const Symbol *find(const QString &name) const;
};

} // namespace Completion
