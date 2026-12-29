#!/bin/bash
# Builds uxplay-src/build/uxplay.exe. Close AirMirror first: Windows cannot replace a running program.
# The prefix maps keep the folder names of this PC out of the program.
R=$(cd "$(dirname "$0")" && pwd); W=$(cygpath -m "$R")
F="-ffile-prefix-map=$W/uxplay-src=uxplay -ffile-prefix-map=$W/msys64=msys64"
bash "$R/ms.sh" "cmake -G Ninja -S $R/uxplay-src -B $R/uxplay-src/build -DCMAKE_C_FLAGS='$F' -DCMAKE_CXX_FLAGS='$F' && cmake --build $R/uxplay-src/build"
