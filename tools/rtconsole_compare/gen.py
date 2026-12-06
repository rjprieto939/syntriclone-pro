import numpy as np, soundfile as sf
sr=48000; n=sr*4; t=np.arange(n)/sr
rng=np.random.default_rng(1)
# bateria: bombo + caja (ruido) + charles
d=np.zeros(n)
for k in range(16):
    s=int(k*0.25*sr)
    if k%4==0:
        L=int(0.3*sr); tt=np.arange(L)/sr; d[s:s+L]+=0.9*np.sin(2*np.pi*(50+100*np.exp(-tt*30))*tt)*np.exp(-tt*9)
    if k%4==2:
        L=int(0.2*sr); tt=np.arange(L)/sr; d[s:s+L]+=0.5*rng.uniform(-1,1,L)*np.exp(-tt*18)+0.3*np.sin(2*np.pi*190*tt)*np.exp(-tt*25)
    L=int(0.05*sr); tt=np.arange(L)/sr; d[s:s+L]+=0.15*rng.uniform(-1,1,L)*np.exp(-tt*60)
sf.write('drums.wav',d.astype(np.float32),sr,subtype='FLOAT')
# bajo: sierra filtrada
f=55*np.where((t%2)<1,1,1.5); ph=np.cumsum(f)/sr; b=0.5*(2*(ph%1)-1)
from scipy.signal import lfilter, butter
bb,aa=butter(2,800/(sr/2)); b=lfilter(bb,aa,b)
sf.write('bass.wav',b.astype(np.float32),sr,subtype='FLOAT')
# voz: seno con vibrato + armonicos
f0=220*(1+0.01*np.sin(2*np.pi*5.5*t)); ph=np.cumsum(f0)/sr
v=0.3*np.sin(2*np.pi*ph)+0.15*np.sin(4*np.pi*ph)+0.08*np.sin(6*np.pi*ph)+0.02*rng.uniform(-1,1,n)
v*=np.where((t%1)<0.8,1,0.05)
sf.write('vox.wav',v.astype(np.float32),sr,subtype='FLOAT')
# pad estereo
L=0.15*sum(np.sin(2*np.pi*fr*t) for fr in [261.6,329.6,392.0]); R=0.15*sum(np.sin(2*np.pi*fr*1.003*t+0.5) for fr in [261.6,329.6,392.0])
sf.write('pad.wav',np.stack([L,R],1).astype(np.float32),sr,subtype='FLOAT')
print('ok')
