# MiBoX DSP refresh Stage 0 baseline

Quantitative V1 baseline measured on commit `c97a0b84` (full SHA `c97a0b84e8a93be7f746539ed262bcdc0dc49eb2`, tag `v1-dsp-baseline`) before any Stage 1 architectural changes in [dsp-refresh-plan.md](dsp-refresh-plan.md).

## Test environment and commands

| Field | Value |
| --- | --- |
| Date | 2026-12-25 |
| Commit / tag | `c97a0b84` (`v1-dsp-baseline`) |
| CPU | AMD Ryzen 7 7840HS w/ Radeon 780M Graphics (8 cores, 16 logical, 3801 MHz max) |
| OS | Microsoft Windows 11 Pro 10.0.26300 (build 26300) |
| Compiler | `C:/Program Files/LLVM/bin/clang++.exe` (Release build, `build-tests`) |
| Build warnings | `0` from `Source/` and `tests/` (`py tests/lib/check_compiler_warnings.py`) |

Commands run:

```powershell
cmake --build build-tests --config Release --target j37_process_block_profile j37_oversampler_alias j37_oversampler_null j37_reference_render --parallel
.\build-tests\bin\j37_process_block_profile.exe --sweep
.\build-tests\bin\j37_process_block_profile.exe
.\build-tests\bin\j37_oversampler_alias.exe
.\build-tests\bin\j37_oversampler_null.exe
.\build-tests\bin\j37_reference_render.exe --check
```

## Full processor rate and block sweep

`FirstAudioProcessor` stereo, oversampling OFF, `mix = 100%`, `transport = PLAY`, 200 warm-up blocks, 400 measured blocks.

| Rate / block | Mean (us) | Median (us) | p95 (us) | p99 (us) | Mean / p99 % core | RT multiple | ns/smp | Allocs / frees |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `44.1 kHz / 64` | 55.5 | 53.3 | 69.8 | 70.2 | 3.83% / 4.84% | 27.2x | 832.8 | 0 / 0 |
| `44.1 kHz / 256` | 220.6 | 221.6 | 232.5 | 234.1 | 3.80% / 4.03% | 26.2x | 865.6 | 0 / 0 |
| `44.1 kHz / 512` | 428.3 | 428.1 | 434.5 | 436.1 | 3.69% / 3.76% | 27.1x | 836.1 | 0 / 0 |
| `44.1 kHz / 1024` | 879.0 | 873.9 | 923.0 | 954.9 | 3.79% / 4.11% | 26.6x | 853.4 | 0 / 0 |
| `48.0 kHz / 64` | 56.4 | 54.2 | 70.7 | 73.5 | 4.23% / 5.51% | 24.6x | 846.9 | 0 / 0 |
| `48.0 kHz / 256` | 220.1 | 219.0 | 232.8 | 235.2 | 4.13% / 4.41% | 24.4x | 855.5 | 0 / 0 |
| `48.0 kHz / 512` | 436.3 | 435.7 | 442.4 | 446.0 | 4.09% / 4.18% | 24.5x | 851.0 | 0 / 0 |
| `48.0 kHz / 1024` | 872.7 | 872.0 | 883.1 | 890.0 | 4.09% / 4.17% | 24.5x | 851.6 | 0 / 0 |
| `88.2 kHz / 64` | 54.7 | 52.7 | 68.0 | 70.2 | 7.54% / 9.67% | 13.8x | 823.4 | 0 / 0 |
| `88.2 kHz / 256` | 215.3 | 218.6 | 226.3 | 229.1 | 7.42% / 7.89% | 13.3x | 853.9 | 0 / 0 |
| `88.2 kHz / 512` | 433.1 | 433.3 | 439.3 | 443.9 | 7.46% / 7.65% | 13.4x | 846.3 | 0 / 0 |
| `88.2 kHz / 1024` | 865.7 | 865.0 | 875.3 | 883.3 | 7.46% / 7.61% | 13.4x | 844.7 | 0 / 0 |
| `96.0 kHz / 64` | 56.2 | 54.1 | 69.7 | 70.7 | 8.42% / 10.61% | 12.3x | 845.3 | 0 / 0 |
| `96.0 kHz / 256` | 210.6 | 214.6 | 220.4 | 223.5 | 7.90% / 8.38% | 12.4x | 838.3 | 0 / 0 |
| `96.0 kHz / 512` | 431.2 | 431.7 | 438.9 | 442.5 | 8.08% / 8.30% | 12.4x | 843.2 | 0 / 0 |
| `96.0 kHz / 1024` | 851.0 | 851.2 | 861.2 | 866.6 | 7.98% / 8.12% | 12.5x | 831.2 | 0 / 0 |
| `192.0 kHz / 64` | 54.6 | 52.6 | 67.3 | 67.8 | 16.37% / 20.34% | 6.3x | 821.9 | 0 / 0 |
| `192.0 kHz / 256` | 213.9 | 216.0 | 224.8 | 227.0 | 16.04% / 17.03% | 6.2x | 843.8 | 0 / 0 |
| `192.0 kHz / 512` | 416.8 | 416.6 | 422.5 | 425.9 | 15.63% / 15.97% | 6.4x | 813.7 | 0 / 0 |
| `192.0 kHz / 1024` | 856.6 | 864.5 | 878.0 | 885.4 | 16.06% / 16.60% | 6.2x | 844.2 | 0 / 0 |

