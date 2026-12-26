#!/bin/sh
# Compila la version de escritorio (Linux/WSL/MSYS2 con g++ y zlib)
set -e
cd "$(dirname "$0")/.."
O="${1:-/tmp/openkh-nx-cli}"; T=$(mktemp -d)
for f in source/third_party/libyaml/*.c; do
  gcc -O2 -c $f -Isource/third_party/libyaml -DYAML_VERSION_MAJOR=0 -DYAML_VERSION_MINOR=2 -DYAML_VERSION_PATCH=5 '-DYAML_VERSION_STRING="0.2.5"' -o $T/$(basename $f .c).o
done
g++ -std=c++17 -O2 -Wall -Wextra $CXXFLAGS -Isource/third_party/libyaml source/core/*.cpp herramientas/cli.cpp $T/*.o $LIBS -lz -o "$O"
rm -r $T
