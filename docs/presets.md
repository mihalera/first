# Factory presets

Sixty-five presets ship in `Source/Presets/Factory/`, each one a complete machine state. A
preset replaces the whole panel in a single undoable step: every control it does not name stays
at its neutral value rather than at whatever the last session left there, because every file
states all 275 preset parameters.

They are intended as starting points, not as finished masters - each names the job it was
written for and the stages it leans on, so you can hear what a page does before you touch it.

| | What it is for |
|---|---|
| **Minimum** | A null test: the signal comes out as it went in. |
| **Maximum** | Every parameter at the top of its range - a demo of the machine's ceiling, not a mix. |
| **Default** | The starting state an empty instance exposes: J37 at 15 ips, modest drive, real hiss. |

**Minimum** is the one preset that must not process. Every machine list sits on `Off`, every
amount is at zero, the filters are open (20 Hz to 20 kHz) and switched off, the compressor is
1:1 at 0 dB, and only the controls whose *centre* means "no change" keep a centre - a stereo
width of 0 is mono, and a tone of 0 is a tilt. If it changes what you hear, it is a bug;
`tests/presets/check_presets.py` compares it against that transparent table so the mistake
cannot come back.

**Maximum** is the opposite contract: it may never sit below another factory preset on any
amount, so it is the ceiling of the bank rather than one more loud preset. It does leave
BYPASS, DELTA and POLARITY alone - a switch is not an amount.

## Bus, master and glue

| Preset | What it is for | What it sets |
|---|---|---|
| **Gentle Warmth** | The first tape pass on a mix that is already right. | J37 at 15 ips, DRIVE 28 %, MIX 65 %, SUB-FUND 15 %, input -3 dB; hiss 15 %. |
| **Bus Glue Tape** | Glue a drum bus or a full mix without hearing the tape. | Ampex 456, DRIVE 62 %, MIX 100 %, TONE 66 %, CHAR 62 %, 2x oversampling, a touch of WEAR and MECHANICS, transient ATK +0.1 at 35 %. |
| **Clean Glue** | Transparent glue where the low end must stay tight. | Chrome at 30 ips, DRIVE 22 %, MIX 45 %, input -6 dB, both filters off. |
| **Tight Bus** | Shorten a bus that smears; keep the front and lose the tail. | J37, MIX 55 %, transient SUS -0.45 with ATK +0.25 at 70 %, input +0.5 dB. |
| **Wide Master** | Open the sides of a finished master. | J37, MIX 55 %, WIDTH 62 %, out HIGH +1.5 dB, multiband Stereo Control (120 Hz bass mono, high 122 %), soft Clipper +1.6 dB, True Peak Limiter -1.0 dBTP. |
| **Master Bounce** | The sound of a mix bounced to tape and back. | J37 at 15 ips, 4x oversampling, DRIVE 40 %, DIST 30 %, ping-pong 30 %, transient 40 %, soft Clipper +2 dB, Limiter -0.8 dB, Stereo Control (115 Hz mono). |
| **Master Safety** | A master-bus setting that cannot hurt the programme. | Chrome at 30 ips, 4x oversampling, DRIVE 25 %, DIST 5 %, wow 5 %/flutter 7 %, Stereo Control (100 Hz bass mono), True Peak Limiter -1.0 dBTP. |
| **Ferric Master** | The 456-era sheen on a finished master. | RTM SM911, DRIVE 34 %, out HIGH +0.5 dB, light WEAR, soft Cubic Clipper +1.4 dB, True Peak Limiter -1.0 dBTP, Stereo Control (110 Hz mono). |
| **Bright Air Tape** | Tape character on a piano or a mix that must stay open. | Studer A800 at 30 ips, DRIVE 55 %, TONE 68 %, in HIGH +2 dB, WIDTH 58 %, output -0.5 dB. |

## Drums

| Preset | What it is for | What it sets |
|---|---|---|
| **Drum Slam** | Drums through a hot machine. | Studer A800 at 30 ips, 4x oversampling, DRIVE 75 %, DIST 18 %, transient ATK +0.55 / SUS -0.3 at 80 %, Gate -36 dB, hard Clipper +3.5 dB, Sub-Fund 22 %. |
| **Drum Room Warm** | Add size without reverb-mush. | Ampex 456 at 7.5 ips, DRIVE 55 %, REVERB 22 %, ping-pong 20 %, transient 70 % with SUS +0.25, out LOW +1.5 dB. |
| **Transient Punch** | Make a close drum sound hit harder. | J37, MIX 65 %, transient ATK +0.6 / SUS -0.2 at 85 %, input HIGH +0.5 dB, hiss 10 %. |
| **Soft Touch** | Take the click off a bright kit. | Transient ATK -0.55 / SUS +0.15 at 75 %, DRIVE 32 %, MIX 60 %, TONE 42 %, noise 2 %. |