Peak RSS across the full `--sweep` run: **126.77 MB**.

## Global oversampling share (`48 kHz / 512`, 1500 blocks)

| Factor | Processor mean / med (us) | Processor % core (mean / p99) | JUCE OS only (med us) | HIIR OS only (med us) | Filter share of block |
| --- | --- | --- | --- | --- | --- |
| `OFF` | 435.2 / 434.8 | 4.08% / 4.17% | n/a | n/a | n/a |
| `2x` | 879.2 / 873.1 | 8.24% / 9.21% | 18.5 | 5.9 (-68.1%) | 2.1% |
| `4x` | 1749.9 / 1753.9 | 16.41% / 17.03% | 39.6 | 16.9 (-57.3%) | 2.3% |
| `8x` | 3460.1 / 3451.3 | 32.44% / 33.71% | 76.7 | 40.0 (-47.8%) | 2.2% |
| `8x / 96 kHz` | 3487.1 / 3497.4 | 65.38% / 66.37% | n/a | n/a | n/a |

Peak RSS for the default profile run: **73.32 MB**. At every global oversampling factor, the filters account for only 2.1% to 2.3% of block time; 97.7% to 97.9% is running the entire engine at the elevated rate. HIIR reported and measured latencies match: `2.637` (`2x`), `3.941` (`4x`), and `4.722` (`8x`) samples.

Processor impulse peak lag without a `timerCallback()` tick at `48 kHz / 256`: `OFF` reported `0` / measured `0`, `2x` reported `0` / measured `5`, `4x` reported `0` / measured `6`, `8x` reported `0` / measured `7` samples.

## Per-module V1 benchmarks (`48 kHz / 256`, stereo)

| Module | Mean (us) | Median (us) | p95 (us) | p99 (us) | Mean / p99 % core | Allocs / frees | Lag measured / declared (smp) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `ParametricEq (12b/4dyn)` | 30.18 | 30.10 | 30.40 | 34.20 | 0.57% / 0.64% | 0 / 0 | 14 / 0 (note 1) |
| `StandardCompressor` | 7.27 | 7.30 | 7.30 | 7.40 | 0.14% / 0.14% | 0 / 0 | 0 / 0 |
| `Limiter TP (0 ms)` | 11.72 | 11.70 | 11.80 | 13.30 | 0.22% / 0.25% | 0 / 0 | 0 / 0 |
| `Limiter TP (5 ms)` | 11.04 | 11.00 | 11.20 | 12.90 | 0.21% / 0.24% | 0 / 0 | 240 / 0 (bug G3) |
| `Clipper (Hard)` | 5.82 | 5.80 | 5.80 | 6.30 | 0.11% / 0.12% | 0 / 0 | 0 / 0 |
| `Clipper (Soft Tanh)` | 6.01 | 6.00 | 6.10 | 6.10 | 0.11% / 0.11% | 0 / 0 | 0 / 0 |
| `Saturation (Valve)` | 15.59 | 15.50 | 15.60 | 18.90 | 0.29% / 0.35% | 0 / 0 | 0 / 0 |
| `TransientShaper` | 3.56 | 3.50 | 3.60 | 3.70 | 0.07% / 0.07% | 0 / 0 | 0 / 0 |
| `Rider (LUFS auto)` | 10.37 | 10.30 | 10.40 | 10.70 | 0.19% / 0.20% | 0 / 0 | 0 / 0 |
| `FxDynamics::Gate` | 1.50 | 1.50 | 1.50 | 1.60 | 0.03% / 0.03% | 0 / 0 | 0 / 0 |
| `FxDynamics::DeEsser` | 5.46 | 5.40 | 5.50 | 5.50 | 0.10% / 0.10% | 0 / 0 | 0 / 0 |
| `FxDynamics::DeHarsh` | 6.67 | 6.60 | 6.70 | 7.10 | 0.12% / 0.13% | 0 / 0 | 0 / 0 |
| `FxDynamics::DeBox` | 6.70 | 6.70 | 6.70 | 8.50 | 0.13% / 0.16% | 0 / 0 | 0 / 0 |
| `FxDynamics::MouthDeClick` | 3.73 | 3.70 | 3.80 | 4.80 | 0.07% / 0.09% | 0 / 0 | 0 / 0 |
| `FxDynamics::AntiSpike` | 0.97 | 1.00 | 1.00 | 1.00 | 0.02% / 0.02% | 0 / 0 | 0 / 0 |
| `FxDynamics::Multiband` | 33.56 | 33.40 | 33.80 | 37.40 | 0.63% / 0.70% | 0 / 0 | 0 / 0 |
| `CorrectorStage` | 30.11 | 30.00 | 30.40 | 34.00 | 0.56% / 0.64% | 0 / 0 | 0 / 0 |
| `DattorroRoom` | 15.79 | 15.70 | 16.10 | 18.90 | 0.30% / 0.35% | 0 / 0 | 0 / 0 |

