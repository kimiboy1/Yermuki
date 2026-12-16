#!/usr/bin/env bash
# Cross or native MinGW build example
set -e
: "${SDL2_DIR:=/path/to/SDL2-devel/x86_64-w64-mingw32}"
CC="${CC:-x86_64-w64-mingw32-gcc}"
$CC -O2 -std=c11 -mwindows \
  -Iinclude -Isrc -I"$SDL2_DIR/include" -I"$SDL2_DIR/include/SDL2" \
  src/main.c src/core_loader.c \
  -L"$SDL2_DIR/lib" -lmingw32 -lSDL2main -lSDL2 \
  -o Yermuki.exe
echo "Built Yermuki.exe — copy SDL2.dll and cores/saturn_engine.dll beside it"
