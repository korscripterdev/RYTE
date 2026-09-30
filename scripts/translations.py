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
			with open(path, "wb") as f:
				f.write(b'<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE TS>\n')
				tree.write(f, encoding="utf-8", xml_declaration=False)
		missing_total += len(missing)
		print(f"{lang}: {len(missing)} missing")
		for m in missing[:10]:
			print("   ", repr(m))
	return missing_total


if __name__ == "__main__":
	cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
	if cmd == "dump":
		dump()
	elif cmd == "apply":
		sys.exit(1 if apply() else 0)
	else:
		sys.exit(1 if apply(check_only=True) else 0)