Note 1: `ParametricEq` peak lag of 14 samples reflects minimum-phase dispersion across 12 boosted/cut bands, not buffering latency. `Limiter TP (5 ms)` exhibits a genuine 240-sample buffering lag with `0` declared host latency.

## Denormal-decay tail and rapid graph-swap stress

| Test (`48 kHz / 256`) | Mean (us) | p99 (us) | Audio allocs / frees |
| --- | --- | --- | --- |
| `ParametricEq (Q=8)` silent decay (256 blocks) | 21.84 | 25.30 | 0 / 0 |
| `DattorroRoom (size 0.85)` silent decay (256 blocks) | 15.81 | 16.70 | 0 / 0 |
| `FirstAudioProcessor` silent decay (256 blocks) | 195.18 | 209.70 | 0 / 0 |
| `GraphSwapController` 256 rapid swaps | 0.89 | 1.70 | 0 / 0 |

## Oversampler alias, oversampler null, and reference render

`j37_oversampler_alias` (`48 kHz`, mono `32768`-sample window, `tanh` drive `8.0`, control without OS `-47.0 dB`):

| Factor | Chain | Latency (smp) | Alias/signal (dB) |
| --- | --- | --- | --- |
| `2x` | JUCE | 4.000 | -82.2 |
| `2x` | HIIR | 2.637 | -71.6 |
| `4x` | JUCE | 6.000 | -77.6 |
| `4x` | HIIR | 3.941 | -75.8 |
| `8x` | JUCE | 6.000 | -87.0 |
| `8x` | HIIR | 4.722 | -81.2 |

`j37_oversampler_null` (all chains matched):

- `44.1 kHz`: null `-45.1` to `-15.3 dB`, level `0.05 dB`
- `48 kHz`: null `-46.9` to `-15.3 dB`, level `0.05 dB`
- `88.2 kHz`: null `-61.3` to `-15.4 dB`, level `0.05 dB`
- `96 kHz`: null `-63.4` to `-15.0 dB`, level `0.05 dB`
- `192 kHz`: null `-80.9` to `-17.7 dB`, level `0.03 dB`

`j37_reference_render --check` (**PASSED, 0 failures**):

- `tape`: checksum `8a4221be49a804d5`, RMS `0.123628`, peak `0.258073` (sample 167 of 96256)
- `tape2x`: checksum `0a85f9279797d3e3`, RMS `0.125902`, peak `0.230388` (sample 388 of 96256)
- `tape_char`: checksum `b709ab3991460285`, RMS `0.107035`, peak `0.221835` (sample 167 of 96256)

## Transcendental audit across `Source/DSP/` and `Source/Graph/`

40 files contain transcendental or dB-conversion calls; 19 files contain hits inside `process*` / `shapeSample` hot functions:

