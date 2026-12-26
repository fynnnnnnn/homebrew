#!/usr/bin/env bash
# Puts together the PS5 payload SDK for firmware 14.40:
#   release v0.50 (only knows up to 14.22) + crt1.o from the SDK's master (14.23 / 14.40 / 14.42).
# Only three crt files changed since v0.50, so crt1.o is enough.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
T=/h/Desktop/PS5/HomeBrew/_toolchain
export LLVM_CONFIG=/clang64/bin/llvm-config
cd "$T"
rm -rf sdk1440
cp -r sdk050/ps5-payload-sdk sdk1440
make -s -C sdk-master/crt clean >/dev/null 2>&1 || true
make -s -C sdk-master/crt crt1.o > crt-build.log 2>&1 || make -C sdk-master/crt all > crt-build.log 2>&1
cp sdk-master/crt/crt1.o sdk1440/target/lib/crt1.o
# A native Windows clang cannot start the shell script prospero-lld: replace it with a program.
rm -f sdk1440/bin/prospero-lld
clang -O2 -Wall "$HERE/prospero-lld.c" -o sdk1440/bin/prospero-lld.exe
for d in sdk050/ps5-payload-sdk sdk1440; do
  n=$(llvm-objdump -d "$d/target/lib/crt1.o" | grep -ciE '0x1440|0x1442' || true)
  echo "$d: instructions with 14.40/14.42 constants: $n"
done
printf '#include <stdio.h>\n#include <errno.h>\n#include <ps5/kernel.h>\nint main(){printf("%%x %%d\\n",kernel_get_fw_version(),errno);return 0;}\n' > hello.c
sdk1440/bin/prospero-clang -O2 hello.c -o hello.elf
llvm-readelf -h hello.elf | grep -E 'Type|Machine|Entry'
