#!/bin/bash
# Runs every case: both builds, 44.1 and 48 kHz, Off/2x/4x/8x.
# Replaces the installed MiBoX.vst3 - back it up first and restore it after.
set -u
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${HERE}" || exit 1
mkdir -p out
INST="/c/Program Files/Common Files/VST3/MiBoX.vst3"
REAPER="/c/Program Files/REAPER (x64)/reaper.exe"
RES="$(cygpath -w "$PWD/reaper.ini")"

for BE in hiir juce; do
    if [ "$BE" = "hiir" ]; then
        #  The default chain: a plain build-tests tree now carries HIIR.
        SRC=../../build-tests/first_artefacts/Release/VST3/MiBoX.vst3
    else
        SRC=../../build-juce/first_artefacts/Release/VST3/MiBoX.vst3
    fi
    rm -rf "$INST"
    cp -r "$SRC" "$INST"
    echo "== $BE installed"

    for SR in 44100 48000; do
        for F in 0 1 2 3; do
            rm -f "out/render_${SR}_${F}.wav"
            taskkill //F //IM reaper.exe > /dev/null 2>&1
            MIBOX_SRATE=$SR MIBOX_FACTOR=$F MIBOX_OUTDIR="$(cygpath -w "$PWD/out")" \
                timeout 200 "$REAPER" -nosplash -cfgfile "$RES" "$(cygpath -w "$PWD/host_test.lua")" \
                > /dev/null 2>&1
            taskkill //F //IM reaper.exe > /dev/null 2>&1
            if [ -f "out/render_${SR}_${F}.wav" ]; then
                mv "out/render_${SR}_${F}.wav" "out/${BE}_${SR}_${F}.wav"
                echo "OK ${BE} ${SR} ${F}"
            else
                echo "MISSING ${BE} ${SR} ${F}"
            fi
        done
    done
done
echo "done"
