# Reverb

An original algorithmic effect centered on rising energy envelopes, dense diffusion, stereo decorrelation and optional random/sinusoidal modulation. The project explores the concept of envelope-shaped and blooming reverb, without cloning any specific hardware or copying third-party implementations or using externally sourced impulse responses.

## DSP research: Trial 01

- [Experiment and measured results](experiments/bloom_trial/README.md)
- [Standalone C++17 DSP](experiments/bloom_trial/BloomTrial.hpp)
- [38 benchmark configurations](experiments/bloom_trial/results/measurements.csv)

Four candidates: all-pass cascade, all-pass/8-line FDN hybrid, serial 16-line FDN, and dense serial 16-line FDN. The hybrid and dense staged architectures are the leading candidates; the cascade offers a more textured alternative.

To reproduce the benchmarks and listening probes, install NumPy and SciPy and run:

```sh
cd experiments/bloom_trial
python3 -m pip install -r requirements.txt
make run
```

The audio renders are generated locally and not checked into the repository. The DSP is an experimental core, not a production VST3: gain calibration, real-time automation, UI, host integration and listening tests with guitars remain to be completed.

## DSP research: Trial 02 — damping and optional converter coloration

- [Control design and measured outcomes](experiments/bloom_trial02/README.md)
- [Updated standalone DSP](experiments/bloom_trial02/BloomTrial2.hpp)
- [Generic optional ADC stage](experiments/bloom_trial02/VintageAdc.hpp)
- [Control measurements](experiments/bloom_trial02/results/control_measurements.csv) and [ADC measurements](experiments/bloom_trial02/results/adc_measurements.csv)

Adds independent high- and low-frequency loop damping, input diffusion coefficient control and bypassable vintage conversion. Trial 01 remains intact for exact regression tests.

## DSP research: Trial 03 — exact CPU optimization

- [Optimized DSP core](experiments/bloom_trial03/BloomTrial3.hpp) (recommended starting point for integration)
- [Optimization design and results](experiments/bloom_trial03/README.md)
- [24 interleaved CPU comparisons](experiments/bloom_trial03/results/cpu_comparison.csv) and [extended exact-output tests](experiments/bloom_trial03/results/soak.txt)

Batched modulation, specialized fixed-delay paths, masked delay-buffer wrap and batched FDN damping reduce CPU while preserving Trial 02 sample output at all tested settings. The reference engine remains available for regression testing.
