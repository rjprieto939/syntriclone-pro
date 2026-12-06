import json, numpy as np, soundfile as sf, sys
S=json.load(open('scenes.json'))
if len(sys.argv)>1: S=sys.argv[1:]
def bands(x,sr):
    X=np.abs(np.fft.rfft(x*np.hanning(len(x))))**2; f=np.fft.rfftfreq(len(x),1/sr)
    edges=[40,80,160,315,630,1250,2500,5000,10000,20000]; out=[]
    for a,b in zip(edges[:-1],edges[1:]):
        m=(f>=a)&(f<b); out.append(10*np.log10(X[m].sum()+1e-12))
    return np.array(out)
print(f"{'escena':16s} {'nivel JS':>9s} {'dif dB':>7s} {'error':>8s} {'bandas max':>10s}")
for s in S:
    a,sr=sf.read(f'js_{s}.wav'); b,_=sf.read(f'cpp_{s}.wav')
    n=min(len(a),len(b)); a=a[:n]; b=b[:n]
    ra=np.sqrt(np.mean(a**2))+1e-12; rb=np.sqrt(np.mean(b**2))+1e-12
    err=20*np.log10(np.sqrt(np.mean((a-b)**2))/ra+1e-12)
    bd=max(np.max(np.abs(bands(a[:,c],sr)-bands(b[:,c],sr))) for c in range(2))
    print(f"{s:16s} {20*np.log10(ra):9.2f} {20*np.log10(rb/ra):7.2f} {err:8.1f} {bd:10.2f}")
