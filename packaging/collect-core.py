"""Copies uxplay.exe, the GStreamer plugins it uses and every library they need into <out>."""
import pathlib, re, shutil, subprocess, sys
root = pathlib.Path(__file__).resolve().parent.parent
ucrt, out = root / 'msys64/ucrt64', pathlib.Path(sys.argv[1])
PLUGINS = '''app coreelements typefindfunctions playback videoparsersbad videoconvertscale audioconvert audioresample
volume level libav autodetect wasapi d3d12 d3d11 mediafoundation openh264 isomp4 audioparsers png jpeg imagefreeze pango
opengl rtp videofilter directsound'''.split()
have = {p.name.lower(): p for p in (ucrt / 'bin').glob('*.dll')}
if out.exists(): shutil.rmtree(out)
(out / 'bin').mkdir(parents=True); (out / 'lib/gstreamer-1.0').mkdir(parents=True)
todo, seen = [root / 'uxplay-src/build/uxplay.exe'], set()
shutil.copy2(todo[0], out / 'bin')
for name in PLUGINS:
    p = ucrt / f'lib/gstreamer-1.0/libgst{name}.dll'
    if not p.exists(): print('no plugin', name); continue
    shutil.copy2(p, out / 'lib/gstreamer-1.0'); todo.append(p)
while todo:
    text = subprocess.run([ucrt / 'bin/objdump.exe', '-p', todo.pop()], capture_output=True, text=True).stdout
    for dll in re.findall(r'DLL Name: (\S+)', text):
        p = have.get(dll.lower())
        if p and p not in seen:
            seen.add(p); todo.append(p); shutil.copy2(p, out / 'bin')
strip = ucrt / 'bin/strip.exe'
subprocess.run([strip, out / 'bin/uxplay.exe'])
size = sum(f.stat().st_size for f in out.rglob('*') if f.is_file())
print(len(seen), 'libraries,', round(size / 1e6), 'MB')
