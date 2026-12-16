"""Translation helper for RYTE's Qt .ts catalogs.

    python scripts/translations.py dump             # write translations/sources.json (unique source strings)
    python scripts/translations.py apply            # fill every ryte_<lang>.ts from translations/strings/<lang>.json
    python scripts/translations.py check            # report missing translations

translations/strings/<lang>.json maps source text -> translation. For plural
("%n") messages the value is a list with one entry per plural form of that
language (Korean/Japanese/Chinese: 1, most European languages: 2, Russian: 3).
"""
import json
import os
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TR = os.path.join(ROOT, "translations")
STRINGS = os.path.join(TR, "strings")


def ts_files():
	for name in sorted(os.listdir(TR)):
		if name.startswith("ryte_") and name.endswith(".ts") and name != "ryte_en.ts":
			yield name[5:-3], os.path.join(TR, name)


def load_tree(path):
	return ET.parse(path)


def dump():
	sources = {}
	for _, path in ts_files():
		for msg in load_tree(path).getroot().iter("message"):
			src = msg.findtext("source")
			sources[src] = msg.get("numerus") == "yes"
		break
	with open(os.path.join(TR, "sources.json"), "w", encoding="utf-8", newline="\n") as f:
		json.dump(sources, f, ensure_ascii=False, indent="\t", sort_keys=True)
	print(f"{len(sources)} unique source strings")


def apply(check_only=False):
	missing_total = 0
	for lang, path in ts_files():
		table_path = os.path.join(STRINGS, f"{lang}.json")
		table = json.load(open(table_path, encoding="utf-8")) if os.path.exists(table_path) else {}
		tree = load_tree(path)
		root = tree.getroot()
		root.set("language", lang)
		missing = []
		for msg in root.iter("message"):
			src = msg.findtext("source")
			tr = msg.find("translation")
			value = table.get(src)
			if value is None:
				missing.append(src)
				continue
			if check_only:
				continue
			for child in list(tr):
				tr.remove(child)
			tr.attrib.pop("type", None)
			tr.text = None
			if msg.get("numerus") == "yes":
				forms = value if isinstance(value, list) else [value]
				for form in forms:
					el = ET.SubElement(tr, "numerusform")
					el.text = form
			else:
				tr.text = value if isinstance(value, str) else value[0]
		if not check_only:
			ET.indent(tree, space="    ")
			# Qt keeps <context> at the left margin. Preserve that layout and let
			# Linguist normalize escaping when available instead of rewriting every line.
			root.text = "\n"
			for context in root.findall("context"):
				ET.indent(context, space="    ")
				context.tail = "\n"
			with open(path, "wb") as f:
				f.write(b'<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE TS>\n')
				tree.write(f, encoding="utf-8", xml_declaration=False)
			formatter = shutil.which("lconvert")
			if formatter:
				subprocess.run([formatter, "-i", path, "-o", path], check=True)
		missing_total += len(missing)
		print(f"{lang}: {len(missing)} missing")
		for m in missing[:10]:
			print("   ", repr(m))
	# English uses native source text except numerus messages. Qt still needs both
	# forms for those; excluding en from the dictionaries must not hide unfinished plurals.
	english_path = os.path.join(TR, "ryte_en.ts")
	english_missing = []
	if os.path.exists(english_path):
		for msg in load_tree(english_path).getroot().iter("message"):
			if msg.get("numerus") != "yes":
				continue
			source = msg.findtext("source") or ""
			translation = msg.find("translation")
			forms = [] if translation is None else [form.text or "" for form in translation.findall("numerusform")]
			placeholders = sorted(re.findall(r"%(?:L?\d+|n)", source))
			if (translation is None or translation.get("type") == "unfinished" or len(forms) != 2
				or any(not form or sorted(re.findall(r"%(?:L?\d+|n)", form)) != placeholders for form in forms)):
				english_missing.append(source)
	print(f"en: {len(english_missing)} unfinished or invalid plural messages")
	for source in english_missing[:10]:
		print("   ", repr(source))
	return missing_total + len(english_missing)


if __name__ == "__main__":
	cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
	if cmd == "dump":
		dump()
	elif cmd == "apply":
		sys.exit(1 if apply() else 0)
	else:
		sys.exit(1 if apply(check_only=True) else 0)
