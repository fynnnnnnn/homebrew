#!/usr/bin/env bash
# Tests on the PC, about 30 seconds
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host; O=build/host
tools/assets.sh
C=(clang++ -std=c++20 -O1 -g -Wall -Wextra -static)
PY=$(ls -d /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe | head -1)
DIRS=(all home themes_1_3 themes_4_6 themes_7_9 themes_10_12 own)
for d in "${DIRS[@]}"; do mkdir -p $O/$d; ln -f build/images/*.png "$O/$d/" 2>/dev/null || cp build/images/*.png "$O/$d/"; (cd "$O/$d"; for i in *.png; do case $i in screensaver_*) ;; *) mv -f "$i" "screensaver_$i";; esac; done) & done
rm -rf $O/pictures $O/own/mine $O/result; mkdir -p $O/pictures $O/own/mine
"$PY" tools/example.py test $O/pictures & p=$!
"${C[@]}" -DHELPER_BUILD=1u '-DPICTURE_FOLDERS="no/such/folder", "."' -Ihost/shim -Isrc host/test.cpp src/own.cpp build/assets.cpp -o $O/test.exe -lwinpthread & a=$!
"${C[@]}" host/menu_test.cpp src/menu.cpp src/own.cpp build/assets.cpp -o $O/menu_test.exe -lws2_32 & b=$!
"${C[@]}" -O2 host/own_test.cpp src/own.cpp build/assets.cpp -o $O/own_test.exe & c=$!
wait $a; wait $b; wait $c; wait $p; wait
cp $O/pictures/{1,2,4}*.* examples/Autumn/leaf_red.png $O/own/mine/
printf 'seconds = 5\neffect = snow\n[particles]\nimage = leaf_red.png\ncount = 30\n' > $O/own/mine/theme.txt
$O/menu_test.exe > $O/menu.txt &
$O/own_test.exe test $O/pictures $O/result > $O/pictures.txt &
$O/test.exe rest > $O/rest.txt &
(cd $O/all; ../test.exe helper > ../helper.txt) &
(cd $O/home; ../test.exe home > ../home.txt) &
(cd $O/own; ../test.exe own mine > ../own.txt) &
for t in 1_3 4_6 7_9 10_12; do (cd $O/themes_$t; ../test.exe themes ${t%_*} ${t#*_} > ../themes_$t.txt) & done
for j in $(jobs -p); do wait "$j" || true; done
F=($O/{menu,pictures,rest,helper,home,own,themes_1_3,themes_4_6,themes_7_9,themes_10_12}.txt)
cat "${F[@]}"
! grep -qE 'WRONG|FAILED' "${F[@]}" && [ "$(cat "${F[@]}" | grep -c '^PASSED')" = 10 ]
