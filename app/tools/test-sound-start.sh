# continuous tone: how much sound is missing at the start of each file
S=$(cd "$(dirname "$0")/../.." && pwd); mkdir -p /tmp/g; cd /tmp/g; rm -f *.mp4; echo 'lowlat -80' > rc; T=$(cygpath -m /tmp/g); export FAKE_NOWINDOW=1 FAKE_TONE=1
(sleep 7; echo "record $T/a"; sleep 4; echo rotate; sleep 4; echo stop-record; sleep 2; echo quit) | $S/app/tools/fakecore.exe -rc rc 2>&1 | grep -a -iE 'capture-error|critical|ERR|bye'
for f in "a" "a (2)"; do ffmpeg -hide_banner -nostats -i "$f.mp4" -af silencedetect=n=-50dB:d=0.005 -f null - 2>&1 | grep -oE 'silence_(start|end).*' | tr '\r\n' '  '; echo " <- silence in $f"; done
