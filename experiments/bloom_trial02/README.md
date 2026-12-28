# Trial 02 — independent damping, diffusion and optional vintage ADC

This extends Trial 01 without modifying the original experiment. It is a generic, original DSP exploration, not a replica of an Alesis, Yamaha or other hardware converter.

## Proposed controls

| Control | DSP | Range / default |
|---|---|---|
| HF damping | Low-pass inside each FDN feedback loop; also on the last four all-pass delay read paths in Cascade | Off or 100 Hz–45% of host rate; default 8.5 kHz |
| Bass damping | Additional low-frequency shelf loss in the same loops; its DC gain is calculated from line delay and target LF-to-mid decay ratio | 0.1–1.0 ratio; default 1.0 (off) |
| Bass damping frequency | Low-shelf transition region | 40–1000 Hz; default 180 Hz |
| Diffusion | Changes coefficients of input diffusion stages, not FDN feedback gains | 0–1; default 0.5 (Trial 01 coefficients) |
| Vintage ADC | Optional input bandwidth, conversion clock, word length, and drive | Off by default |
| ADC bits | Uniform PCM quantization without dither | 8–24 bits when on |
| ADC clock | Emulated conversion rate, clamped no higher than host rate | 8 kHz to host rate; suggested 24 or 32 kHz |
| ADC bandwidth | Fourth-order anti-alias filter and fourth-order reconstruction filter, with interpolation between virtual samples | 1 kHz to 40% of converter rate |
| ADC drive | Gain before conversion, unity compensated after conversion | −18 to +18 dB, default 0 |

ADC applies only to the wet input before the diffusion/reverb network; no digital degradation is recursively imposed on the feedback lines. Bypass is exact. It models intentional bandlimiting, lower-rate conversion, and finite quantization. It is not an accurate representation of any particular ADC chip, compander, anti-alias filter or noise floor. The reconstructed wet signal is one virtual sample interval behind the converter plus filter phase delay; no input lookahead is used. No dry signal is processed by this wet-only DSP. A future wet-output High Cut is independent of feedback damping and is not part of this experiment.

## Suggested vintage presets

- Clean / modern: ADC off.
- Vintage 16: 16 bit, 32 kHz clock, 11 kHz nominal bandwidth.
- Vintage 12: 12 bit, 24 kHz clock, 8.5 kHz nominal bandwidth.
- Lo-fi 8: 8 bit, 16 kHz clock, 5.5 kHz nominal bandwidth (converter-only stress characterization).

The quantizer's silence is exactly silent without dither; very low-level inputs can disappear (e.g. the tested -80 dBFS 1 kHz sine at 12 bits). Residual aliasing and finite-word distortion are intentional possible coloration, not an ideal transparent SRC. ADC-specific control changes are static in this standalone prototype, not yet automatable.

## Reproduce

C++17, NumPy and SciPy are required. The earlier trial must exist at the adjacent path.
```sh
make
python3 run_controls.py
make -C ../bloom_trial
python3 verify_reference.py
```

## Measured outcomes

At 48 kHz, 300 ms nominal rise, 2.5 s nominal decay, moderate modulation. RT60 estimates use the post-peak integrated band energy slope from -5 to -35 dB. Actual decay can depend on modulation and the damping control. The data are measured on the standalone engine rather than a VST3.

### Hybrid
| HF damping | 125 Hz T60 | 1 kHz T60 | 4 kHz T60 | 8 kHz T60 |
|---|---:|---:|---:|---:|
| Off | 2.50 s | 2.46 s | 2.22 s | 1.87 s |
| 8.5 kHz | 2.50 s | 2.35 s | 1.65 s | 1.22 s |
| 3 kHz | 2.48 s | 1.90 s | 0.91 s | 0.74 s |
| 8.5 kHz + bass ratio 0.4 | 1.47 s | 2.24 s | 1.63 s | 1.21 s |

The ADC changes the coloration of the initial material rather than directly damping the tail. With 8.5 kHz HF damping, the Hybrid's 8 kHz-band total impulse energy falls by about 2.0 dB for Vintage 16 and 3.5 dB for Vintage 12; midrange T60 remains 2.35–2.36 s. On a standalone -6 dBFS 8 kHz sine, converter-only fundamental attenuation is -2.57 dB and -6.32 dB respectively. The input filter changes the spectral mix, so broadband decay estimates may still shift.

### Dense staged
| HF damping | 125 Hz T60 | 1 kHz T60 | 4 kHz T60 | 8 kHz T60 |
|---|---:|---:|---:|---:|
| Off | 2.52 s | 2.49 s | 2.21 s | 1.88 s |
| 8.5 kHz | 2.52 s | 2.38 s | 1.69 s | 1.21 s |
| 3 kHz | 2.51 s | 1.97 s | 0.87 s | 0.55 s |
| 8.5 kHz + bass ratio 0.4 | 1.50 s | 2.27 s | 1.66 s | 1.20 s |

## Regression and limitations

- All four original impulse baselines compared bit-identically at 48 kHz with diffusion centered, bass damping and ADC off and the **original HF setting** (Cascade HF off; FDN variants 8.5 kHz). Changing otherwise bypassed converter clock, bandwidth, and drive also produced exact output matches.
- New default Cascade HF damping is 8.5 kHz, so it differs deliberately from Trial 01 unless the damper is switched off.
- 37 engine configurations and 56 standalone converter tone tests completed. Engine tests include broadband finite-output checks, 44.1/48/96 kHz tests and an extreme long-rise/long-decay dense staged stress point. This is not a full sample-rate, parameter-automation or long-duration stability validation.
- Diffusion changes the impulse envelope as well as density. Hybrid NED at peak was 0.78 / 0.96 / 0.98 for diffusion 0.2 / 0.5 / 0.8 respectively (peak 307 / 304 / 249 ms). Plain Staged contains no input diffuser, so diffusion does nothing for it. Cascade's high setting does not monotonically increase NED; this is a coefficient control, not yet a calibrated density control.
- Higher damping may move the broadband envelope peak because frequency bands decay differently. LF decay ratio is defined at DC, so 125 Hz does not necessarily equal the requested T60 ratio.
- The reference Hybrid benchmark used about 0.80% of a single realtime core budget, Vintage 16 0.86% and Vintage 12 0.88%. These are standalone CPU timings, not host measurements; differences are small relative to timing variability.
- This trial does not implement realtime parameter automation, plugin controls, a full analog converter nonlinearity, wet gain calibration or final GUI. The ADC emulation is optional and generic; listen before settling on production presets.
