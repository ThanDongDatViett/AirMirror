#!/bin/bash
# Runs a command inside the project's own MSYS2 (UCRT64), which is in msys64 next to this file.
# Give full paths in the command, for example: bash ms.sh "cmake --build $PWD/uxplay-src/build"
root=$(cd "$(dirname "$0")" && pwd)
MSYSTEM=UCRT64 CHERE_INVOKING=1 exec "$root/msys64/usr/bin/bash.exe" -lc "$1"
