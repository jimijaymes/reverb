"""Run and archive the original engineering comparisons, without external assets."""
from analyse import *
from scipy.signal import butter,sosfilt
import json

SCALES=[1.10,.51,1.25,1.0]
NAMES=['Cascade','Hybrid','Staged','StagedDense']
OUT=HERE/'results'
OUT.mkdir(exist_ok=True)

def band_rt(y,sr,center,peak_ms):
    sos=butter(2,[center/np.sqrt(2),min(center*np.sqrt(2),.48*sr)],btype='bandpass',fs=sr,output='sos')
    p=np.sum(sosfilt(sos,y,axis=0)**2,axis=1)
    onset=min(len(p)-1,round(peak_ms*sr/1000))
    edc=np.cumsum(p[::-1])[::-1]
    db=10*np.log10(np.maximum(edc/max(edc[onset],1e-30),1e-20))
    idx=np.flatnonzero((np.arange(len(p))>=onset)&(db<=-5)&(db>=-35))
    if len(idx)<sr*.02:return float('nan')
    slope=np.polyfit(idx/sr,db[idx],1)[0]
    return -60/slope if slope<0 else float('nan')

def run():
    cases=[]
    for i,mode in enumerate(NAMES):
        cases.append((i,'reference',48000,300,2.5,.65))
        cases.append((i,'unmodulated',48000,300,2.5,0))
        cases.append((i,'high_mod',48000,300,2.5,1.5))
        cases.append((i,'short_rise',48000,100,2.5,.65))
        cases.append((i,'long_rise',48000,700,2.5,.65))
        cases.append((i,'short_decay',48000,300,1.0,.65))
        cases.append((i,'long_decay',48000,300,6.0,.65))
        cases.append((i,'44k1',44100,300,2.5,.65))
        cases.append((i,'96k',96000,300,2.5,.65))
    # Exercise the most extreme proposed parameter settings for the hybrid.
    cases += [(1,'stress_long',48000,2000,20,2),(1,'stress_short',48000,30,.1,2)]
    rows=[]
    with tempfile.TemporaryDirectory() as tmp:
        path=pathlib.Path(tmp)/'ir.raw'
        for mode,case,sr,rise,decay,mod in cases:
            y,cpu=render(mode,sr,rise,decay,mod,SCALES[mode],path)
            m=metrics(y,sr)
            row={'topology':NAMES[mode],'case':case,'sr':sr,'requested_rise_ms':rise,'requested_decay_s':decay,
                 'modulation':mod,'rise_scale':SCALES[mode], 'cpu_pct_single_core':cpu,**m}
            for center in [250,1000,4000,8000]:
                row['rt60_'+str(center)+'hz_s']=band_rt(y,sr,center,m['peak_ms'])
            # Time-variation check: identical impulse arriving one second later.
            if case in ('reference','unmodulated','high_mod'):
                subprocess.check_output([str(HERE/'trial'),str(mode),str(sr),str(rise),str(decay),str(mod),str(SCALES[mode]),str(path),'1'],text=True)
                delayed=np.fromfile(path,np.float32).reshape(-1,2)[sr:sr+len(y)]
                row['time_variant_residual_db']=20*np.log10(max(1e-20,np.linalg.norm(delayed-y)/np.linalg.norm(y)))
            else: row['time_variant_residual_db']=''
            if case=='reference':
                # Unity L2 energy relative to the other audition IRs, common gain
                # is imposed after collecting all the IRs.
                np.save(OUT/(NAMES[mode]+'.npy'),y)
                print(NAMES[mode],{k:round(float(v),3) for k,v in row.items() if k not in ('topology','case')},flush=True)
            rows.append(row)
    with open(OUT/'measurements.csv','w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys())
        writer.writeheader();writer.writerows(rows)
    # Level-matched static snapshots. They are NOT a recreation of the live
    # time-varying modulation: one input impulse captures one modulation phase.
    ys=[np.load(OUT/(name+'.npy')) for name in NAMES]
    ys=[y/max(np.linalg.norm(y),1e-20) for y in ys]
    # Normalize jointly to preserve equal total IR energy.
    gain=.85/max(np.max(np.abs(y)) for y in ys)
    for name,y in zip(NAMES,ys):
        wavfile.write(OUT/(name+'_IR.wav'),48000,(gain*y).astype(np.float32))
        (OUT/(name+'.npy')).unlink()
    # Fixed broadband bursts demonstrate swelling, overlapping reflections and
    # stereo texture. Convolution snapshots only; no music is synthesized.
    sr=48000
    dry=np.zeros(sr*4,dtype=np.float64)
    rng=np.random.default_rng(705)
    sos=butter(2,[250,5600],btype='bandpass',fs=sr,output='sos')
    for at,duration in [(0.1,.035),(1.0,.09),(1.7,.22),(2.0,.07),(2.25,.13)]:
        n=round(duration*sr);x=sosfilt(sos,rng.normal(size=n))*np.hanning(n)
        dry[round(at*sr):round(at*sr)+n]+=x*.18
    clips=[np.column_stack([fftconvolve(dry,y[:,c]) for c in range(2)]) for y in ys]
    clips=[v/np.sqrt(np.mean(v*v)) for v in clips]
    gain=.85/max(np.max(np.abs(v)) for v in clips)
    for name,v in zip(NAMES,clips):
        wavfile.write(OUT/(name+'_burst_wet.wav'),sr,(gain*v).astype(np.float32))
    wavfile.write(OUT/'burst_dry.wav',sr,dry.astype(np.float32))
    print('completed',len(rows),'real time benchmarks',flush=True)
if __name__=='__main__': run()
