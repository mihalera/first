#!/usr/bin/env bash
#
# Builds and runs the pitch-stage harness.
#
#   tests/pitch/run.sh
#
# The harness has no JUCE, no host and no audio backend: it includes the shipping
# PitchTracker and RealtimePitchShifter from Source/DSP/ - the headers the plugin
# itself compiles, not a copy of their text - and drives
# them with generated signal - notes, notes with harmonics, notes buried in noise,
# silence, and tones through the shifter at several ratios. That makes it a
# couple of seconds of work on any machine with a C++17 compiler, fast enough to
# run on every pull request, and cheap enough to run under the sanitizers, which
# is where an out-of-range lag or a read past the delay line would otherwise only
# ever show up in someone's session.
#
# J37_SANITIZE=address,undefined builds the harness with those sanitizers and
# turns them loose on the whole run; see build-linux-debug in the workflow.
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-pitch-test)"

# The generated include names the stages as `#include "DSP/..."`, so the compiler
# needs Source/ on its include path - the same reason tests/dsp/run.sh puts it there.
# Source/ is part of the checkout, so this is the plugin's own header being
# compiled, not a copy of it.
SOURCE="$(j37_path source)"

mkdir -p "${BUILD}"

python3 "${HERE}/extract.py" "${BUILD}/extracted_pitch.inc"

"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "${HERE}" -I "${BUILD}" -I "${SOURCE}" \
    "${HERE}/pitch_test.cpp" -o "${BUILD}/pitch_test"

"${BUILD}/pitch_test"

# The same harness a second time with the corrector's OTHER engine, which is the
# pair of switches the plugin's own build has: -DJ37_CORRECTOR_USE_STRETCH=1 (the
# CMake option, OFF by default) and the library's include path. The binary above
# is the shape the plugin ships; this one is the shape the option selects. Both
# are run because the two make different promises, and both promises are asserted
# rather than described - the numbers behind the option's OFF default are printed
# by this run.
STRETCH="$(j37_path signalsmith-stretch)"
# The stretch ROOT header does #include "signalsmith-linear/stft.h", and a
# quoted include resolves against the includING file's directory first - which
# is the stretch checkout, not an include directory. signalsmith-linear is its
# own checkout beside it, so ThirdParty/ has to be on the include path for that
# name to resolve; the plugin's CMake does the same for the same reason.
LINEAR="$(j37_path thirdparty)"

if [ -f "${STRETCH}/signalsmith-stretch/signalsmith-stretch.h" ]; then
    echo
    echo "--- the same harness with the corrector's vocoder engine (J37_CORRECTOR_USE_STRETCH) ---"

    "${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
        "${sanitize_flags[@]}" -DJ37_CORRECTOR_USE_STRETCH=1 \
        -I "${HERE}" -I "${BUILD}" -I "${SOURCE}" -I "${STRETCH}" -I "${LINEAR}" \
        "${HERE}/pitch_test.cpp" -o "${BUILD}/pitch_test_stretch"

    "${BUILD}/pitch_test_stretch"
else
    echo
    echo "note: ThirdParty/signalsmith-stretch is not checked out - the vocoder shape of"
    echo "      the corrector was not compiled or measured by this run."
fi

# The Dywa comparison pass (point 1 of the five instructions): the same harness
# built a third time with -DJ37_HAS_DYWA=1 and dywapitchtrack.c compiled as its
# own C translation unit, so the YIN-vs-Dywa numbers testYinVsDywa() prints are
# measured on the identical signals the shipping detector is pinned on above.
# The library arrives through CPM (see j37_path dywapitchtrack in
# tests/lib/harness.sh); when the CPM cache is absent - a fresh checkout that
# has not configured yet - the pass is skipped with a note rather than failing
# a harness whose baseline passes do not need it.
DYWA=""
if DYWA="$(j37_path dywapitchtrack 2>/dev/null)" && [ -f "${DYWA}/dywapitchtrack.c" ]; then
    echo
    echo "--- YIN (shipping) vs DywaPitchTrack comparison (J37_HAS_DYWA) ---"

    "${CC}" -O2 -c "${DYWA}/dywapitchtrack.c" -o "${BUILD}/dywapitchtrack.o"

    "${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
        "${sanitize_flags[@]}" -DJ37_HAS_DYWA=1 \
        -I "${HERE}" -I "${BUILD}" -I "${SOURCE}" -I "${DYWA}" \
        "${HERE}/pitch_test.cpp" "${BUILD}/dywapitchtrack.o" -o "${BUILD}/pitch_test_dywa"

    "${BUILD}/pitch_test_dywa"
else
    echo
    echo "note: dywapitchtrack (CPM cache) is not present - the YIN-vs-Dywa"
    echo "      comparison was not compiled or measured by this run. Configure once"
    echo "      (cmake -S . -B build) to fetch it, then re-run this harness."
fi