## Vocals

| Preset | What it is for | What it sets |
|---|---|---|
| **Vocal Rail** | A vocal that sits forward without EQ surgery. | Vocal voicing, J37 at MIX 70 %, RMS Rider -18 dB, Cleanup (de-esser/de-box/de-click), Anti-Res 28 %, Exciter 5.5 kHz, input EQ LOW -1.5 / MID +2 / HIGH +2.5 dB. |
| **Vocal Presence** | De-ess and lift a vocal in one step. | Studer A800, PRESENCE 70 %, Cleanup (de-esser 42 %/de-harsh 26 %), Anti-Res 36 %, Exciter 6.2 kHz, Dimension air, ducking Plate Reverb. |

## Bass

| Preset | What it is for | What it sets |
|---|---|---|
| **Bass Weight** | Add the octave-below weight a DI bass lacks. | Studer A800 at 30 ips, 4x oversampling, SUB-FUND 65 %, soft Clipper +2.2 dB, in LOW +4 dB, out LOW +1 dB, DRIVE 48 %. |
| **Bass Console** | A bass recorded through a console rather than a plugin chain. | Ampex 456, Preamp 42 %, DI XFMR, Console Transformer 36 %, Sub-Fund 24 %, DRIVE 50 %, SAG 30 %. |

## Workflow templates

| Preset | Purpose | Starting point |
| --- | --- | --- |
| **Template: Empty** | Bit-exact neutral starting chain with zero hidden coloration. | All neutral defaults, 100 % dry/wet neutral pass-through. |
| **Template: Mixing** | Clean mixing starting template. | Activates `cleanup`, `gate`, `rider`, and `stereo_control` at neutral ready defaults. |
| **Template: Mastering** | Mastering template configured with True Peak limiter and soft clipper defaults. | Activates `clipper` (-0.3 dB Soft Mode), `limiter` (-1.0 dBTP True Peak), `stereo_control` (100 Hz bass mono), and `master_autoeq` (Pink target, 0 % amount). |

## Guitar: valves, amps and transformers

These three blend saturation principles rather than running one machine: the SOURCE knobs
share the stage, so a valve, a pentode and an iron transformer can each contribute their
own nonlinearity.

| Preset | What it is for | What it sets |
|---|---|---|
| **British Valve** | The EL34 midrange push on a DI or a reamp. | EL34 valve 80 % + tape 20 %, Marshall Plexi, DRIVE 55 %, DIST 30 %, in LOW -1.5 / MID -1 dB. |
| **Plexi Bite** | A hard, bright rhythm guitar. | Marshall Plexi 93 %, 2x oversampling, DRIVE 72 %, DIST 38 %, CHAR 68 %, out HIGH +2 dB, filters off. |
| **Iron Bloom** | Iron and a Vox-style chime on a clean part. | Cinemag transformer 68 % + Vox AC30 16 %, DRIVE 48 %, in LOW +3 dB, WIDTH 60 %, DIST 34 %. |

## Worn media, radio and lo-fi

| Preset | What it is for | What it sets |
|---|---|---|
| **Vintage Lo-Fi** | An old record, not a broken one. | J37 at 7.5 ips, wow 22 %/flutter 28 %, VINYL 25 %, DIST 22 %, WEAR 20 %/MECHANICS 18 %, hiss 45 %. |
| **Wobbly Cassette** | A cassette that has been in a drawer. | Tape at 7.5 ips, wow 30 %/flutter 34 %, WEAR 28 %/MECHANICS 30 %, VINYL 30 %, hiss 50 %. |
| **Lo-Fi Radio** | A small speaker in the next room. | Chrome at 7.5 ips, TONE 28 %, WIDTH 35 %, hiss 55 %, VINYL 45 %, DIST 30 %, input +4 dB and output -4 dB. |
| **Shellac Radio** | A 78 through a valve set. | Shellac 78 print at VINYL 85 %, hiss 60 %, WIDTH 25 %, wow 30 %, EL34 drive 62 %, output -3 dB. |
| **Dubplate Dub** | A dub plate with the delay and the wear that come with it. | Dubplate print at VINYL 70 %, delay 220 ms at 42 % feedback, REVERB 22 %, WEAR 22 %/MECHANICS 20 %. |
| **12-bit Bounce** | The sampler that defined a decade. | 12-bit digital stage, no oversampling, DRIVE 52 %, DIST 15 %, delay 125 ms at 35 %, output -2 dB. |
| **Saturated Crunch** | Deliberate overload. | Ampex 456 at 30 ips, 4x oversampling, DRIVE 85 %, DIST 35 %, input +3 dB, out HIGH +2 dB. |
| **Mix Saturation** | Audible saturation that still holds a mix together. | Ampex 456, 4x oversampling, DRIVE 68 %, DIST 25 %, 2+3 track layout, WIDTH 40 %, out LOW -0.5 dB. |

