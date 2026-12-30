#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p .build
local_zig="$(pwd)/../../../work/zig-macos-aarch64-0.13.0/zig"
if [ -x "$local_zig" ]; then
    ZIG_GLOBAL_CACHE_DIR="$(pwd)/../../../work/zig-cache-global"
    ZIG_LOCAL_CACHE_DIR="$(pwd)/../../../work/zig-cache-local"
    export ZIG_GLOBAL_CACHE_DIR ZIG_LOCAL_CACHE_DIR
    compile() { "$local_zig" cc -target aarch64-macos.11.0.0 "$@"; }
elif command -v zig >/dev/null 2>&1; then
    compile() { zig cc "$@"; }
else
    compile() { "${CC:-cc}" "$@"; }
fi
if [ ! -f .build/sqlite.o ] || [ vendor/sqlite/sqlite3.c -nt .build/sqlite.o ]; then
    compile -O1 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -c vendor/sqlite/sqlite3.c -o .build/sqlite.o
fi
compile -O2 -Wall -Wextra -Ivendor/sqlite -Ivendor/yaml \
    -DYAML_DECLARE_STATIC -DYAML_VERSION_MAJOR=0 -DYAML_VERSION_MINOR=2 -DYAML_VERSION_PATCH=5 \
    '-DYAML_VERSION_STRING="0.2.5"' paper.c vendor/yaml/*.c .build/sqlite.o -o paper -lm
