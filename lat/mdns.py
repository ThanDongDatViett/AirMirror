# asks the local network which AirPlay receivers exist and prints their names
import socket,struct,time,sys
sys.stdout.reconfigure(encoding='utf-8')
q=struct.pack('>6H',0,0,1,0,0,0)+b''.join(bytes([len(p)])+p for p in(b'_airplay',b'_tcp',b'local'))+b'\0'+struct.pack('>2H',12,0x8001)
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.settimeout(1); s.setsockopt(socket.IPPROTO_IP,socket.IP_MULTICAST_IF,socket.inet_aton(socket.gethostbyname(socket.gethostname())))
seen=set(); end=time.time()+4; s.sendto(q,('224.0.0.251',5353))
while time.time()<end:
    try: d,a=s.recvfrom(9000)
    except socket.timeout: s.sendto(q,('224.0.0.251',5353)); continue
    i=0
    while (j:=d.find(b'\x08_airplay',i))>=0: i=j+1
    for k in range(12,len(d)-1):
        n=d[k]
        if 1<=n<=63 and k+1+n<=len(d) and (d[k+1+n:k+10+n]==b'\x08_airplay' or d[k+1+n:k+2+n]==b'\xc0'):
            try: t=d[k+1:k+1+n].decode('utf-8')
            except UnicodeDecodeError: continue
            if t.isprintable() and len(t)>3 and not t.startswith('_'): seen.add(t)
print(seen)
