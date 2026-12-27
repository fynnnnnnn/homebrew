#!/usr/bin/env bash
# Images, previews and the menu -> build/assets.cpp, only if something has changed. "assets.sh all": also build/preview/*.png again
set -euo pipefail
cd "$(dirname "$0")/.."
PY=$(ls -d /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe | head -1)
export PYTHONUTF8=1
if [ "${1:-}" = all ] || [ -n "$(find tools/images.py tools/preview.py src/scene.h host/render.cpp -newer build/thumbs/icon.png 2>/dev/null)" ] || [ ! -f build/thumbs/icon512.png ]; then
  mkdir -p build/images build/preview
  if [ tools/images.py -nt build/images/done ]; then rm -rf build/images; "$PY" tools/images.py build/images; touch build/images/done; fi
  "$PY" tools/preview.py prepare build/images
  clang++ -std=c++20 -O2 -Wall -Wextra -static host/render.cpp -o build/render.exe
  for t in $(seq 12); do build/render.exe $t $([ $t = 8 ] && echo 35.5 || echo 21) build/images build/preview/$t.raw & done
  for j in $(jobs -p); do wait "$j"; done
  "$PY" tools/preview.py finish build/preview
fi
"$PY" tools/check_lang.py
"$PY" tools/assets.py build/images build/thumbs build/assets.cpp
