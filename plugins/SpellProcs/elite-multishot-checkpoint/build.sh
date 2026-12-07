#!/bin/bash
set -eu
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
mkdir -p built
printf '\004\000\000\000' > built/abi.bin
printf '1001 RCDATA "abi.bin"\n' > built/abi.rc
(cd built; "$WINDRES" abi.rc -O coff -o abi.o)
"$CXX" -std=c++20 -O2 -fno-exceptions -fno-rtti -fno-builtin -fno-stack-protector -Iproject/spell-source/third_party/plugin-sdk/include -c project/spell-source/SpellProcs.cpp -o built/SpellProcs.o
"$CXX" -shared -static -Wl,--gc-sections,--subsystem,windows -s -o built/R3niSpellProcs.dll built/SpellProcs.o built/abi.o -lkernel32
