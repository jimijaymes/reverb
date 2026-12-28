import csv
import pathlib
import subprocess
import tempfile
import numpy as np
from scipy.ndimage import uniform_filter1d
from scipy.io import wavfile
from scipy.signal import fftconvolve

HERE=pathlib.Path(__file__).resolve().parent
NAMES=['Cascade','Hybrid','Staged']
def render(mode,sr,rise,decay,mod,scale,filename):
    result=subprocess.check_output([str(HERE/'trial'),str(mode),str(sr),str(rise),str(decay),str(mod),str(scale),str(filename)],text=True)
    cpu,checksum=map(float,result.strip().split(','))
    y=np.fromfile(filename,np.float32).reshape(-1,2)
    return y,cpu

def metrics(y,sr):
    p=np.mean(y.astype(np.float64)**2,axis=1)
    smooth=uniform_filter1d(p,size=round(.020*sr),mode='constant')
    i=np.argmax(smooth)
    peak=smooth[i]
    rmsdb=10*np.log10(np.maximum(smooth/peak,1e-20))
    # onset time where smoothed energy first crosses -20dB; centered 20ms window.
    onset=np.flatnonzero(rmsdb[:i+1]>=-20)[0]
    # Schroeder integration starting at the smoothed energy peak.
    edc=np.cumsum(p[::-1])[::-1]
    db=10*np.log10(np.maximum(edc/edc[i],1e-20))
    idx=np.flatnonzero((db<=-5)&(db>=-35)&(np.arange(len(p))>=i))
    rt=0
    if len(idx)>sr*.03:
        slope=np.polyfit(idx/sr,db[idx],1)[0]
        rt=-60/slope if slope<0 else float('nan')
    def density(at):
        start=max(0,int(at*sr)-int(.025*sr))
        w=y[start:start+int(.05*sr)]
        if len(w)<2:return float('nan')
        w=w-w.mean(axis=0,keepdims=True)
        std=w.std(axis=0)
        return float(np.mean(np.mean(np.abs(w)>std,axis=0))/.3173105)
    end=min(len(y),i+int(sr*.6))
    corr=float(np.corrcoef(y[i:end].T)[0,1])
    return {'peak_ms':i/sr*1000,'onset20_ms':onset/sr*1000,'rise20topeak_ms':(i-onset)/sr*1000,
            'rt60_s':rt,'ned_peak':density(i/sr),'ned_peak_plus300ms':density(i/sr+.3),
            'stereo_corr_600ms':corr, 'ir_energy_db':10*np.log10(np.sum(p)), 'wet_peak_dbfs':20*np.log10(np.max(np.abs(y))),
            'first50ms_energy_pct':100*np.sum(p[:round(sr*.05)])/np.sum(p)}

def main():
    with tempfile.TemporaryDirectory() as tmp:
        path=pathlib.Path(tmp)/'ir.raw'
        for mode in range(3):
            for scale in [.5,.75,1,1.25,1.5,2]:
                y,cpu=render(mode,48000,300,2.5,.65,scale,path)
                m=metrics(y,48000)
                print(NAMES[mode],scale, 'peak',round(m['peak_ms']), 'rise',round(m['rise20topeak_ms']), 'rt60',round(m['rt60_s'],2),'density',round(m['ned_peak'],2),round(m['ned_peak_plus300ms'],2),'cpu',round(cpu,2), flush=True)
if __name__=='__main__': main()
