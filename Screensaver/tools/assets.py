#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# assets.py <images> <thumbs> <out.cpp>: images, small previews and the menu page as C++ arrays, see src/assets.h
import os, re, shutil, subprocess, sys
if sys.argv[1] == "soak":  # a theme with large pictures for the test on the console -> build/soak/assets.cpp
    if not os.path.exists("build/soak/theme.txt"):
        os.makedirs("build/soak", exist_ok=True)
        subprocess.run([sys.executable, "tools/example.py", "test", "build/soak"], check=True)
        for f in ("leaf_red.png", "leaf_gold.png"): shutil.copy(f"examples/Autumn/{f}", f"build/soak/{f}")
        open("build/soak/theme.txt", "w").write("seconds = 5\neffect = snow\n[particles]\nimage = leaf_red.png\ncount = 30\n[particles]\nimage = leaf_gold.png\ncount = 30\n")
    names = sorted(f for f in os.listdir("build/soak") if f != "assets.cpp")
    code = ['#include "../../src/assets.h"'] + [f'__asm__(".section .rodata\\n.balign 16\\n.globl k_{i}\\nk_{i}:\\n.incbin \\"build/soak/{n}\\"\\n.text\\n");\nextern "C" const unsigned char k_{i}[{os.path.getsize("build/soak/" + n)}];' for i, n in enumerate(names)]
    code += ["extern const Asset soak_assets[]; extern const unsigned soak_asset_count;", "const Asset soak_assets[] = {" + ", ".join(f'{{"{n}", "", k_{i}, sizeof k_{i}}}' for i, n in enumerate(names)) + "};", f"const unsigned soak_asset_count = {len(names)};"]
    open("build/soak/assets.cpp", "w", newline="\n").write("\n".join(code) + "\n")
    raise SystemExit
images, thumbs, out = sys.argv[1:]
names = re.search(r'image_names\[ImageCount\] = \{(.*?)\};', open("src/scene.h", encoding="utf-8").read(), re.S)[1]
names = re.findall(r'"(\w+)"', names)
page = open("src/menu.html", encoding="utf-8").read()
assert page.count("/*LANGS*/") == 1
page = page.replace("/*LANGS*/", open("src/menu_lang.js", encoding="utf-8").read()).encode()
themes = ["stars", "snow", "rain", "fireflies", "aurora", "embers", "deep_sea", "fireworks", "blossoms", "code", "planet", "lanterns"]
files = [("/", "text/html; charset=utf-8", page), ("/icon.png", "image/png", open(f"{thumbs}/icon.png", "rb").read())]
files.append(("/icon512.png", "image/png", open(f"{thumbs}/icon512.png", "rb").read()))
files += [(f"/theme/{t}.jpg", "image/jpeg", open(f"{thumbs}/{t}.jpg", "rb").read()) for t in themes]
files += [(f"/big/{t}.jpg", "image/jpeg", open(f"{thumbs}/big_{t}.jpg", "rb").read()) for t in themes]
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
