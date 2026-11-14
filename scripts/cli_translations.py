#!/usr/bin/env python3
"""Checks that every string the terminal UI (cli/) passes to tr() / trf(), and every command
title and menu name, has an entry in cli/src/i18n_table.rs with all nine translations.

    python3 scripts/cli_translations.py check
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "cli", "src")


def sources():
    found = []
    for path in sorted(glob.glob(os.path.join(SRC, "**", "*.rs"), recursive=True)):
        text = open(path, encoding="utf-8").read()
        found += re.findall(r'\btrf?\(\s*"((?:[^"\\]|\\.)*)"', text)
        if path.endswith("commands.rs"):
            for title, menu in re.findall(r'^\s*"[\w.]+", "((?:[^"\\]|\\.)*)", "(\w+)"', text, re.M):
                found += [title, menu]
    return [s.encode().decode("unicode_escape") if "\\" in s else s for s in dict.fromkeys(found)]


def table():
    text = open(os.path.join(SRC, "i18n_table.rs"), encoding="utf-8").read()
    entries = {}
    for m in re.finditer(r'^\s*\("((?:[^"\\]|\\.)*)", \[(.*)\]\),$', text, re.M):
        values = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2))
        entries[m.group(1).encode().decode("unicode_escape") if "\\" in m.group(1) else m.group(1)] = values
    return entries


def main():
    if sys.argv[1:] != ["check"]:
        print(__doc__)
        return 2
    t = table()
    missing = [s for s in sources() if s not in t]
    incomplete = [k for k, v in t.items() if len(v) != 9 or any(not x for x in v)]
    for s in missing:
        print(f"untranslated: {s}")
    for s in incomplete:
        print(f"incomplete:   {s}")
    print(f"{len(t)} entries, {len(missing)} untranslated, {len(incomplete)} incomplete")
    return 1 if missing or incomplete else 0


if __name__ == "__main__":
    sys.exit(main())