## Effects-forward

| Preset | What it is for | What it sets |
|---|---|---|
| **Fuzz Stack** | A fuzz pedal in front of a driven machine. | 811 tape, DRIVE 85 %, CHAR 85 %, rack OVERDRIVE 50 % + FUZZ 90 % + WAVEFOLDER 35 %, SAG 25 %, compressor 4:1 at -22 dB with 55 % MIX. |
| **Broken Bits** | Digital destruction with no tape in the path. | Sample-hold machine (tape `Off`), BITCRUSHER 85 %, RATE CRUSHER 70 %, RING MOD 25 %, LO-FI mode, output -2 dB. |
| **Wide Chorus** | Width from modulation rather than from EQ. | CHORUS 75 % + PHASER 30 %, WIDTH 90 %, wow 40 %/flutter 35 %, MIX 85 %. |
| **Dub Echo** | A dub delay built from the machine's own echo. | BBD delay 240 ms at 65 % feedback, ping-pong 100 %, REVERB 30 %, MIX 90 %, output -2 dB. |


## Modern vocal presets

| Preset | What it is for | What it sets |
|---|---|---|
| **Modern Pop Lead** | Complete modern pop lead vocal chain. | Autotune 68 %, Rider -16 dB, Cleanup de-esser/de-box/de-click, Anti-Res, Exciter, Doubler/Dim, ducking Reverb, 1/8D Delay. |
| **Intimate Warm Vocal** | Close, warm triode vocal polish. | Preamp 32 %, Triode 12AU7, Rider -19 dB, light de-esser/de-click, intimate room Reverb, gentle Tape. |
| **Broadcast Voiceover** | Speech-ready voiceover and podcast chain. | Expander Gate, Cleanup de-esser/de-box/de-click + De-Noise, Anti-Res, LUFS Rider -14 dB, True Peak Limiter -1.5 dBTP. |
| **Rap Front & Punch** | In-your-face aggressive rap lead. | Hot Preamp, EL34 Valve, Cleanup, Soft Clipper +3.2 dB, Exciter 4.6 kHz, slapback Delay, subtle transient punch. |
| **Wide Pop Stack** | Thick layered hook/chorus vocal stack. | 4-voice Doubler, octave Harmony layer, Dimension air, Exciter, Cleanup, wide ducking Reverb and ping-pong Delay. |
| **Modern Hard Tune** | Instant pitch-snap modern electronic vocal. | Hard Autotune 100 %/96 %, Cleanup, Exciter, Dimension sheen, dotted Delay, ducking Reverb. |

## Modern mastering presets

| Preset | What it is for | What it sets |
|---|---|---|
| **Streaming -1 dBTP** | Modern streaming loudness target. | Multiband Stereo Control (120 Hz bass mono), AutoEQ Pink 28 %, Soft Clipper +2.2 dB, True Peak Limiter -1.0 dBTP. |
| **Club Master Impact** | Punchy club master with tight sub. | Sub-Fund 18 %, wide Club Stereo (140 Hz mono), Exciter 8.2 kHz (2x OS), Hard Clipper +3.8 dB, Punch Limiter -0.3 dBTP. |
| **Analog Silk Master** | Warm transformer & triode mastering polish. | Console Iron Xfmr, Triode bloom, gentle multiband width, Quintic Soft Clipper, True Peak Limiter -1.0 dBTP. |
| **AutoEQ Pink Balance** | Automatic tonal balance toward pink noise. | Master AutoEQ Pink 55 %, gentle Anti-Res mix balance, Stereo Control, True Peak Limiter -1.0 dBTP. |

## Modern drums, bass and bus presets

| Preset | What it is for | What it sets |
|---|---|---|
| **Tight Gated Kit** | Controlled, punchy drum kit with bleed cleanup. | Tight Gate -30 dB, Preamp 46 %, Transient Attack +0.44 / Sustain -0.26, Hard Clipper +3.2 dB. |
| **808 Sub & Clip** | Massive modern 808 punch with harmonic fold. | Sub-Fund 48 %, Wavefold 36 % (42 % mix), Arctan Clipper +5.5 dB, Punch Limiter. |
| **Overhead Silk & De-Harsh** | Smooth cymbals and wide drum overheads. | Anti-Res 3.8–16 kHz, silky Triode, Stereo Control (180 Hz mono low, wide highs). |
| **Parallel Drum Crush** | New-York-style smashed parallel drum bus. | Hot Preamp, Transistor punch, Hard Clipper +6 dB, Transient snap, 42 % global Mix. |
| **Sub Foundation 808** | Deep sub anchor with warm tube harmonics. | Sub-Fund 54 %, DI XFMR, Valve 34 %, Soft Clipper +2.8 dB. |
| **DI Bass Growl** | Gritty rock/pop DI bass with amp presence. | Passive DI, hot Preamp, Germanium Transistor, Cabinet 48 % + Sag. |
| **Clean Mix Pocket** | Tight low-end bass that sits under the kick. | Clean DI, Unmask 50–220 Hz, mono sub below 160 Hz, Transparent Limiter. |
| **Vocal Pocket Unmask** | Carve room for vocals on an instrumental bus. | Unmask 350–5200 Hz, gentle Anti-Res, Console Iron Xfmr. |
| **Console Sum Mojo** | Subtle multi-stage analog console summing glue. | Preamp 36 %, Console Xfmr, Triode bloom, gentle multiband width. |
| **Clean Boutique Shimmer** | Wide ambient clean guitar chain. | High-Z DI, Boutique Amp/Cab, Chorus 42 %, ping-pong Delay, Shimmer Hall Reverb. |
| **Glass & Fold Harmonics** | Bright modern harmonic exciters & fold grit. | Glass 52 % + Wavefold 30 % + Band-limited Exciter 6.4 kHz (2x OS). |

