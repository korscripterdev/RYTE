"""Bundled snippets for RYTE.

    python scripts/snippets.py

Adds the snippets below to resources/snippets/<language>.json (snippets already
in a file with the same name are kept as they are) and writes
src/editor/SnippetStrings.cpp so lupdate collects every description for
translation (context "Snippets").

Bodies use VS Code snippet syntax: $1 / ${1:default} placeholders, ${1|a,b|}
choices, $0 for the final caret, and variables like $TM_FILENAME_BASE.
A tab in a body becomes the editor's indentation.
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "snippets")


def s(prefix, description, *body):
	return (prefix, description, list(body))


C_LIKE_LOOPS = [
	s("for", "For Loop", "for (int ${1:i} = 0; $1 < ${2:count}; ++$1) {", "\t$0", "}"),
	s("forr", "Reverse For Loop", "for (int ${1:i} = ${2:count} - 1; $1 >= 0; --$1) {", "\t$0", "}"),
	s("while", "While Loop", "while (${1:condition}) {", "\t$0", "}"),
	s("do", "Do-While Loop", "do {", "\t$0", "} while (${1:condition});"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("ifelse", "If-Else Statement", "if (${1:condition}) {", "\t$2", "} else {", "\t$0", "}"),
	s("elif", "Else If", "else if (${1:condition}) {", "\t$0", "}"),
	s("switch", "Switch Statement", "switch (${1:value}) {", "case ${2:0}:", "\t$0", "\tbreak;", "default:", "\tbreak;", "}"),
	s("case", "Case Label", "case ${1:value}:", "\t$0", "\tbreak;"),
	s("ternary", "Conditional Expression", "${1:condition} ? ${2:yes} : ${3:no}"),
]

JS = [
	s("for", "For Loop", "for (let ${1:i} = 0; $1 < ${2:array}.length; $1++) {", "\tconst ${3:item} = $2[$1];", "\t$0", "}"),
	s("forof", "For-Of Loop", "for (const ${1:item} of ${2:items}) {", "\t$0", "}"),
	s("forin", "For-In Loop", "for (const ${1:key} in ${2:object}) {", "\t$0", "}"),
	s("foreach", "For-Each Loop", "${1:items}.forEach((${2:item}) => {", "\t$0", "});"),
	s("while", "While Loop", "while (${1:condition}) {", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("ifelse", "If-Else Statement", "if (${1:condition}) {", "\t$2", "} else {", "\t$0", "}"),
	s("switch", "Switch Statement", "switch (${1:value}) {", "\tcase ${2:value}:", "\t\t$0", "\t\tbreak;", "\tdefault:", "\t\tbreak;", "}"),
	s("try", "Try-Catch", "try {", "\t$1", "} catch (${2:error}) {", "\t$0", "}"),
	s("tryf", "Try-Catch-Finally", "try {", "\t$1", "} catch (${2:error}) {", "\t$3", "} finally {", "\t$0", "}"),
	s("fn", "Function", "function ${1:name}(${2:params}) {", "\t$0", "}"),
	s("afn", "Async Function", "async function ${1:name}(${2:params}) {", "\t$0", "}"),
	s("arrow", "Arrow Function", "const ${1:name} = (${2:params}) => {", "\t$0", "};"),
	s("class", "Class", "class ${1:Name} {", "\tconstructor(${2:params}) {", "\t\t$0", "\t}", "}"),
	s("method", "Method", "${1:name}(${2:params}) {", "\t$0", "}"),
	s("import", "Import", "import { $2 } from '${1:module}';"),
	s("importd", "Import Default", "import ${2:name} from '${1:module}';"),
	s("export", "Export Default", "export default ${1:name};"),
	s("log", "Print to Console", "console.log($1);"),
	s("loge", "Print Error to Console", "console.error($1);"),
	s("promise", "Promise", "new Promise((resolve, reject) => {", "\t$0", "});"),
	s("fetch", "Fetch Request", "const ${1:response} = await fetch(${2:url});", "const ${3:data} = await $1.json();"),
	s("timeout", "Set Timeout", "setTimeout(() => {", "\t$0", "}, ${1:1000});"),
	s("interval", "Set Interval", "setInterval(() => {", "\t$0", "}, ${1:1000});"),
	s("desc", "Test Suite", "describe('${1:subject}', () => {", "\t$0", "});"),
	s("it", "Test Case", "it('${1:does something}', () => {", "\t$0", "});"),
	s("test", "Test Case", "test('${1:does something}', () => {", "\t$0", "});"),
	s("todo", "TODO Comment", "// TODO: $0"),
]

TS_EXTRA = [
	s("interface", "Interface", "interface ${1:Name} {", "\t${2:property}: ${3:string};", "}"),
	s("type", "Type Alias", "type ${1:Name} = ${0:string};"),
	s("enum", "Enum", "enum ${1:Name} {", "\t${0:Value},", "}"),
	s("fnt", "Typed Function", "function ${1:name}(${2:param}: ${3:string}): ${4:void} {", "\t$0", "}"),
]

REACT = [
	s("rfc", "React Function Component", "export default function ${1:$TM_FILENAME_BASE}(${2:props}) {", "\treturn (", "\t\t<div>$0</div>", "\t);", "}"),
	s("useState", "useState Hook", "const [${1:value}, set${1/(.*)/${1:/capitalize}/}] = useState(${2:initial});"),
	s("useEffect", "useEffect Hook", "useEffect(() => {", "\t$0", "}, [${1}]);"),
	s("useRef", "useRef Hook", "const ${1:ref} = useRef(${2:null});"),
	s("useMemo", "useMemo Hook", "const ${1:value} = useMemo(() => ${2:compute()}, [${3}]);"),
]

PYTHON = [
	s("def", "Function", "def ${1:name}(${2}):", "\t${0:pass}"),
	s("adef", "Async Function", "async def ${1:name}(${2}):", "\t${0:pass}"),
	s("deft", "Typed Function", "def ${1:name}(${2:arg}: ${3:str}) -> ${4:None}:", "\t${0:pass}"),
	s("class", "Class", "class ${1:Name}:", "\tdef __init__(self${2}):", "\t\t${0:pass}"),
	s("dataclass", "Data Class", "@dataclass", "class ${1:Name}:", "\t${2:field}: ${3:int}$0"),
	s("method", "Method", "def ${1:name}(self${2}):", "\t${0:pass}"),
	s("for", "For Loop", "for ${1:item} in ${2:items}:", "\t${0:pass}"),
	s("forr", "For Range Loop", "for ${1:i} in range(${2:10}):", "\t${0:pass}"),
	s("fore", "For Loop with Index", "for ${1:i}, ${2:item} in enumerate(${3:items}):", "\t${0:pass}"),
	s("while", "While Loop", "while ${1:condition}:", "\t${0:pass}"),
	s("if", "If Statement", "if ${1:condition}:", "\t${0:pass}"),
	s("ifelse", "If-Else Statement", "if ${1:condition}:", "\t${2:pass}", "else:", "\t${0:pass}"),
	s("elif", "Else If", "elif ${1:condition}:", "\t${0:pass}"),
	s("main", "Main Guard", "def main():", "\t${0:pass}", "", "", "if __name__ == \"__main__\":", "\tmain()"),
	s("try", "Try / Except", "try:", "\t${1:pass}", "except ${2:Exception} as ${3:error}:", "\t${0:raise}"),
	s("tryf", "Try-Except-Finally", "try:", "\t${1:pass}", "except ${2:Exception} as ${3:error}:", "\t${4:raise}", "finally:", "\t${0:pass}"),
	s("with", "With", "with ${1:open(path)} as ${2:f}:", "\t${0:pass}"),
	s("withopen", "Open File", "with open(${1:path}, '${2|r,w,a,rb,wb|}', encoding='utf-8') as ${3:f}:", "\t${0:data = f.read()}"),
	s("lambda", "Lambda", "lambda ${1:x}: ${0:x}"),
	s("lc", "List Comprehension", "[${1:x} for ${2:x} in ${3:items}${4: if ${5:condition}}]"),
	s("dc", "Dictionary Comprehension", "{${1:key}: ${2:value} for ${3:item} in ${4:items}}"),
	s("print", "Print to Console", "print($0)"),
	s("pf", "Print Formatted", "print(f\"${1:{value}}\")"),
	s("import", "Import", "import ${0:module}"),
	s("from", "Import From", "from ${1:module} import ${0:name}"),
	s("prop", "Property", "@property", "def ${1:name}(self):", "\treturn self._$1"),
	s("test", "Test Function", "def test_${1:name}():", "\t${0:assert True}"),
	s("pytest", "Test Case", "def test_${1:name}(${2:fixture}):", "\tassert ${0:result}"),
	s("argparse", "Command-Line Arguments", "import argparse", "", "parser = argparse.ArgumentParser(description='${1:description}')",
	  "parser.add_argument('${2:name}')", "args = parser.parse_args()$0"),
	s("todo", "TODO Comment", "# TODO: $0"),
]

GO = [
	s("main", "Main Function", "package main", "", "import \"fmt\"", "", "func main() {", "\t${0:fmt.Println(\"Hello\")}", "}"),
	s("func", "Function", "func ${1:name}(${2}) ${3:error} {", "\t$0", "}"),
	s("meth", "Method", "func (${1:r} *${2:Type}) ${3:name}(${4}) ${5:error} {", "\t$0", "}"),
	s("for", "For Loop", "for ${1:i} := 0; $1 < ${2:n}; $1++ {", "\t$0", "}"),
	s("forr", "For Range Loop", "for ${1:_}, ${2:v} := range ${3:items} {", "\t$0", "}"),
	s("if", "If Statement", "if ${1:condition} {", "\t$0", "}"),
	s("iferr", "Return Error", "if err != nil {", "\treturn ${1:err}", "}"),
	s("switch", "Switch Statement", "switch ${1:value} {", "case ${2:x}:", "\t$0", "default:", "}"),
	s("struct", "Struct", "type ${1:Name} struct {", "\t${0:Field string}", "}"),
	s("interface", "Interface", "type ${1:Name} interface {", "\t${0:Method() error}", "}"),
	s("pf", "Print Formatted", "fmt.Printf(\"${1:%v}\\n\", ${2:value})"),
	s("pl", "Print to Console", "fmt.Println($0)"),
	s("go", "Goroutine", "go func() {", "\t$0", "}()"),
	s("test", "Test Function", "func Test${1:Name}(t *testing.T) {", "\t$0", "}"),
]

RUST = [
	s("main", "Main Function", "fn main() {", "\t${0:println!(\"Hello\");}", "}"),
	s("fn", "Function", "fn ${1:name}(${2}) -> ${3:()} {", "\t$0", "}"),
	s("pfn", "Public Function", "pub fn ${1:name}(${2}) -> ${3:()} {", "\t$0", "}"),
	s("struct", "Struct", "#[derive(Debug)]", "struct ${1:Name} {", "\t${0:field: i32},", "}"),
	s("enum", "Enum", "#[derive(Debug)]", "enum ${1:Name} {", "\t${0:Variant},", "}"),
	s("impl", "Implementation", "impl ${1:Name} {", "\t$0", "}"),
	s("trait", "Trait", "trait ${1:Name} {", "\t$0", "}"),
	s("for", "For Loop", "for ${1:item} in ${2:items} {", "\t$0", "}"),
	s("if", "If Statement", "if ${1:condition} {", "\t$0", "}"),
	s("match", "Match Expression", "match ${1:value} {", "\t${2:pattern} => $3,", "\t_ => $0,", "}"),
	s("iflet", "If Let", "if let Some(${1:x}) = ${2:option} {", "\t$0", "}"),
	s("println", "Print to Console", "println!(\"${1:{}}\", $0);"),
	s("test", "Test Function", "#[test]", "fn ${1:name}() {", "\t$0", "}"),
	s("tests", "Test Module", "#[cfg(test)]", "mod tests {", "\tuse super::*;", "", "\t#[test]", "\tfn ${1:works}() {", "\t\t$0", "\t}", "}"),
]

SWIFT = [
	s("func", "Function", "func ${1:name}(${2}) ${3:-> Void }{", "\t$0", "}"),
	s("class", "Class", "class ${1:Name} {", "\tinit(${2}) {", "\t\t$0", "\t}", "}"),
	s("struct", "Struct", "struct ${1:Name} {", "\t$0", "}"),
	s("enum", "Enum", "enum ${1:Name} {", "\tcase ${0:value}", "}"),
	s("for", "For-In Loop", "for ${1:item} in ${2:items} {", "\t$0", "}"),
	s("if", "If Statement", "if ${1:condition} {", "\t$0", "}"),
	s("iflet", "If Let", "if let ${1:value} = ${2:optional} {", "\t$0", "}"),
	s("guard", "Guard", "guard ${1:condition} else {", "\t${0:return}", "}"),
	s("switch", "Switch Statement", "switch ${1:value} {", "case ${2:pattern}:", "\t$0", "default:", "\tbreak", "}"),
	s("print", "Print to Console", "print($0)"),
]

DART = [
	s("main", "Main Function", "void main() {", "\t$0", "}"),
	s("fn", "Function", "${1:void} ${2:name}(${3}) {", "\t$0", "}"),
	s("class", "Class", "class ${1:Name} {", "\t${1}(${2});", "\t$0", "}"),
	s("for", "For Loop", "for (var ${1:i} = 0; $1 < ${2:count}; $1++) {", "\t$0", "}"),
	s("forin", "For-In Loop", "for (final ${1:item} in ${2:items}) {", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("stless", "Stateless Widget", "class ${1:Name} extends StatelessWidget {", "\tconst $1({super.key});", "", "\t@override",
	  "\tWidget build(BuildContext context) {", "\t\treturn ${0:const Placeholder()};", "\t}", "}"),
	s("print", "Print to Console", "print($0);"),
]

LUA = [
	s("fn", "Function", "local function ${1:name}(${2})", "\t$0", "end"),
	s("for", "For Loop", "for ${1:i} = ${2:1}, ${3:10} do", "\t$0", "end"),
	s("forp", "For-Each Loop", "for ${1:key}, ${2:value} in pairs(${3:t}) do", "\t$0", "end"),
	s("fori", "For Loop with Index", "for ${1:i}, ${2:v} in ipairs(${3:t}) do", "\t$0", "end"),
	s("if", "If Statement", "if ${1:condition} then", "\t$0", "end"),
	s("ifelse", "If-Else Statement", "if ${1:condition} then", "\t$2", "else", "\t$0", "end"),
	s("while", "While Loop", "while ${1:condition} do", "\t$0", "end"),
	s("local", "Variable", "local ${1:name} = ${0:value}"),
	s("print", "Print to Console", "print($0)"),
]

RUBY = [
	s("def", "Method", "def ${1:name}${2:(args)}", "\t$0", "end"),
	s("class", "Class", "class ${1:Name}", "\tdef initialize(${2})", "\t\t$0", "\tend", "end"),
	s("module", "Module", "module ${1:Name}", "\t$0", "end"),
	s("each", "For-Each Loop", "${1:items}.each do |${2:item}|", "\t$0", "end"),
	s("if", "If Statement", "if ${1:condition}", "\t$0", "end"),
	s("unless", "Unless", "unless ${1:condition}", "\t$0", "end"),
	s("begin", "Begin-Rescue", "begin", "\t$1", "rescue ${2:StandardError} => ${3:e}", "\t$0", "end"),
	s("puts", "Print to Console", "puts $0"),
]

PHP = [
	s("php", "PHP Tag", "<?php", "", "$0"),
	s("fn", "Function", "function ${1:name}(${2}): ${3:void}", "{", "\t$0", "}"),
	s("class", "Class", "class ${1:Name}", "{", "\tpublic function __construct(${2})", "\t{", "\t\t$0", "\t}", "}"),
	s("foreach", "For-Each Loop", "foreach (\\$${1:items} as \\$${2:item}) {", "\t$0", "}"),
	s("for", "For Loop", "for (\\$${1:i} = 0; \\$$1 < ${2:count}; \\$$1++) {", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("try", "Try-Catch", "try {", "\t$1", "} catch (${2:Exception} \\$${3:e}) {", "\t$0", "}"),
	s("echo", "Print to Console", "echo $0;"),
	s("vd", "Dump Variable", "var_dump($0);"),
]

SHELL = [
	s("bash", "Shebang", "#!/usr/bin/env bash", "set -euo pipefail", "", "$0"),
	s("if", "If Statement", "if [[ ${1:condition} ]]; then", "\t$0", "fi"),
	s("ifelse", "If-Else Statement", "if [[ ${1:condition} ]]; then", "\t$2", "else", "\t$0", "fi"),
	s("for", "For Loop", "for ${1:item} in ${2:items}; do", "\t$0", "done"),
	s("fori", "For Range Loop", "for ((${1:i} = 0; $1 < ${2:10}; $1++)); do", "\t$0", "done"),
	s("while", "While Loop", "while ${1:condition}; do", "\t$0", "done"),
	s("fn", "Function", "${1:name}() {", "\t$0", "}"),
	s("case", "Switch Statement", "case \"${1:\\$value}\" in", "\t${2:pattern})", "\t\t$0", "\t\t;;", "\t*)", "\t\t;;", "esac"),
	s("readlines", "Read Lines", "while IFS= read -r ${1:line}; do", "\t$0", "done < \"${2:file}\""),
	s("echo", "Print to Console", "echo \"$0\""),
]

POWERSHELL = [
	s("func", "Function", "function ${1:Verb-Noun} {", "\tparam(", "\t\t[string]\\$${2:Name}", "\t)", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("foreach", "For-Each Loop", "foreach (\\$${1:item} in \\$${2:items}) {", "\t$0", "}"),
	s("for", "For Loop", "for (\\$${1:i} = 0; \\$$1 -lt ${2:10}; \\$$1++) {", "\t$0", "}"),
	s("try", "Try-Catch", "try {", "\t$1", "} catch {", "\t$0", "}"),
	s("switch", "Switch Statement", "switch (${1:value}) {", "\t${2:pattern} { $0 }", "\tdefault { }", "}"),
	s("write", "Print to Console", "Write-Host $0"),
]

HTML = [
	s("html5", "HTML Document", "<!DOCTYPE html>", "<html lang=\"${1:en}\">", "<head>", "\t<meta charset=\"UTF-8\">",
	  "\t<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">", "\t<title>${2:Document}</title>", "</head>", "<body>", "\t$0", "</body>", "</html>"),
	s("link:css", "Stylesheet Link", "<link rel=\"stylesheet\" href=\"${1:style.css}\">"),
	s("script:src", "Script Tag", "<script src=\"${1:script.js}\"></script>"),
	s("form", "Form", "<form action=\"${1}\" method=\"${2|post,get|}\">", "\t$0", "</form>"),
	s("table", "Table", "<table>", "\t<thead>", "\t\t<tr><th>${1:Header}</th></tr>", "\t</thead>", "\t<tbody>", "\t\t<tr><td>$0</td></tr>", "\t</tbody>", "</table>"),
	s("img", "Image", "<img src=\"${1}\" alt=\"${2}\">"),
	s("a", "Link", "<a href=\"${1}\">$0</a>"),
	s("comment", "Comment", "<!-- $0 -->"),
]

CSS = [
	s("media", "Media Query", "@media (max-width: ${1:768px}) {", "\t$0", "}"),
	s("flex", "Flex Container", "display: flex;", "align-items: ${1:center};", "justify-content: ${2:center};"),
	s("grid", "Grid Container", "display: grid;", "grid-template-columns: ${1:repeat(3, 1fr)};", "gap: ${2:16px};"),
	s("kf", "Keyframes", "@keyframes ${1:name} {", "\tfrom { $2 }", "\tto { $0 }", "}"),
	s("var", "Custom Property", "--${1:name}: ${0:value};"),
	s("import", "Import", "@import url('${1:file.css}');"),
	s("font", "Font Face", "@font-face {", "\tfont-family: '${1:Name}';", "\tsrc: url('${2:font.woff2}') format('woff2');", "}"),
	s("center", "Center Content", "position: absolute;", "top: 50%;", "left: 50%;", "transform: translate(-50%, -50%);"),
]

SCSS = CSS + [
	s("mixin", "Mixin", "@mixin ${1:name}(${2}) {", "\t$0", "}"),
	s("include", "Include Mixin", "@include ${1:name}($0);"),
	s("each", "For-Each Loop", "@each \\$${1:item} in ${2:list} {", "\t$0", "}"),
]

SQL = [
	s("sel", "Select", "SELECT ${1:*}", "FROM ${2:table}", "WHERE ${0:condition};"),
	s("ins", "Insert", "INSERT INTO ${1:table} (${2:columns})", "VALUES (${0:values});"),
	s("upd", "Update", "UPDATE ${1:table}", "SET ${2:column} = ${3:value}", "WHERE ${0:condition};"),
	s("del", "Delete", "DELETE FROM ${1:table}", "WHERE ${0:condition};"),
	s("create", "Create Table", "CREATE TABLE ${1:name} (", "\tid ${2:INTEGER} PRIMARY KEY,", "\t$0", ");"),
	s("join", "Join", "JOIN ${1:table} ON ${2:a.id} = ${0:b.id}"),
	s("index", "Create Index", "CREATE INDEX ${1:idx_name} ON ${2:table} (${0:column});"),
]

MARKDOWN = [
	s("link", "Link", "[${1:text}](${2:https://})"),
	s("img", "Image", "![${1:alt}](${2:path})"),
	s("code", "Code Block", "```${1:language}", "$0", "```"),
	s("table", "Table", "| ${1:Column} | ${2:Column} |", "| --- | --- |", "| $3 | $0 |"),
	s("task", "Task List", "- [ ] $0"),
	s("details", "Collapsible Section", "<details>", "<summary>${1:Summary}</summary>", "", "$0", "", "</details>"),
	s("note", "Note", "> [!NOTE]", "> $0"),
]

DOCKER = [
	s("from", "Base Image", "FROM ${1:node:20-alpine}"),
	s("node", "Node.js Image", "FROM node:${1:20}-alpine", "WORKDIR /app", "COPY package*.json ./", "RUN npm ci", "COPY . .", "CMD [\"${2:npm}\", \"${3:start}\"]"),
	s("run", "Run Command", "RUN ${0:command}"),
	s("copy", "Copy Files", "COPY ${1:src} ${2:dest}"),
	s("env", "Environment Variable", "ENV ${1:NAME}=${0:value}"),
]

CMAKE = [
	s("min", "CMake Minimum Version", "cmake_minimum_required(VERSION ${1:3.21})"),
	s("findpkg", "Find Package", "find_package(${1:Qt6} REQUIRED COMPONENTS ${0:Widgets})"),
	s("link", "Link Libraries", "target_link_libraries(${1:target} PRIVATE ${0:lib})"),
	s("inc", "Include Directories", "target_include_directories(${1:target} PRIVATE ${0:include})"),
	s("if", "If Statement", "if(${1:condition})", "\t$0", "endif()"),
	s("foreach", "For-Each Loop", "foreach(${1:item} IN LISTS ${2:list})", "\t$0", "endforeach()"),
	s("msg", "Print to Console", "message(STATUS \"$0\")"),
]

MAKEFILE = [
	s("target", "Target", "${1:target}: ${2:dependencies}", "\t$0"),
	s("phony", "Phony Target", ".PHONY: ${1:clean}", "$1:", "\t$0"),
]

YAML = [
	s("gha", "GitHub Actions Workflow", "name: ${1:CI}", "on: [push, pull_request]", "jobs:", "  ${2:build}:", "    runs-on: ${3:ubuntu-latest}", "    steps:",
	  "      - uses: actions/checkout@v4", "      - run: ${0:echo hello}"),
	s("compose", "Docker Compose Service", "services:", "  ${1:app}:", "    image: ${2:image}", "    ports:", "      - \"${3:8080}:${4:8080}\""),
]

VUE = [
	s("vue", "Vue Component", "<template>", "\t<div>$0</div>", "</template>", "", "<script setup>", "</script>", "", "<style scoped>", "</style>"),
]

KOTLIN_EXTRA = [
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("while", "While Loop", "while (${1:condition}) {", "\t$0", "}"),
	s("try", "Try-Catch", "try {", "\t$1", "} catch (${2:e}: ${3:Exception}) {", "\t$0", "}"),
	s("interface", "Interface", "interface ${1:Name} {", "\t$0", "}"),
	s("enum", "Enum", "enum class ${1:Name} {", "\t${0:VALUE}", "}"),
	s("object", "Object", "object ${1:Name} {", "\t$0", "}"),
	s("val", "Constant", "val ${1:name} = ${0:value}"),
	s("var", "Variable", "var ${1:name} = ${0:value}"),
	s("test", "Test Function", "@Test", "fun ${1:name}() {", "\t$0", "}"),
]

JAVA_EXTRA = [
	s("while", "While Loop", "while (${1:condition}) {", "\t$0", "}"),
	s("ifelse", "If-Else Statement", "if (${1:condition}) {", "\t$2", "} else {", "\t$0", "}"),
	s("switch", "Switch Statement", "switch (${1:value}) {", "\tcase ${2:value} -> $3;", "\tdefault -> $0;", "}"),
	s("method", "Method", "${1:public} ${2:void} ${3:name}(${4}) {", "\t$0", "}"),
	s("ctor", "Constructor", "public ${1:$TM_FILENAME_BASE}(${2}) {", "\t$0", "}"),
	s("interface", "Interface", "public interface ${1:$TM_FILENAME_BASE} {", "\t$0", "}"),
	s("enum", "Enum", "public enum ${1:$TM_FILENAME_BASE} {", "\t${0:VALUE}", "}"),
	s("record", "Record", "public record ${1:$TM_FILENAME_BASE}(${0:String name}) {}"),
	s("test", "Test Function", "@Test", "void ${1:name}() {", "\t$0", "}"),
	s("lambda", "Lambda", "(${1:x}) -> ${0:x}"),
]

CSHARP_EXTRA = [
	s("while", "While Loop", "while (${1:condition})", "{", "\t$0", "}"),
	s("ifelse", "If-Else Statement", "if (${1:condition})", "{", "\t$2", "}", "else", "{", "\t$0", "}"),
	s("switch", "Switch Statement", "switch (${1:value})", "{", "\tcase ${2:value}:", "\t\t$0", "\t\tbreak;", "\tdefault:", "\t\tbreak;", "}"),
	s("interface", "Interface", "public interface ${1:IName}", "{", "\t$0", "}"),
	s("enum", "Enum", "public enum ${1:Name}", "{", "\t${0:Value}", "}"),
	s("record", "Record", "public record ${1:Name}(${0:string Value});"),
	s("method", "Method", "public ${1:void} ${2:Name}(${3})", "{", "\t$0", "}"),
	s("using", "Using Statement", "using (var ${1:resource} = ${2:new Resource()})", "{", "\t$0", "}"),
	s("async", "Async Method", "public async Task${1:<T>} ${2:Name}Async(${3})", "{", "\t$0", "}"),
	s("test", "Test Function", "[Fact]", "public void ${1:Name}()", "{", "\t$0", "}"),
]

C_EXTRA = [
	s("do", "Do-While Loop", "do {", "\t$0", "} while (${1:condition});"),
	s("elif", "Else If", "else if (${1:condition}) {", "\t$0", "}"),
	s("enum", "Enum", "enum ${1:Name} {", "\t${0:VALUE},", "};"),
	s("fn", "Function", "${1:void} ${2:name}(${3:void}) {", "\t$0", "}"),
	s("guard", "Include Guard", "#ifndef ${1:${TM_FILENAME_BASE/(.*)/${1:/upcase}/}_H}", "#define $1", "", "$0", "", "#endif // $1"),
	s("#def", "Define Macro", "#define ${1:NAME} ${0:value}"),
	s("malloc", "Allocate Memory", "${1:int} *${2:p} = malloc(${3:count} * sizeof($1));", "if (!$2) {", "\t${0:return -1;}", "}"),
	s("typedef", "Type Alias", "typedef struct ${1:Name} {", "\t$0", "} $1;"),
]

CPP_EXTRA = [
	s("do", "Do-While Loop", "do {", "\t$0", "} while (${1:condition});"),
	s("elif", "Else If", "else if (${1:condition}) {", "\t$0", "}"),
	s("try", "Try-Catch", "try {", "\t$1", "} catch (const ${2:std::exception} &${3:e}) {", "\t$0", "}"),
	s("enum", "Enum", "enum class ${1:Name} {", "\t${0:Value},", "};"),
	s("fn", "Function", "${1:void} ${2:name}(${3}) {", "\t$0", "}"),
	s("tmpl", "Template", "template <typename ${1:T}>", "$0"),
	s("guard", "Include Guard", "#ifndef ${1:${TM_FILENAME_BASE/(.*)/${1:/upcase}/}_H}", "#define $1", "", "$0", "", "#endif // $1"),
	s("uptr", "Unique Pointer", "auto ${1:ptr} = std::make_unique<${2:Type}>(${0});"),
	s("sptr", "Shared Pointer", "auto ${1:ptr} = std::make_shared<${2:Type}>(${0});"),
	s("vec", "Vector", "std::vector<${1:int}> ${0:values};"),
	s("cerr", "Print Error to Console", "std::cerr << ${0} << '\\n';"),
	s("test", "Test Case", "TEST(${1:Suite}, ${2:Name}) {", "\t$0", "}"),
]

R_LANG = [
	s("fun", "Function", "${1:name} <- function(${2}) {", "\t$0", "}"),
	s("for", "For Loop", "for (${1:i} in ${2:seq_len(n)}) {", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("lib", "Import", "library(${0:package})"),
]

JULIA = [
	s("fn", "Function", "function ${1:name}(${2})", "\t$0", "end"),
	s("for", "For Loop", "for ${1:i} in ${2:1:n}", "\t$0", "end"),
	s("if", "If Statement", "if ${1:condition}", "\t$0", "end"),
	s("struct", "Struct", "struct ${1:Name}", "\t${0:field}", "end"),
]

ZIG = [
	s("main", "Main Function", "const std = @import(\"std\");", "", "pub fn main() !void {", "\t$0", "}"),
	s("fn", "Function", "fn ${1:name}(${2}) ${3:void} {", "\t$0", "}"),
	s("for", "For Loop", "for (${1:items}) |${2:item}| {", "\t$0", "}"),
	s("test", "Test Function", "test \"${1:name}\" {", "\t$0", "}"),
]

SCALA = [
	s("main", "Main Function", "@main def ${1:run}(): Unit =", "\t$0"),
	s("def", "Function", "def ${1:name}(${2}): ${3:Unit} =", "\t$0"),
	s("class", "Class", "class ${1:Name}(${2}):", "\t$0"),
	s("case", "Case Class", "case class ${1:Name}(${0:value: Int})"),
	s("match", "Match Expression", "${1:value} match", "\tcase ${2:x} => $3", "\tcase _ => $0"),
]

HASKELL = [
	s("main", "Main Function", "main :: IO ()", "main = do", "\t$0"),
	s("fn", "Function", "${1:name} :: ${2:Int -> Int}", "$1 ${3:x} = ${0:x}"),
	s("data", "Data Type", "data ${1:Name} = ${0:Constructor}"),
]

ELIXIR = [
	s("def", "Function", "def ${1:name}(${2}) do", "\t$0", "end"),
	s("defmodule", "Module", "defmodule ${1:Name} do", "\t$0", "end"),
	s("case", "Switch Statement", "case ${1:value} do", "\t${2:pattern} -> $0", "end"),
	s("io", "Print to Console", "IO.puts($0)"),
]

PERL = [
	s("sub", "Function", "sub ${1:name} {", "\tmy (${2:\\$arg}) = @_;", "\t$0", "}"),
	s("for", "For-Each Loop", "foreach my \\$${1:item} (@${2:items}) {", "\t$0", "}"),
	s("if", "If Statement", "if (${1:condition}) {", "\t$0", "}"),
	s("print", "Print to Console", "print \"$0\\n\";"),
]

GROOVY = [
	s("task", "Gradle Task", "tasks.register('${1:name}') {", "\tdoLast {", "\t\t$0", "\t}", "}"),
	s("dep", "Dependency", "implementation '${0:group:name:version}'"),
	s("def", "Function", "def ${1:name}(${2}) {", "\t$0", "}"),
]

LANGUAGES = {
	"c": C_LIKE_LOOPS + C_EXTRA,
	"cpp": C_LIKE_LOOPS + CPP_EXTRA,
	"csharp": CSHARP_EXTRA,
	"java": JAVA_EXTRA,
	"kotlin": KOTLIN_EXTRA,
	"python": PYTHON,
	"javascript": JS,
	"typescript": JS + TS_EXTRA,
	"javascriptreact": JS + REACT,
	"typescriptreact": JS + TS_EXTRA + REACT,
	"go": GO,
	"rust": RUST,
	"swift": SWIFT,
	"dart": DART,
	"lua": LUA,
	"ruby": RUBY,
	"php": PHP,
	"shellscript": SHELL,
	"zsh": SHELL,
	"powershell": POWERSHELL,
	"html": HTML,
	"vue": VUE + HTML,
	"css": CSS,
	"scss": SCSS,
	"sql": SQL,
	"markdown": MARKDOWN,
	"dockerfile": DOCKER,
	"cmake": CMAKE,
	"makefile": MAKEFILE,
	"yaml": YAML,
	"r": R_LANG,
	"julia": JULIA,
	"zig": ZIG,
	"scala": SCALA,
	"haskell": HASKELL,
	"elixir": ELIXIR,
	"perl": PERL,
	"groovy": GROOVY,
	"objective-c": C_LIKE_LOOPS + C_EXTRA,
}


def main():
	os.makedirs(OUT, exist_ok=True)
	added = 0
	for language, snippets in LANGUAGES.items():
		path = os.path.join(OUT, f"{language}.json")
		data = json.load(open(path, encoding="utf-8")) if os.path.exists(path) else {}
		prefixes = {v.get("prefix") for v in data.values()}
		for prefix, description, body in snippets:
			if prefix in prefixes:
				continue
			name = description
			n = 2
			while name in data:
				name = f"{description} {n}"
				n += 1
			data[name] = {"prefix": prefix, "body": body, "description": description}
			prefixes.add(prefix)
			added += 1
		with open(path, "w", encoding="utf-8", newline="\n") as f:
			json.dump(data, f, ensure_ascii=False, indent="\t")
			f.write("\n")
	# Every bundled description, for lupdate.
	descriptions = set()
	total = 0
	for name in sorted(os.listdir(OUT)):
		if name.endswith(".json"):
			for v in json.load(open(os.path.join(OUT, name), encoding="utf-8")).values():
				descriptions.add(v.get("description", ""))
				total += 1
	descriptions.discard("")
	lines = ["// Generated by scripts/snippets.py - do not edit.", "// Descriptions of the bundled snippets, for translation.",
		"#include <QtGlobal>", "", "[[maybe_unused]] static const char *const kSnippetDescriptions[] = {"]
	for d in sorted(descriptions):
		lines.append("\tQT_TRANSLATE_NOOP(\"Snippets\", " + json.dumps(d, ensure_ascii=False) + "),")
	lines.append("};")
	with open(os.path.join(ROOT, "src", "editor", "SnippetStrings.cpp"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(lines) + "\n")
	print(f"{added} snippets added; {total} bundled snippets in {len(LANGUAGES)}+ languages, {len(descriptions)} descriptions")


if __name__ == "__main__":
	main()
