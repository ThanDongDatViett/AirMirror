#!/bin/bash
# builds fakecore.exe (run through ms.sh)
R=$(cd "$(dirname "$0")/../.." && pwd); set -e
g++ -O1 $R/app/tools/fakecore.cpp -c -o /tmp/f.o $(pkg-config --cflags gstreamer-1.0 gstreamer-video-1.0 gstreamer-app-1.0) 2>&1 | grep -E 'error' || true
gcc -O2 -Wall -c $R/uxplay-src/renderers/capture.c -o /tmp/c.o $(pkg-config --cflags gstreamer-1.0 gstreamer-app-1.0)
g++ /tmp/f.o /tmp/c.o -o $R/app/tools/fakecore.exe $(pkg-config --libs gstreamer-1.0 gstreamer-video-1.0 gstreamer-app-1.0) -lfdk-aac -lgdi32
