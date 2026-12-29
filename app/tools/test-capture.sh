#!/bin/bash
# records from the fake phone and checks picture/sound timing (run through ms.sh)
S=$(cd "$(dirname "$0")/../.." && pwd); mkdir -p /tmp/t; cd /tmp/t; rm -f *.mp4 *.png; printf 'lowlat %s\n' "${1:--80}" > rc; T=$(cygpath -m /tmp/t); F="$S/app/tools/fakecore.exe -rc rc"; export FAKE_NOWINDOW=1
A() { python -I $S/lat/avsync.py "$1" 2>&1 | tail -7; }
echo '##### A normal'; (sleep 9; echo snapshot $T/anh.png; echo "record $T/Quay thử"; sleep 7; echo stop-record; sleep 2; echo quit) | $F 2>&1 | grep -a -E 'record|snap|error|ERR|bye'; A "$T/Quay thử.mp4"
echo '##### B still and silent 3s'; (sleep 6; echo record $T/b; sleep 9; echo stop-record; sleep 2; echo quit) | FAKE_STILL=1 $F 2>&1 | grep -a -E 'recorded|error|ERR'; A $T/b.mp4
echo '##### C rotate, quit while recording'; (sleep 7; echo record $T/c; sleep 4; echo rotate; sleep 4; echo snapshot $T/ngang.png; echo quit) | $F 2>&1 | grep -a -E 'record|snap|error|ERR|bye'; for f in c 'c (2)'; do A "$T/$f.mp4"; done
