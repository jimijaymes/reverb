"""Exact impulse regression against Trial 01; compile both experiments first."""
from pathlib import Path
import subprocess
import tempfile
import numpy as np
HERE=Path(__file__).resolve().parent
BASE=HERE.parent/'bloom_trial'
SCALES=[1.10,.51,1.25,1.]
with tempfile.TemporaryDirectory() as tmp:
    a=Path(tmp)/'a.raw'
    b=Path(tmp)/'b.raw'
    for mode in range(4):
        scale=SCALES[mode]
        subprocess.check_call([str(BASE/'trial'),str(mode),'48000','300','2.5','.65',str(scale),str(a)])
        # Trial 01 had no cascade loop damping, but did have FDN HF damping.
        hf='0' if mode==0 else '8500'
        cmd=[str(HERE/'trial02'),str(mode),'48000','300','2.5','.65',str(scale),hf,'1','.5','0','24000','8500','0',str(b)]
        subprocess.check_call(cmd)
        assert a.read_bytes()==b.read_bytes(),f"Trial 01 mismatch in mode {mode}"
        # Bypassed converter settings must not have any effect on the signal.
        cmd[-4:-1]=['16000','5500','12']
        subprocess.check_call(cmd)
        assert a.read_bytes()==b.read_bytes(),f"ADC bypass mismatch in mode {mode}"
    print('All four Trial 01 baselines and converter bypass checks are bit-identical.')
