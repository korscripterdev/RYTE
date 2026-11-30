#!/usr/bin/env python3
"""Read-only maintenance report for the RYTE sources. It changes nothing.

    python3 scripts/maintenance.py                  # summary: sizes, big files, long functions
    python3 scripts/maintenance.py files [--min N]  # files with N+ lines (default 500)
    python3 scripts/maintenance.py functions [--min N]   # C++/Rust functions with N+ lines (default 120)
    python3 scripts/maintenance.py duplicates [--lines N] # identical N-line blocks in different places (default 12)
    python3 scripts/maintenance.py cycles           # #include cycles between src/ headers
    python3 scripts/maintenance.py unused           # functions declared in a header and named nowhere else
    python3 scripts/maintenance.py strings          # user-visible string literals not passed through tr()
    python3 scripts/maintenance.py translations     # scripts/translations.py check
    python3 scripts/maintenance.py status           # also builds and runs ctest and cargo test (writes build/ only)
    python3 scripts/maintenance.py report [out.md]  # everything above but status, as Markdown
    python3 scripts/maintenance.py --self-test

"unused" and "strings" list candidates for a person to check: Qt slots, invokable methods, platform-only
code and extension APIs can be reached without their name appearing in the sources.
"""

import os
import re
import subprocess
import sys
from collections import defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE_DIRS = ("src", "cli/src", "tests")
EXTENSIONS = (".cpp", ".h", ".hpp", ".mm", ".rs", ".c")


def sources():
	for top in SOURCE_DIRS:
		for dirpath, _, names in os.walk(os.path.join(ROOT, top)):
			for name in sorted(names):
				if name.endswith(EXTENSIONS):
					yield os.path.relpath(os.path.join(dirpath, name), ROOT)


def read(path):
	with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
		return f.read()


def line_counts():
	return {p: read(p).count("\n") + 1 for p in sources()}


# A function starts on a line that ends with "{" (or whose next line is "{") after a parameter list, at the
# top level or one level into a class / impl / namespace; it ends at the matching brace.
CPP_START = re.compile(r"^(?:[\w:<>,*&~\s]+?)\b([\w:~]+)\s*\([^;]*\)\s*(?:const)?\s*(?:override)?\s*(?:noexcept)?\s*(?:->\s*[\w:<>]+)?\s*\{?\s*$")
RUST_START = re.compile(r"^\s*(?:pub(?:\([\w:]+\))?\s+)?(?:async\s+)?fn\s+(\w+)")
CONTROL = {"if", "for", "while", "switch", "catch", "return", "else", "do"}


def strip_strings(line):
	line = re.sub(r'"(?:\\.|[^"\\])*"', '""', line)
	line = re.sub(r"'(?:\\.|[^'\\])'", "''", line)
	return line.split("//")[0]


def functions(path, text=None):
	"""(name, first line, length) for each function body in a file."""
	text = read(path) if text is None else text
	lines = text.split("\n")
	rust = path.endswith(".rs")
	out = []
	i = 0
	while i < len(lines):
		raw = lines[i]
		code = strip_strings(raw)
		m = (RUST_START if rust else CPP_START).match(code)
		name = m.group(1) if m else None
		if name and name.split("::")[-1] not in CONTROL and not code.lstrip().startswith(("#", "return")):
			j = i
			while j < len(lines) and "{" not in strip_strings(lines[j]) and j - i < 6:
				if ";" in strip_strings(lines[j]):
					break
				j += 1
			if j < len(lines) and "{" in strip_strings(lines[j]) and ";" not in strip_strings(lines[j]).split("{")[0]:
				depth = 0
				k = j
				while k < len(lines):
					c = strip_strings(lines[k])
					depth += c.count("{") - c.count("}")
					if depth <= 0 and k > j or (depth == 0 and c.count("}") and k == j):
						break
					k += 1
				out.append((name, i + 1, k - i + 1))
				i = k + 1
				continue
		i += 1
	return out


def long_functions(minimum):
	hits = []
	for p in sources():
		for name, line, length in functions(p):
			if length >= minimum:
				hits.append((length, p, line, name))
	return sorted(hits, reverse=True)


