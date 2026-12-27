#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Every language of the menu needs the same words
import re, sys
text = open("src/menu_lang.js", encoding="utf-8").read()
words = {m[1]: re.findall(r'[{,\s](\w+):"', m[2]) for m in re.finditer(r'^(\w\w):\{(.*?)\}', text, re.S | re.M)}
bad = [f"{l}: {sorted(set(words['en']) ^ set(w))}" for l, w in words.items() if sorted(w) != sorted(words["en"])]
page = open("src/menu.html", encoding="utf-8").read()
bad += [f"unknown word {w}" for w in set(re.findall(r'data-t="(\w+)"', page)) | set(re.findall(r'\bT\.(\w+)', page)) if w not in words["en"]]
print("languages:", ", ".join(words), "- words:", len(words["en"]), "-", bad or "ok")
sys.exit(bool(bad) or len(words) != 8)