| File | Total | Hot-func hits | Hot-func symbols | Full breakdown |
| --- | --- | --- | --- | --- |
| `Source/DSP/Fx/FxDynamics.h` | 24 | 13 | `std::log10`, `std::pow` | `std::exp:11`, `std::log10:2`, `std::pow:11` |
| `Source/Graph/InsertRackEngine.h` | 9 | 5 | `decibelsToGain`, `gainToDecibels`, `std::log10`, `std::pow`, `std::tan` | `decibelsToGain:1`, `gainToDecibels:1`, `std::exp:4`, `std::log10:1`, `std::pow:1`, `std::tan:1` |
| `Source/DSP/VinylStage.h` | 5 | 5 | `std::cos`, `std::sin` | `std::cos:1`, `std::sin:4` |
| `Source/DSP/RiderProcessor.h` | 10 | 4 | `j37math::` | `j37math:::9`, `std::pow:1` |
| `Source/DSP/ClipperProcessor.h` | 9 | 4 | `std::atan`, `std::log10`, `std::tanh` | `std::atan:1`, `std::exp:2`, `std::log10:2`, `std::pow:3`, `std::tanh:1` |
| `Source/DSP/Fx/FxDrive.h` | 3 | 3 | `std::pow`, `std::sin` | `std::pow:2`, `std::sin:1` |
| `Source/DSP/Fx/FxPrimitives.h` | 12 | 2 | `std::log`, `std::tanh` | `std::cos:1`, `std::exp:3`, `std::log:1`, `std::pow:1`, `std::sin:4`, `std::tan:1`, `std::tanh:1` |
| `Source/DSP/AutoGainCompensator.h` | 8 | 2 | `decibelsToGain`, `gainToDecibels` | `decibelsToGain:3`, `gainToDecibels:3`, `std::log10:1`, `std::pow:1` |
| `Source/DSP/MultibandPhaseGuard.h` | 7 | 2 | `std::cos`, `std::sin` | `std::cos:3`, `std::exp:1`, `std::sin:3` |
| `Source/DSP/Fx/FxFilter.h` | 6 | 2 | `std::tanh` | `std::exp:3`, `std::pow:1`, `std::tanh:2` |
| `Source/DSP/Fx/FxPitch.h` | 6 | 2 | `std::sin` | `std::cos:1`, `std::exp:1`, `std::pow:1`, `std::sin:3` |
| `Source/DSP/LimiterProcessor.h` | 6 | 2 | `std::log10` | `std::exp:1`, `std::log10:2`, `std::pow:2`, `std::tanh:1` |
| `Source/DSP/Fx/FxModulation.h` | 3 | 2 | `std::pow` | `std::pow:2`, `std::tan:1` |
| `Source/DSP/StandardCompressor.h` | 3 | 2 | `decibelsToGain`, `gainToDecibels` | `decibelsToGain:1`, `gainToDecibels:1`, `std::exp:1` |
| `Source/DSP/ParametricEq.h` | 17 | 1 | `std::log10` | `std::cos:4`, `std::exp:4`, `std::log10:3`, `std::pow:2`, `std::sin:4` |
| `Source/DSP/SubharmonicGenerator.h` | 8 | 1 | `std::cos` | `std::cos:1`, `std::exp:7` |
| `Source/DSP/LoudnessMeter.h` | 6 | 1 | `j37math::` | `j37math:::2`, `std::pow:2`, `std::tan:2` |
| `Source/DSP/RealtimePitchShifter.h` | 1 | 1 | `std::cos` | `std::cos:1` |
| `Source/DSP/SaturationModuleStage.h` | 1 | 1 | `std::exp` | `std::exp:1` |

The remaining 21 files (`InputStage.h`, `SpectrumAnalyser.h`, `ThreeBandEq.h`, `GlueCompressor.h`, `ModalVoice.h`, `TapeModulation.h`, `VinylSetup.h`, `DattorroRoom.h`, `HotPathMath.h`, `J37Math.h`, `MixCrossfader.h`, `ParameterSnapshot.h`, `PitchCorrectionRule.h`, `SaturationCore.h`, `TapeTransportFrame.h`, `FxStutter.h`, `FxRack.h`, `HarmonicAnalyser.h`, `RepitchStage.h`, `TapeSaturationDrive.h`, `TapeVoicing.h`) have `0` matches inside `process*` functions by lexical scan.
