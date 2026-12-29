#!/bin/bash
# first and second recording after start: gaps between the first frames
S=$(cd "$(dirname "$0")/../.." && pwd); mkdir -p /tmp/g; cd /tmp/g; rm -f *.mp4; echo 'lowlat -80' > rc; T=$(cygpath -m /tmp/g); export FAKE_NOWINDOW=1
(sleep ${1:-7}; echo "record $T/a"; sleep 4; echo stop-record; sleep 2; echo "record $T/b"; sleep 4; echo stop-record; sleep 2; echo quit) | $S/app/tools/fakecore.exe -rc rc 2>&1 | grep -a -E 'record|error|ERR|bye'
for f in a b; do echo "$f first frame times:"; ffprobe -v error -select_streams v -show_entries packet=pts_time -of csv=p=0 $f.mp4 | tr -d ',\r' | sort -n | head -8 | tr '\n' ' '; echo; done
