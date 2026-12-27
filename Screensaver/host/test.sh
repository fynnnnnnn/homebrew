#!/usr/bin/env bash
# Tests on the PC, about 25 seconds
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host; O=build/host
tools/assets.sh
C=(clang++ -std=c++20 -O1 -g -Wall -Wextra -static)
for d in all part1 part2 home; do mkdir -p $O/$d; for i in build/images/*.png; do cp "$i" "$O/$d/screensaver_${i##*/}"; done; done
"${C[@]}" -DHELPER_BUILD=1u '-DPICTURE_FOLDERS="no/such/folder", "."' -Ihost/shim -Isrc host/test.cpp -o $O/test.exe -lwinpthread & a=$!
"${C[@]}" host/menu_test.cpp src/menu.cpp build/assets.cpp -o $O/menu_test.exe -lws2_32 & b=$!
wait $a; wait $b
$O/menu_test.exe > $O/menu.txt &
$O/test.exe rest > $O/rest.txt &
(cd $O/all; ../test.exe helper > ../helper.txt) &
(cd $O/home; ../test.exe home > ../home.txt) &
(cd $O/part1; ../test.exe themes1 > ../themes1.txt) &
(cd $O/part2; ../test.exe themes2 > ../themes2.txt) &
for j in $(jobs -p); do wait "$j" || true; done
F=($O/{menu,rest,helper,home,themes1,themes2}.txt)
cat "${F[@]}"
! grep -qE 'WRONG|FAILED' "${F[@]}" && [ "$(cat "${F[@]}" | grep -c '^PASSED')" = 6 ]
