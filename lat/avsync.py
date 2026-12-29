# finds flash and beep times in a recorded file and compares them
import subprocess,sys,struct,re
sys.stdout.reconfigure(encoding='utf-8')
def run(a): return subprocess.run(a,capture_output=True)
f=sys.argv[1].replace('\\','/')
o=run(['gst-launch-1.0.exe','-v','filesrc','location='+f,'!','decodebin','name=d','d.','!','queue','!','videoconvert','!','videoscale','!','video/x-raw,format=GRAY8,width=8,height=8','!','identity','silent=false','!','fakesink','dump=true','sync=false','d.','!','queue','!','fakesink']).stdout.decode('latin1')
T=[int(a)*3600+int(b)*60+float(c) for a,b,c in re.findall(r'last-message = chain.*?pts: (\d+):(\d+):([\d.]+)',o)]
L=[int(x,16) for x in re.findall(r'^00000000 \([0-9a-fx]+\): ([0-9a-f]{2})',o,re.M)]
n=min(len(T),len(L)); T=T[:n]; L=L[:n]
gaps=[b-a for a,b in zip(T,T[1:])]
fl=[T[i] for i in range(1,len(T)) if L[i]>200 and L[i-1]<=200]
a=run(['gst-launch-1.0.exe','-q','filesrc','location='+f,'!','qtdemux','name=q','q.audio_0','!','queue','!','avdec_aac','!','audioconvert','!','audioresample','!','audio/x-raw,format=S16LE,rate=44100,channels=1','!','fdsink','fd=1']).stdout
s=struct.unpack('<%dh'%(len(a)//2),a[:len(a)//2*2])
be=[];q=10**9
for i,v in enumerate(s):
    if abs(v)>2500:
        if q>4410: be.append(i/44100)
        q=0
    else: q+=1
m=re.findall(r'qtdemux.*?caps = (video/x-h264|audio/mpeg)[^\n]*',o)
print(sorted(set(re.findall(r'(?:width|height)=\(int\)(?!8\b)\d+',o))))
print('late start of picture in file, ms:',[round(int(x)/1e6) for x in re.findall(r'identity0:sink\) E \(type: segment.*?base=\(guint64\)(\d+)',o)])
print('frames',len(T),'first/last pts',T[:1],T[-1:],'max gap ms %.0f'%(1e3*max(gaps)) if gaps else '','audio s %.2f'%(len(s)/44100))
print('flash',[round(x,3) for x in fl]);print('beep ',[round(x,3) for x in be])
d=[round((min(be,key=lambda b:abs(b-x))-x)*1e3) for x in fl] if be else []
print('sound minus picture, ms:',d)