def duplicates(size):
	"""Blocks of `size` identical non-trivial lines found in more than one place."""
	seen = defaultdict(list)
	for p in sources():
		lines = [l.strip() for l in read(p).split("\n")]
		for i in range(len(lines) - size + 1):
			block = lines[i:i + size]
			meaningful = [l for l in block if len(l) > 3 and l not in ("{", "}", "};", "} else {", "break;", "return;")]
			if len(meaningful) < size * 3 // 4:
				continue
			seen["\n".join(block)].append((p, i + 1))
	groups = []
	for block, places in seen.items():
		files = {p for p, _ in places}
		if len(places) > 1:
			groups.append((len(places), sorted(places), block))
	# Overlapping windows of one long copy count once: keep the first window of each run.
	groups.sort(key=lambda g: (-g[0], g[1]))
	kept, covered = [], set()
	for n, places, block in groups:
		key = tuple(places)
		if any((p, l - d) in covered for p, l in places for d in range(1, size)):
			covered.update(places)
			continue
		covered.update(places)
		kept.append((n, places, block))
	return kept


def include_graph():
	graph = defaultdict(set)
	for p in sources():
		if not p.startswith("src/"):
			continue
		for m in re.finditer(r'^#include "([^"]+)"', read(p), re.M):
			target = "src/" + m.group(1)
			if os.path.exists(os.path.join(ROOT, target)):
				graph[p].add(target)
	return graph


def cycles(graph=None):
	"""Header include cycles (each reported once, smallest file first)."""
	graph = include_graph() if graph is None else graph
	found = set()
	state = {}
	stack = []

	def visit(node):
		state[node] = 1
		stack.append(node)
		for nxt in sorted(graph.get(node, ())):
			if state.get(nxt) == 1:
				cycle = stack[stack.index(nxt):]
				start = cycle.index(min(cycle))
				found.add(tuple(cycle[start:] + cycle[:start]))
			elif nxt not in state:
				visit(nxt)
		stack.pop()
		state[node] = 2

	for node in sorted(graph):
		if node not in state:
			visit(node)
	return sorted(found)


def unused():
	"""Functions declared in src/ headers whose name appears in no other place."""
	texts = {p: read(p) for p in sources()}
	words = defaultdict(int)
	for t in texts.values():
		for w in re.findall(r"\b[A-Za-z_]\w*\b", t):
			words[w] += 1
	hits = []
	for p, t in texts.items():
		if not p.endswith(".h") or not p.startswith("src/"):
			continue
		if "Q_OBJECT" in t and ("slots:" in t or "Q_INVOKABLE" in t):
			continue  # slots and invokables are called by name from QML, scripts and connections
		for m in re.finditer(r"^\s*(?:static\s+|virtual\s+|inline\s+)*[\w:<>*&\s]+?\b([a-z]\w+)\s*\([^;{]*\)\s*(?:const)?\s*;", t, re.M):
			name = m.group(1)
			if words[name] <= 1 and name not in ("main",):
				hits.append((p, name))
	return hits


USER_TEXT = re.compile(r'(?:setText|setToolTip|setWindowTitle|setPlaceholderText|addAction|QLabel|QPushButton|QMessageBox::\w+)\s*\([^)]*?"([A-Za-z][^"]{3,})"')


def strings():
	"""String literals handed to widgets without tr() around them."""
	hits = []
	for p in sources():
		if not p.endswith((".cpp", ".mm")) or not p.startswith("src/"):
			continue
		for n, line in enumerate(read(p).split("\n"), 1):
			for m in USER_TEXT.finditer(line):
				before = line[:m.start(1)]
				if "tr(" in before[-40:] or "QT_TR_NOOP" in before or "QStringLiteral" in before[-20:] or "translate(" in before:
					continue
				hits.append((p, n, m.group(1)))
	return hits


def translations():
	return subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "translations.py"), "check"], capture_output=True, text=True).stdout


def summary(counts):
	total = sum(counts.values())
	sizes = sorted(counts.values())
	lines = [
		f"Source files: {len(counts)} ({', '.join(SOURCE_DIRS)}), {total} lines",
		f"Largest: {max(counts, key=counts.get)} ({max(sizes)} lines)",
		"Files with 500+ / 1,000+ / 2,000+ lines: %d / %d / %d" % tuple(sum(1 for s in sizes if s >= n) for n in (500, 1000, 2000)),
	]
	return "\n".join(lines)


