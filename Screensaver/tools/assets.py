#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# assets.py <images> <thumbs> <out.cpp>: images, small previews and the menu page as C++ arrays, see src/assets.h
import re, sys
images, thumbs, out = sys.argv[1:]
names = re.search(r'image_names\[ImageCount\] = \{(.*?)\};', open("src/scene.h", encoding="utf-8").read(), re.S)[1]
names = re.findall(r'"(\w+)"', names)
page = open("src/menu.html", encoding="utf-8").read()
assert page.count("/*LANGS*/") == 1
page = page.replace("/*LANGS*/", open("src/menu_lang.js", encoding="utf-8").read()).encode()
themes = ["sterne", "schnee", "regen", "gluehwuermchen", "polarlicht", "glut"]
files = [("/", "text/html; charset=utf-8", page), ("/icon.png", "image/png", open(f"{thumbs}/icon.png", "rb").read())]
files.append(("/icon512.png", "image/png", open(f"{thumbs}/icon512.png", "rb").read()))
files += [(f"/theme/{t}.jpg", "image/jpeg", open(f"{thumbs}/{t}.jpg", "rb").read()) for t in themes]
import os
code = ['#include "../src/assets.h"', '// The files are taken in by the assembler: as numbers, the compiler would need minutes for them']
code.append('#ifdef _WIN32\n#define SECTION ".section .rdata\\n"\n#else\n#define SECTION ".section .rodata\\n"\n#endif')
def array(name, path, size):
    code.append(f'__asm__(SECTION ".balign 16\\n.globl {name}\\n{name}:\\n.incbin \\"{path}\\"\\n.text\\n");\nextern "C" const unsigned char {name}[{size}];')
for n in names: array("i_" + n, f"{images}/{n}.png", os.path.getsize(f"{images}/{n}.png"))
os.makedirs("build/web", exist_ok=True)
for i, f in enumerate(files):
    open(f"build/web/{i}", "wb").write(f[2])
    array(f"w_{i}", f"build/web/{i}", len(f[2]))
code.append("const Asset image_assets[] = {" + ", ".join(f'{{"{n}", "image/png", i_{n}, sizeof i_{n}}}' for n in names) + "};")
code.append("const Asset web_assets[] = {" + ", ".join(f'{{"{f[0]}", "{f[1]}", w_{i}, sizeof w_{i}}}' for i, f in enumerate(files)) + "};")
code.append(f"const unsigned image_asset_count = {len(names)}, web_asset_count = {len(files)};")
open(out, "w", newline="\n").write("\n".join(code) + "\n")
