#!/bin/bash
# every resolution and frame rate: reported size and rate, recorded files (run through ms.sh)
S=$(cd "$(dirname "$0")/../.." && pwd); mkdir -p /tmp/s; cd /tmp/s; T=$(cygpath -m /tmp/s); export FAKE_NOWINDOW=1
for r in "1280x720 30" "1280x720 60" "1920x1080 30" "1920x1080 60" "2560x1440 30" "2560x1440 60"; do set -- $r; rm -f *.mp4
echo "##### $1 $2 FPS"; printf 'lowlat -80\ns %s@60\nfps %s\n' $1 $2 > rc
(sleep 7; echo "record $T/a"; sleep 5; echo rotate; sleep 5; echo stop-record; sleep 3; echo quit) | $S/app/tools/fakecore.exe -rc rc 2>&1 | tr -d '\r' | grep -a -iE 'stats|capture-error|ERR|critical|bye' | uniq -c | sed 's/^ *//' | tr '\n' ';'; echo
for f in "a" "a (2)"; do echo "$f: $(ffprobe -v error -select_streams v -show_entries stream=width,height,bit_rate,nb_frames -of csv=p=0 "$f.mp4" | tr -d '\r') $(python -I $S/lat/avsync.py "$T/$f.mp4" 2>&1 | grep -E 'max gap|minus' | sed 's/.*max gap/max gap/' | tr '\r\n' '  ')"; done; done
