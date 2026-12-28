from run_trials import *
def run():
    sr,dry=wavfile.read(OUT/'burst_dry.wav')
    x=np.column_stack([dry,dry]).astype(np.float32)*.70710678
    with tempfile.TemporaryDirectory() as tmp:
        root=pathlib.Path(tmp)
        x.tofile(root/'in.raw')
        output=[]
        for mode,name in enumerate(NAMES):
            for modulation in [.0,.65]:
                f=root/'out.raw'
                subprocess.check_output([str(HERE/'probe'),str(mode),str(modulation),str(sr),str(SCALES[mode]),str(root/'in.raw'),str(f),'4'],text=True)
                y=np.fromfile(f,np.float32).reshape(-1,2)
                output.append((name,modulation,y))
        ys=[(name,m,y/max(np.linalg.norm(y),1e-20)) for name,m,y in output]
        common=.85/max(np.max(np.abs(y)) for _,_,y in ys)
        for name,m,y in ys:
            pcm=np.round(y*common*32767).astype(np.int16)
            wavfile.write(OUT/(name+('_live_mod.wav' if m else '_live_fixed.wav')),sr,pcm)
        for p in OUT.glob('*_burst_wet.wav'): p.unlink()
    # Test vector is deliberately not a piece of music.
    print('Rendered eight live DSP test files')
if __name__=='__main__': run()