def status():
	steps = [
		["cmake", "--build", "--preset", "release"],
		["ctest", "--test-dir", os.path.join("build", platform_dir(), "release")],
		["cargo", "test", "--quiet", "--manifest-path", "cli/Cargo.toml"],
	]
	for cmd in steps:
		r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
		tail = (r.stdout + r.stderr).strip().split("\n")[-3:]
		print(("ok  " if r.returncode == 0 else "FAIL") + "  " + " ".join(cmd))
		for t in tail:
			print("      " + t)


def platform_dir():
	return {"darwin": "Darwin", "win32": "Windows"}.get(sys.platform, "Linux")


def report(path=None):
	counts = line_counts()
	out = ["# RYTE maintenance report", "", "```", summary(counts), "```", "", "## Files with 1,000+ lines", ""]
	out += [f"- `{p}` {n}" for p, n in sorted(counts.items(), key=lambda x: -x[1]) if n >= 1000]
	out += ["", "## Functions with 150+ lines", ""]
	out += [f"- `{p}:{l}` {name}() {n} lines" for n, p, l, name in long_functions(150)]
	out += ["", "## Include cycles", ""]
	out += [f"- {' → '.join(c)}" for c in cycles()] or ["- none"]
	dups = duplicates(12)
	out += ["", f"## Repeated 12-line blocks ({len(dups)})", ""]
	out += [f"- {n}× " + ", ".join(f"`{p}:{l}`" for p, l in places[:4]) for n, places, _ in dups[:40]]
	out += ["", "## Untranslated widget text candidates", ""]
	out += [f"- `{p}:{n}` \"{s}\"" for p, n, s in strings()[:80]] or ["- none"]
	out += ["", "## Translations", "", "```", translations().strip(), "```", ""]
	text = "\n".join(out)
	if path:
		with open(path, "w", encoding="utf-8") as f:
			f.write(text)
		print(f"wrote {path}")
	else:
		print(text)


def self_test():
	cpp = "int Foo::bar(int a) const\n{\n\tif (a) {\n\t\treturn 1;\n\t}\n\treturn \"}\" [0];\n}\nvoid baz();\n"
	assert functions("x.cpp", cpp) == [("Foo::bar", 1, 7)], functions("x.cpp", cpp)
	rs = "impl A {\n    pub(super) fn go(&self) -> u8 {\n        if true { 1 } else { 2 }\n    }\n}\n"
	assert functions("x.rs", rs) == [("go", 2, 3)], functions("x.rs", rs)
	assert cycles({"a.h": {"b.h"}, "b.h": {"c.h"}, "c.h": {"a.h"}, "d.h": {"a.h"}}) == [("a.h", "b.h", "c.h")]
	assert cycles({"a.h": {"b.h"}, "b.h": set()}) == []
	print("self-test ok")


def arg(name, default):
	return int(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default


def main():
	cmd = sys.argv[1] if len(sys.argv) > 1 else ""
	if cmd == "--self-test":
		self_test()
	elif cmd == "files":
		for p, n in sorted(line_counts().items(), key=lambda x: -x[1]):
			if n >= arg("--min", 500):
				print(f"{n:6}  {p}")
	elif cmd == "functions":
		for n, p, l, name in long_functions(arg("--min", 120)):
			print(f"{n:5}  {p}:{l}  {name}")
	elif cmd == "duplicates":
		for n, places, block in duplicates(arg("--lines", 12)):
			print(f"{n}x  " + "  ".join(f"{p}:{l}" for p, l in places))
	elif cmd == "cycles":
		for c in cycles():
			print(" -> ".join(c))
	elif cmd == "unused":
		for p, name in unused():
			print(f"{p}  {name}")
	elif cmd == "strings":
		for p, n, s in strings():
			print(f"{p}:{n}  {s}")
	elif cmd == "translations":
		print(translations())
	elif cmd == "status":
		status()
	elif cmd == "report":
		report(sys.argv[2] if len(sys.argv) > 2 else None)
	else:
		counts = line_counts()
		print(summary(counts))
		print("\nLongest functions:")
		for n, p, l, name in long_functions(200)[:15]:
			print(f"{n:5}  {p}:{l}  {name}")


if __name__ == "__main__":
	main()
