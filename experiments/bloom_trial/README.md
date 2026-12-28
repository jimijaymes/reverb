# Original envelope reverb – DSP trial 01
Experimental standalone C++17 DSP; no third-party reverb implementation, hardware firmware, impulse response or instrument sample was used. The goal is a rising, diffuse impulse envelope with a lush, modulated tail, not a simulation of a particular rack unit.

## Candidates
- **Cascade:** two independent 10-stage all-pass chains, algebraic zero-delay contribution removed; later coefficients depend on decay. Sparse/structured compared with the other approaches. Not yet a complete cross-channel true stereo design.
- **Hybrid:** stereo seven-stage all-pass diffusion into an orthogonal eight-delay feedback network (FDN). Independent per-line decay gains, feedback damping, orthogonal stereo input and output vectors.
- **Staged:** two serial eight-delay FDNs (16 lines total); early network has scaled delay times and short decay, late network has fixed delay lengths and independently adjustable decay.
- **StagedDense:** same two serial FDNs, with five short all-pass stages before the early network to increase echo density. The extra diffusion is useful; adding lines alone did not produce high early density.
- Delay lines use linear fractional interpolation with bounded modulation: independent sinusoidal oscillators and slowly interpolated deterministic random targets. Zero modulation is stationary. No external samples or external libraries in the C++ core.

## Build and rerun
Requires a C++17 compiler; Python analysis requires NumPy and SciPy.
```sh
g++ -std=c++17 -O3 -Wall -Wextra -pedantic trial.cpp -o trial
g++ -std=c++17 -O3 -Wall -Wextra -pedantic probe.cpp -o probe
python run_trials.py
python render_live.py
```
Results: measurements.csv, four static 48-kHz stereo IRs, dry noise bursts, eight equal-energy live renders (fixed vs modulated). The IRs are single-phase snapshots; convolution cannot emulate the time-varying delays. The live test illustrates the actual moving network. Audition level normalization is offline and is not built into the engine; clips are not normalized separately for peak. The dry test is band-limited synthetic noise bursts, not guitar or music.

## First matched comparison (48 kHz, 300 ms nominal rise, 2.5 s nominal decay, modulation=0.65)
Each topology has its own riseScale, selected to put the nominal test within about 25 ms of a 300-ms peak. These scaling factors are preliminary, not a finalized parameter mapping. The table uses the measured 20-ms centered RMS envelope peak and first crossing of -20 dB relative to that peak.

| Candidate | Peak from impulse | First -20 dB crossing | -20 dB to peak | Broadband T60 (fit) | NED at peak | NED +300 ms | Stereo corr. | CPU |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Cascade | 317.7 ms | 19.7 ms | 298.0 ms | 3.12 s | 0.82 | 1.00 | -0.023 | 0.56% |
| Hybrid | 303.6 ms | 57.3 ms | 246.3 ms | 2.27 s | 0.96 | 1.01 | 0.009 | 0.80% |
| Staged | 312.9 ms | 137.4 ms | 175.5 ms | 2.24 s | 0.29 | 0.94 | 0.214 | 0.74% |
| StagedDense | 322.2 ms | 134.1 ms | 188.1 ms | 2.27 s | 1.00 | 0.99 | 0.000 | 0.99% |

NED is normalized echo density (fraction of locally mean-centered samples beyond one local standard deviation, divided by Gaussian expectation 0.3173). A value near 1 indicates noise-like local sample statistics, not a subjective sound-quality score. Calculated in 50-ms windows. Stereo correlation measured over 600 ms from the peak. T60 is inferred from the post-peak integrated energy curve over -5 to -35 dB; not a directly observed 60 dB decay. The centered envelope window makes the onset metric an approximate energy threshold rather than literal first nonzero sample. CPU is the median wall time of 3 x 20 seconds of deterministic stereo broadband processing, expressed as percentage of one core's audio realtime budget on this Linux sandbox, including finite checks/checksum but excluding setup/allocation/file IO. It is not a Cubase or VST3 benchmark. Timing differences below a few tenths of a percent should not be overinterpreted.

## Findings
- Hybrid is the first choice for a continuous audible swell with high density, low measured correlation and modest computational cost. StagedDense is a strong alternative for a delayed, smoother emergence, with better independence of rise and decay.
- StagedDense diffusion improved peak density from 0.29 to 1.00 and stereo correlation from 0.214 to approximately zero versus Staged at similar peak time.
- The pure all-pass option is strongly coupled: at 1 s nominal decay it measured 2.10 s and the peak moved to 486 ms. It is a possible vintage texture, not our most controllable engine.
- Hybrid nominal 100/300/700 ms rise produced 128/304/585 ms peaks; StagedDense 187/322/532 ms. Refine time mappings, especially hybrid short rise and staged fixed-delay floor.
- Hybrid nominal 1/2.5/6 s decay produced 1.09/2.27/5.33 s estimated T60; peak moved from 249 to 342 ms. StagedDense 0.93/2.27/5.36 s with peaks 311/322/322 ms.
- 44.1/48/96 kHz nominal-reference measurements were run. Hybrid peaked at approximately 304 ms at all three rates; 96 kHz reference compute load 1.55% of an audio realtime core budget.
- Extreme hybrid 30 ms/0.1 s and 2000 ms/20 s, modulation 2, completed finite 20-second broadband stress passes. Actual envelope peak was 78 and 1741 ms, T60 0.12 and 18.29 s: controls require calibration.
- All zero-modulation candidates gave exact sample-matched responses for impulses one second apart; modulated trials gave nonzero differences. The -400 dB residual in the CSV is a numerical reporting floor for exact zero, not a physical dynamic-range measurement.
- High-frequency energy falls faster than low-frequency energy in the FDNs. For Hybrid at the reference setting, band T60 is approximately 2.50 s at 250 Hz, 2.36 s at 1 kHz, 1.65 s at 4 kHz, 1.22 s at 8 kHz. This is a starting damping setting, not a hardware match.

## Before production
Calibrate wet gain and rise/decay mapping; tune low-frequency and high-frequency damping separately; trial continuously variable density and true stereo width; use smooth runtime parameter changes (delay-time changes require dual-read/crossfade or alternate handling); prevent denormals; assess clipping and long-running stability; add real guitar DI/post-amp listening tests; add a JUCE plugin wrapper. The prototype is per-sample causal (no block lookahead) but a plugin's latency, automation, host integration, and actual subjective quality have not been verified. No plugin binary was built. The trial was originally conducted standalone; its source and measurements are archived here.
