# Trial 03 — CPU optimization, exact-output engine

This experiment keeps Trial 02 as the reference and provides the optimized core in `BloomTrial3.hpp` (`bloom_opt::Engine`). Its settings and topology correspond to Trial 02; the converter itself is reused unchanged. There is no JUCE or VST3 wrapper yet.

## Changes

1. **Batched modulation.** The independent rotation oscillators, random-target interpolation and delay offsets are stored as structure-of-arrays, so equivalent per-sample arithmetic can be vectorized. Modulation is not decimated or approximated. The rare random-target updates remain scalar and each lane keeps its original random seed, recurrence, and update order.
2. **Power-of-two delay rings.** Bitmask wrap replaces conditional wrap, and fixed delays cache integer/fractional taps. In unmodulated modes, the whole modulation bank is bypassed and the reads use a specialized fixed-delay path. Signed 32-bit conversion of positive fractional tap locations is safe within tested audio sample rates and configured rise times.
3. **Feedback damping batches.** The eight FDN reads are gathered, then high- and low-frequency loss calculations run in contiguous state arrays. Shared filter coefficients and feed terms are precomputed at prepare time. Feedback gain, stereo accumulation, and Hadamard transform retain their original operation order.
4. **Compile-time diffuser paths.** Stages that never have damping skip that code path; the damped tail stages retain their configurable filters.

A first test changing the ring and fixed-delay path alone was beneficial in fixed modes but produced mixed changes under modulation. Batched modulation was the major improvement. GCC's vectorization report confirmed 16-byte vector instructions for the modulation and feedback damping loops. No hardware sampling profiler was available; the reported measurements are end-to-end interleaved benchmarks.

## Reference comparison

48 kHz, 300 ms nominal rise, 2.5 s nominal decay, 0.65 modulation, 8.5 kHz damping, no bass damping or ADC. Each percentage expresses a fraction of one core's real-time audio budget (lower is better).

| Algorithm | Trial 02 CPU | Trial 03 CPU | Reduction |
|---|---:|---:|---:|
| Cascade | 0.623% | 0.310% | 50.3% |
| Hybrid | 0.846% | 0.474% | 43.9% |
| Staged | 0.832% | 0.525% | 36.9% |
| StagedDense | 1.173% | 0.726% | 38.1% |

With maximum modulation, 3 kHz HF damping, bass ratio 0.4, diffusion 0.8, and 12-bit wet-input converter enabled at 48 kHz, the reductions were 43.0%, 40.2%, 32.1%, and 38.2% respectively. At 96 kHz with reference settings the corresponding optimized loads were 0.618%, 0.965%, 1.086%, and 1.469%. Across all 24 cases the mean relative reduction was 37.7% (range 13.7–51.3%). All are standalone sandbox timings, not host or Windows VST3 results.

## Exactness and endurance

`bench.cpp` compares Trial 02 and Trial 03 in the same binary, interleaving five 12-second stereo broadband timings per candidate, median reported. Both paths use the same compiler flags, including disabled floating-point contraction. It compares every output sample's bit representation and checks finiteness for stereo broadband noise, an impulse, a pair of sine waves, and a stereo-isolated noise burst followed by silence. It also exercises 44.1/48/96 kHz, no modulation, strong modulation, bass damping, ADC, changed diffusion, short and long rise/decay. All 24 passed.

`soak.cpp` additionally compares all samples through 12 longer/reprepare cases: 75 seconds at 48 kHz with 2-second rise, 20-second decay, high modulation, 12-bit converter and bass/HF damping (15 s noise and 60 s tail); 30 seconds at 96 kHz and 16-bit converter; then 12 seconds at 44.1 kHz with very short settings and ADC/modulation disabled. All passed with exact finite stereo output. This is evidence at tested settings and compiler configuration, not a proof for every possible setting or compiler.

## Memory tradeoff

The power-of-two rings can use up to nearly twice the storage of exact-sized rings. Estimated delay-buffer allocation at the 48 kHz reference setting, excluding small state objects, is approximately:

| Algorithm | Trial 02 | Trial 03 |
|---|---:|---:|
| Cascade | 196 KiB | 264 KiB |
| Hybrid | 171 KiB | 248 KiB |
| Staged | 382 KiB | 544 KiB |
| StagedDense | 351 KiB | 519 KiB |

At maximum rise and modulation, the largest of these tested layouts grows from about 2.0 MiB to 3.1 MiB in plain Staged at 48 kHz. No allocation occurs during rendering. These are computed ring-size estimates, not total process RSS.

## Reproduce

From this directory, using GCC 14.2.0 or an equivalent C++17 compiler:
```sh
make
./bench > results/cpu_comparison.csv
./soak > results/soak.txt
```

Build the future production core with precise floating-point math (no fast-math; prevent FP contraction in both the reference and optimized builds when bitwise regression is required). Keep Trial 02 intact. Automation, denormal handling in the host, CPU scheduling, plug-in latency, actual subjective listening evaluation and Windows compiler integration still need production-level testing. Do not infer true host CPU usage from these numbers.