## Modern space, restoration, creative and template presets

| Preset | What it is for | What it sets |
|---|---|---|
| **Ducking Vocal Plate** | Lush plate reverb that ducks under dry vocals. | Reverb 38 % with 65 % Ducking, subtle ping-pong Delay, gentle Anti-Res. |
| **Ethereal Shimmer Hall** | Huge atmospheric tail for pads, synths and cinema. | Hall Reverb 62 %/92 %, ping-pong Delay, Spectral air tilt, wide Stereo Control. |
| **Dialog Rescue** | Clean up noisy, boxy or clicky speech recordings. | Expander Gate, full Cleanup (de-esser/de-harsh/de-box/de-click/anti-spike/de-noise), Anti-Res, LUFS Rider. |
| **De-Hum & De-Noise** | Remove 50 Hz mains hum and steady room hiss. | Adaptive De-Hum (50 Hz, 6 harmonics), adaptive De-Noise (-9.5 dB), gentle Gate, DC Block. |
| **Spectral Granular Drift** | Evolving ambient texture and shimmer cloud. | Spectral 62 %, Granular 58 %, Chorus 46 %, BBD ping-pong Delay, long Hall Reverb. |
| **Template: Vocal** | Vocal starting chain with neutral-ready stages. | Expander Gate, light Cleanup, RMS Rider -18 dB, gentle Anti-Res, Air Exciter, subtle ducking Reverb. |

## Per-module mini-presets

In addition to the 65 global factory presets, every single one of MiBoX's **48 modules** (45 core
containers + `EQ`, `COMP`, and `FILTER` inserts) carries local studio mini-presets — **209 presets
total** (`Source/GUI/ModuleMiniPresets.h`), verified programmatically against `ParameterTable.cpp`
ranges.

Click the **`PRESETS`** pill in any module's header to open the floating studio popover
(`Source/GUI/ModuleMiniPresetPopover.h`):

- **Group filter chips** on multi-category modules (`TAPE`, `COMP`, `EQ`, `REVERB`, `DELAY`).
- **Live audition:** click any row (or use `<` / `>`, `↑` / `↓`, or right-click the header pill) to
  audition immediately while the popover stays open.
- **Tag badge & recipe subtitle** on every row showing the sonic focus and key settings.
- **Single-step Undo:** applying a mini-preset cleanly resets that module's unspecified parameters
  to defaults inside one `Ctrl+Z` transaction so stale settings never bleed between presets.

## What a preset does not carry

A preset is a setting, so it carries settings only:

- **BYPASS, DELTA, POLARITY and the transport** are listening states, not part of a sound, so
  no preset moves them.
- **A neural model, an impulse response and a vinyl print** are files the user loads. Presets
  state the MIX for those stages - 0 % everywhere except Maximum, which is the ceiling demo -
  but never the file itself, so loading a preset leaves whatever is loaded in place.
- **The interface language and the panel's own click sounds** are not part of a sound either.

## Adding one

1. Write `Source/Presets/Factory/<name>.json` with a unique `name` and a value for every
   preset parameter - copy `default.json` and change what the preset is about.
2. Append the file to `FACTORY_PRESET_FILES` in `CMakeLists.txt`. Append, do not insert: the
   preset index is what selects the artwork tile, so an insertion renames the picture on every
   row below it.
3. Regenerate the artwork and its catalog with `python Assets/generate_asset_pack.py`, then
   update the width, columns and `tile_order` in `Assets/manifest.json` and the width in
   `Source/GUI/PanelAssetSlots.h`.
4. Run `python tests/presets/check_presets.py`. It checks the file against the shipping
   parameter table, holds Minimum to the transparent table, holds Maximum to the ceiling, and
   fails on a key no parameter answers to.
