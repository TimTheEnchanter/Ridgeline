#!/bin/sh
# Builds build/gbarun, which the tests need: fetches mGBA 0.10.5 and links gbarun.c
# with it. Needs git, cmake, a C compiler and about two minutes.
set -e
cd "$(dirname "$0")/../.."
mkdir -p build
[ -d build/mgba ] || git -c advice.detachedHead=false clone -q --depth 1 --branch 0.10.5 https://github.com/mgba-emu/mgba build/mgba
off=""
for o in BUILD_QT BUILD_SDL BUILD_SHARED BUILD_GL BUILD_GLES2 BUILD_GLES3 M_CORE_GB ENABLE_SCRIPTING USE_DISCORD_RPC \
         USE_EDITLINE USE_ELF USE_EPOXY USE_FFMPEG USE_GDB_STUB USE_LIBZIP USE_LUA USE_LZMA USE_MINIZIP USE_PNG \
         USE_SQLITE3 USE_ZLIB; do off="$off -D$o=OFF"; done
cmake -S build/mgba -B build/mgba-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-w -DBUILD_STATIC=ON -DM_CORE_GBA=ON $off >/dev/null 2>&1
cmake --build build/mgba-build --target mgba -j "$(getconf _NPROCESSORS_ONLN)" >/dev/null
# mGBA's headers change with its settings, so gbarun.c needs the same ones.
defs=$(grep -h '^C_DEFINES' build/mgba-build/CMakeFiles/mgba.dir/flags.make | sed 's/^C_DEFINES = //')
eval ${CC:-cc} -O2 -Wall $defs -Ibuild/mgba/include -Ibuild/mgba-build/include tests/gbarun/gbarun.c \
    build/mgba-build/libmgba.a -lm -lpthread -o build/gbarun 2>build/gbarun.log || { cat build/gbarun.log; exit 1; }
echo "built build/gbarun"
