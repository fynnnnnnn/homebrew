"""Checks that every text exists in every language. Runs with each build (tools/gen.py)."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
STRING = r'"((?:[^"\\]|\\.)*)"'


def check():
    problems = []
    used = set()
    for f in (ROOT / "src").glob("*.cpp"):
        for m in re.finditer(r"\b(?:L\(|Said\{)\s*" + STRING + r"\s*,\s*" + STRING + r"\s*[)}]", f.read_text(encoding="utf-8")):
            used.add(m.group(2))
    rows = {}
    for line in (ROOT / "src/lang_table.h").read_text(encoding="utf-8").splitlines():
        if line.startswith("    {"):
            cells = re.findall(STRING, line)
            if len(cells) != 7 or not all(c.strip() for c in cells):
                problems.append(f"lang_table.h: needs 7 texts: {line[:70]}")
            for c in cells[1:]: # spaces at the ends matter, these texts are put together
                if (c[:1] == " ", c[-1:] == " ") != (cells[0][:1] == " ", cells[0][-1:] == " "):
                    problems.append(f"lang_table.h: space at the start or end differs: {c!r}")
            rows[cells[0]] = cells
    problems += [f"lang_table.h: missing {t!r}" for t in sorted(used - rows.keys())]
    problems += [f"lang_table.h: not used any more {t!r}" for t in sorted(rows.keys() - used)]
    text = (ROOT / "src/web_lang.js").read_text(encoding="utf-8")
    langs = {m.group(1): dict(re.findall(r"(\w+):" + STRING, m.group(2))) for m in re.finditer(r"^(\w\w):\{(.*?)\}(?:,)?$", text, re.S | re.M)}
    page = (ROOT / "src/web_ui.html").read_text(encoding="utf-8")
    for code, words in langs.items():
        problems += [f"web_lang.js: {code} lacks {k}" for k in langs["en"].keys() - words.keys()]
        problems += [f"web_lang.js: {code} has unknown {k}" for k in words.keys() - langs["en"].keys()]
        problems += [f"web_lang.js: {code}.{k} is empty" for k, v in words.items() if not v.strip()]
    for k in set(re.findall(r"\bT\.(\w+)", page)) - langs["en"].keys():
        problems.append(f"web_ui.html uses T.{k}, which has no text")
    if set(langs) != {"en", "de", "es", "pt", "fr", "it", "pl", "tr"}:
        problems.append(f"web_lang.js: languages are {sorted(langs)}")
    return problems


if __name__ == "__main__":
    found = check()
    sys.exit("\n".join(found) if found else 0)
