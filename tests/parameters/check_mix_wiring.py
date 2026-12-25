#!/usr/bin/env python3
"""
Checks the modular saturation, amp/cab, neural, and pure-tape wiring.

    python3 tests/parameters/check_mix_wiring.py

Every saturation flavor (VALVE, PENTODE, TRIODE, TRANSISTOR, TRANSFORMER,
FOLD, GLASS, DIGITAL) is its own dedicated Mix Box module with DRIVE, BIAS,
and TONE knobs plus an outer core mix parameter, while 02 TAPE owns DRIVE +
BIAS as pure magnetic tape, AMP CAB owns amp/cab/IR, and NEURAL owns neural
drive/mix. This script verifies that PanelText.h, PanelContainers.h,
ParameterTable.cpp, PluginProcessor.cpp, ProcessorSignalPath.cpp, and
EditorSetup.cpp agree on every id, default, and stage wiring.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

TEXT = os.path.join(ROOT, "Source", "GUI", "PanelText.h")
CONTAINERS = os.path.join(ROOT, "Source", "GUI", "PanelContainers.h")
TABLE = os.path.join(ROOT, "Source", "ParameterTable.cpp")
PROCESSOR = os.path.join(ROOT, "Source", "PluginProcessor.cpp")
PATH = os.path.join(ROOT, "Source", "ProcessorSignalPath.cpp")
SETUP = os.path.join(ROOT, "Source", "GUI", "EditorSetup.cpp")
V4SHELL = os.path.join(ROOT, "Source", "GUI", "EditorV4Shell.cpp")

FLAVORS = [
    "valve", "pentode", "triode", "transistor",
    "transformer", "fold", "glass", "digital",
]

problems = []


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def fail(what):
    problems.append(what)


text = read(TEXT)
containers = read(CONTAINERS)
table = read(TABLE)
processor = read(PROCESSOR)
path = read(PATH)
setup = read(SETUP)
v4shell = read(V4SHELL)

# 1. PanelText controlSpecs matches controlCount with no duplicate ids.
specs_block = re.search(r"controlSpecs\s*\{(.*?)\n    \} \};", text, re.S)
if not specs_block:
    sys.exit("check_mix_wiring: controlSpecs not found in PanelText.h")

specs = re.findall(r'\{\s*"([a-z_0-9]+)",\s*"([^"]*)",\s*(-?[0-9.]+)', specs_block.group(1))
spec_index = {spec[0]: index for index, spec in enumerate(specs)}
if len(spec_index) != len(specs):
    fail("controlSpecs repeats an id")

control_count_match = re.search(r"controlCount\s*=\s*(\d+)", text)
if control_count_match and int(control_count_match.group(1)) != len(specs):
    fail("controlSpecs holds %d rows, controlCount says %s"
         % (len(specs), control_count_match.group(1)))

# 2. Every modular saturation flavor has drive/bias/tone registered + in PanelText + mix param.
expected_defaults = {"drive": 0.35, "bias": 0.50, "tone": 0.50}
for flavor in FLAVORS:
    for suffix, expected_default in expected_defaults.items():
        pid = f"sat_{flavor}_{suffix}"
        if pid not in spec_index:
            fail(f"PanelText.h is missing control {pid}")
        else:
            panel_default = float(specs[spec_index[pid]][2])
            if abs(panel_default - expected_default) > 1.0e-6:
                fail(f"{pid} defaults to {panel_default} in PanelText.h, expected {expected_default}")
        reg = re.search(
            r'ParameterID\s*\{\s*"%s"\s*,\s*\d+\s*\}.*?percentageRange\s*\(\s*[0-9.]+f\s*\)\s*,\s*([0-9.]+)f' % pid,
            table, re.S)
        if reg is None:
            fail(f"{pid} is not registered as a percentageRange AudioParameterFloat in ParameterTable.cpp")
        elif abs(float(reg.group(1)) - expected_default) > 1.0e-6:
            fail(f"{pid} defaults to {reg.group(1)} in ParameterTable.cpp, expected {expected_default}")

    mix_id = f"core_sat_{flavor}_mix"
    if f'"{mix_id}"' not in table:
        fail(f"{mix_id} is not registered in ParameterTable.cpp")
    if f'"{mix_id}"' not in processor:
        fail(f"{mix_id} is not cached in PluginProcessor.cpp")
    if f'"{mix_id}"' not in v4shell:
        fail(f"{mix_id} is not mapped in EditorV4Shell.cpp")
    if f'"sat_{flavor}"' not in containers:
        fail(f"PanelContainers.h is missing dedicated container sat_{flavor}")

# 3. Dedicated PREAMP, DI BOX, and merged AMP / NEURAL containers and parameters.
for extra_container in ("preamp", "di_box", "amp_cab"):
    if f'"{extra_container}"' not in containers:
        fail(f"PanelContainers.h is missing container {extra_container}")
for extra_mix in ("core_preamp_mix", "core_di_box_mix", "core_amp_cab_mix"):
    if f'"{extra_mix}"' not in table or f'"{extra_mix}"' not in processor or f'"{extra_mix}"' not in v4shell:
        fail(f"{extra_mix} is not wired across ParameterTable / PluginProcessor / EditorV4Shell")
if "rider_gain" not in spec_index:
    fail("PanelText.h is missing rider_gain")
if '"rider"' not in containers:
    fail("PanelContainers.h is missing container rider")
for rider_p in ("core_rider_mix", "rider_gain", "rider_target", "rider_speed", "rider_range", "rider_auto", "rider_mode"):
    if f'"{rider_p}"' not in table:
        fail(f"{rider_p} is not registered in ParameterTable.cpp")
    if f'"{rider_p}"' not in processor:
        fail(f"{rider_p} is not cached in PluginProcessor.cpp")
if '"core_rider_mix"' not in v4shell:
    fail("core_rider_mix is not mapped in EditorV4Shell.cpp")
if '"cleanup"' not in containers:
    fail("PanelContainers.h is missing container cleanup")
for cln_p in ("core_cleanup_mix", "fx_de_esser", "fx_de_harsh", "fx_de_box", "fx_mouth_declick", "fx_anti_spike"):
    if f'"{cln_p}"' not in table:
        fail(f"{cln_p} is not registered in ParameterTable.cpp")
    if f'"{cln_p}"' not in processor:
        fail(f"{cln_p} is not cached in PluginProcessor.cpp")
if '"core_cleanup_mix"' not in v4shell:
    fail("core_cleanup_mix is not mapped in EditorV4Shell.cpp")
if '"gate"' not in containers:
    fail("PanelContainers.h is missing container gate")
for gate_p in ("core_gate_mix", "gate_threshold", "gate_range", "gate_hysteresis", "gate_attack", "gate_hold", "gate_release", "gate_sc_hpf", "gate_sc_lpf", "gate_lookahead", "gate_mode", "gate_flip"):
    if f'"{gate_p}"' not in table:
        fail(f"{gate_p} is not registered in ParameterTable.cpp")
    if f'"{gate_p}"' not in processor:
        fail(f"{gate_p} is not cached in PluginProcessor.cpp")
if '"core_gate_mix"' not in v4shell:
    fail("core_gate_mix is not mapped in EditorV4Shell.cpp")
if '"limiter"' not in containers:
    fail("PanelContainers.h is missing container limiter")
for lim_p in ("core_limiter_mix", "limiter_gain", "limiter_ceiling", "limiter_release", "limiter_lookahead", "limiter_mode"):
    if f'"{lim_p}"' not in table:
        fail(f"{lim_p} is not registered in ParameterTable.cpp")
    if f'"{lim_p}"' not in processor:
        fail(f"{lim_p} is not cached in PluginProcessor.cpp")
if '"core_limiter_mix"' not in v4shell:
    fail("core_limiter_mix is not mapped in EditorV4Shell.cpp")
if '"clipper"' not in containers:
    fail("PanelContainers.h is missing container clipper")
for clip_p in ("core_clipper_mix", "clipper_drive", "clipper_ceiling", "clipper_knee", "clipper_out", "clipper_soft_mode", "clipper_curve"):
    if f'"{clip_p}"' not in table:
        fail(f"{clip_p} is not registered in ParameterTable.cpp")
    if f'"{clip_p}"' not in processor:
        fail(f"{clip_p} is not cached in PluginProcessor.cpp")
if '"core_clipper_mix"' not in v4shell:
    fail("core_clipper_mix is not mapped in EditorV4Shell.cpp")

# 4. Pure tape in ProcessorSignalPath and modular satStages loop.
if "saturation.setWeights (1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);" not in path:
    fail("ProcessorSignalPath.cpp must run 02 TAPE as pure magnetic tape")
if "stage.processSample (channel, voicedCore, sDrive, sBias, sTone, slotMix)" not in path:
    fail("ProcessorSignalPath.cpp must run dedicated satStages[i].processSample()")

# 5. Editor attaches every slider from controlSpecs.
if "controlIds.add(controlSpecs[i].id)" not in setup:
    fail("EditorSetup.cpp does not build controlIds from controlSpecs")
if not re.search(r"SliderAttachment>\(\s*audioProcessor\.parameters,\s*controlIds", setup):
    fail("EditorSetup.cpp does not attach sliders to controlIds")
if "setDoubleClickReturnValue(true, defaultValues[i])" not in setup:
    fail("EditorSetup.cpp does not set double-click reset from defaultValues")

# 6. All 15 split FX modules are wired across ParameterTable / PluginProcessor / EditorV4Shell / PanelContainers.
FX_MODULES = [
    "fx_chorus", "fx_flanger", "fx_phaser", "fx_tremolo", "fx_vibrato",
    "fx_rotary", "fx_wah", "fx_comb", "fx_formant", "fx_spectral",
    "fx_crusher", "fx_ring_mod", "fx_pitch", "fx_vocoder", "fx_granular",
]
for fx in FX_MODULES:
    mix_id = f"core_{fx}_mix"
    if f'"{fx}"' not in containers:
        fail(f"PanelContainers.h is missing FX module container {fx}")
    if f'"{mix_id}"' not in table:
        fail(f"{mix_id} is not registered in ParameterTable.cpp")
    if f'"{mix_id}"' not in processor:
        fail(f"{mix_id} is not cached in PluginProcessor.cpp")
    if f'"{mix_id}"' not in v4shell:
        fail(f"{mix_id} is not mapped in EditorV4Shell.cpp")

# 7. No legacy *_source, core_saturation_mix, retired IN/OUT EQ, retired FX/RACK, or split input/output/neural mix remain.
for legacy in ("tape_source", "valve_source", "pentode_source", "triode_source",
               "transistor_source", "fold_source", "glass_source",
               "transformer_source", "digital_source", "core_saturation_mix",
               "core_input_mix", "core_output_mix", "core_neural_mix",
               "in_low", "in_mid", "in_high", "out_low", "out_mid", "out_high",
               "fx_dynamic_eq", "fx_overdrive", "fx_fuzz", "fx_wavefolder",
               "core_rack_mix", "neural_drive"):
    if f'"{legacy}"' in table:
        fail(f"legacy parameter {legacy} still registered in ParameterTable.cpp")
    if f'"{legacy}"' in text:
        fail(f"legacy control {legacy} still listed in PanelText.h")

if problems:
    for p in problems:
        print(f"check_mix_wiring: {p}", file=sys.stderr)
    sys.exit(1)

print(f"check_mix_wiring: PASSED - {len(FLAVORS)} modular saturation flavors + preamp + di_box + amp_cab + {len(FX_MODULES)} FX modules + pure tape wired across DSP and UI")
