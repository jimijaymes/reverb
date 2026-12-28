"""Reproducible control comparison; source signals are mathematical test vectors."""
from pathlib import Path
import csv
import subprocess
import tempfile
import sys
import numpy as np
from scipy.signal import butter, sosfilt
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'bloom_trial'))
from analyse import metrics

HERE=Path(__file__).resolve().parent
OUT=HERE/'results'
OUT.mkdir(exist_ok=True)
NAMES=['Cascade','Hybrid','Staged','StagedDense']
SCALES=[1.10,.51,1.25,1.]

def band_rt(y,sr,center,peak_ms):
    sos=butter(2,[center/np.sqrt(2),center*np.sqrt(2)],btype='bandpass',fs=sr,output='sos')
    p=np.sum(sosfilt(sos,y,axis=0)**2,axis=1)
    i=min(len(p)-1,round(peak_ms*sr/1000))
    edc=np.cumsum(p[::-1])[::-1]
    db=10*np.log10(np.maximum(edc/max(edc[i],1e-30),1e-20))
    idx=np.flatnonzero((np.arange(len(p))>=i)&(db<=-5)&(db>=-35))
    return -60/np.polyfit(idx/sr,db[idx],1)[0] if len(idx)>sr*.02 else float('nan')

def energy_band(y,sr,center):
    sos=butter(2,[center/np.sqrt(2),center*np.sqrt(2)],btype='bandpass',fs=sr,output='sos')
    return 10*np.log10(max(1e-30,np.sum(sosfilt(sos,y,axis=0)**2)))

def write_csv(name,rows):
    with open(OUT/name,'w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys())
        writer.writeheader();writer.writerows(rows)

def run():
    # hf Hz, bass decay ratio, diffusion, ADC bits/rate/bandwidth/drive
    defaults=(8500,1,.5,0,24000,8500,0)
    candidates=[
      ('reference',defaults), ('hf_off',(0,*defaults[1:])),
      ('hf_dark',(3000,*defaults[1:])),('bass_damp',(8500,.4,*defaults[2:])),
      ('diff_low',(8500,1,.2,*defaults[3:])),('diff_high',(8500,1,.8,*defaults[3:])),
      ('adc16',(8500,1,.5,16,32000,11000,0)),('adc12',(8500,1,.5,12,24000,8500,0)),
      ('adc12_dark',(3000,1,.5,12,24000,8500,0))]
    rows=[]
    adc_rows=[]
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'test.raw'
        configs=[(mode,name,48000,300,2.5,.65,params) for mode in range(4) for name,params in candidates
                 if not(mode==2 and name.startswith('diff'))]
        configs += [(1,'adc12_44k1',44100,300,2.5,.65,candidates[-2][1]),
                    (1,'adc12_96k',96000,300,2.5,.65,candidates[-2][1]),
                    (3,'long_stress',48000,2000,20,2,(3000,.4,.8,12,24000,8500,6))]
        for mode,name,sr,rise,decay,mod,params in configs:
            cmd=[str(HERE/'trial02'),str(mode),str(sr),str(rise),str(decay),str(mod),str(SCALES[mode]),*map(str,params),str(path)]
            cpu,checksum=map(float,subprocess.check_output(cmd,text=True).split(','))
            y=np.fromfile(path,np.float32).reshape(-1,2)
            m=metrics(y,sr)
            row=dict(topology=NAMES[mode],case=name,sample_rate=sr,rise_ms=rise,decay_s=decay,modulation=mod,
                     hf_hz=params[0],bass_decay_ratio=params[1],diffusion=params[2],adc_bits=params[3],
                     adc_rate_hz=params[4],adc_bandwidth_hz=params[5],adc_drive_db=params[6],
                     cpu_pct_single_core=cpu,**m)
            for fc in [125,1000,4000,8000]:
                row[f'rt60_{fc}hz_s']=band_rt(y,sr,fc,m['peak_ms'])
                row[f'energy_{fc}hz_db']=energy_band(y,sr,fc)
            rows.append(row)
            print(NAMES[mode],name,'peak',round(m['peak_ms']),'dens',round(m['ned_peak'],2),
                  '1k T60',round(row['rt60_1000hz_s'],2),'8k T60',round(row['rt60_8000hz_s'],2),'CPU',round(cpu,2),flush=True)
        for bits,rate,bw in [(0,24000,8500),(16,32000,11000),(12,24000,8500),(8,16000,5500)]:
            for sr in [48000,96000]:
                for freq,level in [(1000,-6),(1000,-60),(1000,-80),(4000,-6),(8000,-6),(11000,-6),(18000,-6)]:
                    amp=10**(level/20)
                    subprocess.run([str(HERE/'adc_probe'),str(sr),str(freq),str(amp),str(bits),str(rate),str(bw),str(path)],check=True)
                    y=np.fromfile(path,np.float32).reshape(-1,2)[sr:,0].astype(np.float64)
                    n=np.arange(len(y))
                    basis=np.column_stack([np.sin(2*np.pi*freq*n/sr),np.cos(2*np.pi*freq*n/sr),np.ones(len(y))])
                    coef=np.linalg.lstsq(basis,y,rcond=None)[0]
                    fundamental=np.hypot(coef[0],coef[1])
                    fitted=basis@coef
                    residual=np.sqrt(np.mean((y-fitted)**2))
                    adc_rows.append(dict(bits=bits,rate=rate,bandwidth=bw,sample_rate=sr,freq_hz=freq,input_dbfs=level,
                         fundamental_gain_db=20*np.log10(max(fundamental,1e-20)/amp),
                         residual_dbfs=20*np.log10(max(residual,1e-20)),output_peak_dbfs=20*np.log10(max(np.max(np.abs(y)),1e-20))))
    write_csv('control_measurements.csv',rows)
    write_csv('adc_measurements.csv',adc_rows)
    print('completed',len(rows),'reverb and',len(adc_rows),'ADC tests')
if __name__=='__main__':run()
