#include "editor/Snippets.h"

#include <QHash>
#include <QRegularExpression>

namespace Snippets {

QList<Snippet> forLanguage(const QString &id)
{
	if (id == QLatin1String("cpp") || id == QLatin1String("c")) {
		QList<Snippet> list = {
			{ "for", "for loop", "for (int ${1:i} = 0; $1 < ${2:count}; ++$1) {\n\t$0\n}" },
			{ "if", "if statement", "if (${1:condition}) {\n\t$0\n}" },
			{ "ifelse", "if / else", "if (${1:condition}) {\n\t$2\n} else {\n\t$0\n}" },
			{ "while", "while loop", "while (${1:condition}) {\n\t$0\n}" },
			{ "switch", "switch", "switch (${1:value}) {\ncase ${2:0}:\n\t$0\n\tbreak;\ndefault:\n\tbreak;\n}" },
			{ "main", "main function", "int main(int argc, char *argv[])\n{\n\t$0\n\treturn 0;\n}" },
			{ "struct", "struct", "struct ${1:Name} {\n\t$0\n};" },
			{ "#inc", "#include <>", "#include <${1:iostream}>" },
			{ "#once", "#pragma once", "#pragma once\n" },
		};
		if (id == QLatin1String("cpp")) {
			list << Snippet { "class", "class", "class ${1:Name}\n{\npublic:\n\t$1();\n\t~$1();\n\nprivate:\n\t$0\n};" }
				 << Snippet { "forr", "range-based for", "for (const auto &${1:item} : ${2:container}) {\n\t$0\n}" }
				 << Snippet { "ns", "namespace", "namespace ${1:name} {\n\n$0\n\n} // namespace $1" }
				 << Snippet { "cout", "std::cout", "std::cout << ${1:value} << std::endl;" }
				 << Snippet { "lambda", "lambda", "[${1:&}](${2}) {\n\t$0\n}" };
		} else {
			list << Snippet { "printf", "printf", "printf(\"${1:%d}\\n\", ${2:value});" };
		}
		return list;
	}
	if (id == QLatin1String("csharp")) {
		return {
			{ "class", "class", "public class ${1:Name}\n{\n\t$0\n}" },
			{ "prop", "property", "public ${1:int} ${2:Name} { get; set; }" },
			{ "ctor", "constructor", "public ${1:Name}()\n{\n\t$0\n}" },
			{ "for", "for loop", "for (int ${1:i} = 0; $1 < ${2:length}; $1++)\n{\n\t$0\n}" },
			{ "foreach", "foreach", "foreach (var ${1:item} in ${2:collection})\n{\n\t$0\n}" },
			{ "if", "if statement", "if (${1:condition})\n{\n\t$0\n}" },
			{ "cw", "Console.WriteLine", "Console.WriteLine($0);" },
			{ "try", "try / catch", "try\n{\n\t$1\n}\ncatch (${2:Exception} ex)\n{\n\t$0\n}" },
			{ "main", "Main method", "static void Main(string[] args)\n{\n\t$0\n}" },
		};
	}
	if (id == QLatin1String("java")) {
		return {
			{ "class", "class", "public class ${1:Name} {\n\t$0\n}" },
			{ "main", "main method", "public static void main(String[] args) {\n\t$0\n}" },
			{ "sout", "System.out.println", "System.out.println($0);" },
			{ "for", "for loop", "for (int ${1:i} = 0; $1 < ${2:length}; $1++) {\n\t$0\n}" },
			{ "fore", "enhanced for", "for (${1:var} ${2:item} : ${3:items}) {\n\t$0\n}" },
			{ "if", "if statement", "if (${1:condition}) {\n\t$0\n}" },
			{ "try", "try / catch", "try {\n\t$1\n} catch (${2:Exception} e) {\n\t$0\n}" },
		};
	}
	if (id == QLatin1String("kotlin")) {
		return {
			{ "main", "main function", "fun main() {\n\t$0\n}" },
			{ "fun", "function", "fun ${1:name}(${2}): ${3:Unit} {\n\t$0\n}" },
			{ "class", "class", "class ${1:Name}(${2}) {\n\t$0\n}" },
			{ "data", "data class", "data class ${1:Name}(val ${2:id}: ${3:Int})" },
			{ "for", "for loop", "for (${1:item} in ${2:items}) {\n\t$0\n}" },
			{ "when", "when", "when (${1:value}) {\n\t${2:else} -> $0\n}" },
			{ "println", "println", "println($0)" },
		};
	}
	if (id == QLatin1String("python")) {
		return {
			{ "def", "function", "def ${1:name}(${2}):\n\t${0:pass}" },
			{ "class", "class", "class ${1:Name}:\n\tdef __init__(self${2}):\n\t\t${0:pass}" },
			{ "for", "for loop", "for ${1:item} in ${2:items}:\n\t${0:pass}" },
			{ "if", "if statement", "if ${1:condition}:\n\t${0:pass}" },
			{ "main", "if __name__ == '__main__'", "if __name__ == \"__main__\":\n\t${0:main()}" },
			{ "try", "try / except", "try:\n\t$1\nexcept ${2:Exception} as e:\n\t${0:raise}" },
			{ "with", "with statement", "with ${1:open(path)} as ${2:f}:\n\t${0:pass}" },
		};
	}
	if (id == QLatin1String("cmake")) {
		return {
			{ "project", "project skeleton", "cmake_minimum_required(VERSION 3.21)\nproject(${1:app} LANGUAGES CXX)\n\nset(CMAKE_CXX_STANDARD 20)\n\nadd_executable($1 ${2:main.cpp})\n$0" },
			{ "exe", "add_executable", "add_executable(${1:target} ${2:main.cpp})" },
			{ "lib", "add_library", "add_library(${1:target} ${2:STATIC} ${3:source.cpp})" },
		};
	}
	return {};
}

QString expand(const QString &body, const QString &indent, int *cursorOffset, int *selectLength)
{
	static const QRegularExpression token(QStringLiteral("\\$\\{(\\d+):([^}]*)\\}|\\$(\\d+)"));
	QString out;
	QHash<int, QString> defaults;
	int firstPos = -1;
	int firstIndex = 1 << 30;
	int firstLen = 0;
	int zeroPos = -1;
	int pos = 0;
	auto it = token.globalMatch(body);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		out += body.mid(pos, m.capturedStart() - pos);
		pos = m.capturedEnd();
		const bool hasDefault = !m.captured(1).isEmpty();
		const int index = hasDefault ? m.captured(1).toInt() : m.captured(3).toInt();
		QString text = hasDefault ? m.captured(2) : defaults.value(index);
		if (hasDefault) {
			defaults.insert(index, text);
		}
		if (index == 0) {
			if (zeroPos < 0) {
				zeroPos = out.size();
				if (firstPos < 0 && hasDefault) {
					firstLen = text.size();
				}
			}
		} else if (index < firstIndex) {
			firstIndex = index;
			firstPos = out.size();
			firstLen = text.size();
		}
		out += text;
	}
	out += body.mid(pos);

	// Re-indent continuation lines and account for the shift in offsets.
	auto shift = [&](int offset) {
		if (offset < 0) {
			return offset;
		}
		return offset + int(out.left(offset).count(QLatin1Char('\n')) * indent.size());
	};
	const int caret = firstPos >= 0 ? firstPos : (zeroPos >= 0 ? zeroPos : int(out.size()));
	*cursorOffset = shift(caret);
	*selectLength = firstPos >= 0 ? firstLen : 0;
	out.replace(QLatin1Char('\n'), QLatin1Char('\n') + indent);
	return out;
}

}
