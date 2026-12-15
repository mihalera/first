#!/usr/bin/env bash
#
# Builds and runs the spectrum analyser harness - TWICE.
#
#   tests/spectrum/run.sh
#
# The harness has no JUCE, no audio backend and no host: it includes the shipping
# header from Source/DSP/ and drives it with generated signal, which makes it
# seconds of work on any machine with a C++17 compiler.
#
# It is built twice on purpose, and that is the point of the script rather than an
# accident of it:
#
#   1. WITH ThirdParty/pocketfft on the include path. The probe in
#      Source/DSP/OptionalLibraries.h then reports J37_HAS_POCKETFFT 1, the header
#      includes the real transform and the harness measures calibration, linearity,
#      scalloping, band order, the edges, the window boundary and silence on it.
#
#   2. WITHOUT it. J37_HAS_POCKETFFT 0, which compiles the other half of the
#      header - the half a build that pruned ThirdParty/ gets - and asserts what
#      that half promises: it compiles, prepare() leaves the stage unready, a
#      full-scale tone reads the floor, the band ladder is still published, and a
#      null or zero-length feed is ignored rather than dereferenced.
#
#   3. WITH the ArmPL branch. J37_HAS_ARMPL 1 and pocketfft also present, which
#      is the state an ARM build is in: the stage prefers ArmPL's transform and
#      keeps pocketfft as the fallback. ArmPL is a downloaded AArch64 library, so
#      no x86 machine and neither Linux x64 CI job has a copy; the stand-in under
#      tests/spectrum/fftw_stub is therefore a REAL unnormalised forward DFT with
#      FFTW3's signatures, not a mock, and the same assertions run against it.
#      That keeps the C++ half of the integration compiled and measured here; the
#      real library is linked by the linux-arm64 and windows-arm64 jobs, which
#      configure with -DJ37_ARMPL_REQUIRED=ON.
#
# The second pass exists because no other harness in this suite compiles the
# absent-library branch of a source header. tests/neural does the same thing for
# RTNeural by DEFINING J37_HAS_RTNEURAL and standing in for the library's API;
# pocketfft needs no stand-in, so the switch here is simply whether the directory
# is on the include path - which is also exactly what decides it in the plugin.
#
# J37_SANITIZE=address,undefined rides along with the debug build in the workflow,
# the same way the other harnesses do.
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-spectrum-test)"
SOURCE="$(j37_path source)"
POCKETFFT="$(j37_path pocketfft)"

mkdir -p "${BUILD}"

# The library build. ThirdParty/pocketfft is where the header is vendored, and
# cmake/J37Dependencies.cmake declares that same directory as the target's include
# directory, so this is the plugin's own include path rather than a second one.
if [ ! -f "${POCKETFFT}/pocketfft_hdronly.h" ]; then
    echo "tests/spectrum: ${POCKETFFT}/pocketfft_hdronly.h is missing." >&2
    echo "The library build of this harness cannot be built without it. The" >&2
    echo "absent-library pass below still runs with:" >&2
    echo "    tests/spectrum/run.sh" >&2
    exit 1
fi

echo "== with pocketfft (J37_HAS_POCKETFFT=1) =="
"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "${SOURCE}" -I "${POCKETFFT}" \
    "${HERE}/spectrum_test.cpp" -o "${BUILD}/spectrum_with_library"

"${BUILD}/spectrum_with_library"

echo
echo "== without pocketfft (J37_HAS_POCKETFFT=0) =="
"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "${SOURCE}" \
    "${HERE}/spectrum_test.cpp" -o "${BUILD}/spectrum_without_library"

"${BUILD}/spectrum_without_library"

echo
echo "== with the ArmPL branch (J37_HAS_ARMPL=1, stand-in FFTW) =="
"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "${SOURCE}" -I "${POCKETFFT}" -I "${HERE}/fftw_stub" \
    -DJ37_HAS_ARMPL=1 \
    "${HERE}/spectrum_test.cpp" -o "${BUILD}/spectrum_with_armpl"

"${BUILD}/spectrum_with_armpl"

# --- Point 4: melatonin_blur vs the juce::Path spectrum curve ---------------
# A fourth pass, deliberately separate from the three analyser builds above:
# melatonin_curve_test.cpp needs a real JUCE (juce_core + juce_graphics) and
# the melatonin_blur checkout, compiled the same way the plugin compiles them
# (JUCE modules are single translation units; the include path and the
# JUCE_MODULE_AVAILABLE_* defines mirror build/build.ninja). The plugin fetches
# melatonin_blur through CPM into build/deps/melatonin_blur (see
# cmake/J37Dependencies.cmake), so this pass runs only when a CMake configure
# has happened; without one it is skipped with a note, like the Dywa pass in
# tests/pitch/run.sh, and the three JUCE-free passes above still gate the run.
MELATONIN_DIR="${REPO}/build/deps/melatonin_blur"
JUCE_DIR="$(j37_path juce)"

if [ -f "${MELATONIN_DIR}/melatonin_blur.h" ] && [ -f "${JUCE_DIR}/juce_core/juce_core.cpp" ]; then
    echo
    echo "== melatonin_blur vs juce::Path curve (roadmap point 4) =="

    MEL_DEFINES=(
        -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        -DJUCE_MODULE_AVAILABLE_juce_core=1
        -DJUCE_MODULE_AVAILABLE_juce_data_structures=1
        -DJUCE_MODULE_AVAILABLE_juce_events=1
        -DJUCE_MODULE_AVAILABLE_juce_graphics=1
        -DJUCE_MODULE_AVAILABLE_juce_gui_basics=1
        -DJUCE_MODULE_AVAILABLE_melatonin_blur=1
    )
    # melatonin_blur's Direct2D path is what the plugin build selects on
    # Windows (MELATONIN_BLUR_USE_DIRECT2D=1 in build.ninja); keep the harness
    # on the same branch so the measured blur is the shipped blur.
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*) MEL_DEFINES+=(-DMELATONIN_BLUR_USE_DIRECT2D=1) ;;
    esac

    # Probe JUCE's own translation units first: on a headless Linux runner
    # juce_core wants curl headers and juce_graphics wants freetype, and
    # neither is installed there. A syntax-only probe is the honest gate:
    # when JUCE cannot compile on this machine, the comparison is skipped
    # with a note instead of failing the three JUCE-free passes above,
    # which are the ones this harness exists to gate.
    if ! "${CXX}" "${J37_CXX_STD}" -fsyntax-only \
        "${MEL_DEFINES[@]}" -I "${JUCE_DIR}" \
        "${JUCE_DIR}/juce_core/juce_core.cpp" >/dev/null 2>&1; then
        echo "note: juce_core does not compile on this machine (missing system"
        echo "      headers such as curl/freetype) - the melatonin curve"
        echo "      comparison was skipped, not failed."
    else
    # image-format codecs (zlib/libjpeg/libpng back juce_core/juce_graphics
    # themselves), so the harness links the same companion units the plugin
    # build compiles - without them the link fails on crc32/jpeg_* symbols.
    # The .c units are compiled as C (the plugin build treats them that way);
    # feeding them to clang++ would apply C++ rules and reject libjpeg.
    # is a flag of its own, JUCE_USE_WEBP=1 in juce_graphics.h, and turning it
    # on pulls in lunasvg (SVG decode) and HarfBuzz (text) - both are part of
    # juce_graphics.cpp itself via #include, so their undefined symbols need
    # the codec units below, the same set the plugin build compiles.
    MEL_OBJ="${BUILD}/melatonin_objs"
    mkdir -p "${MEL_OBJ}"
    MEL_C_OBJS=()
    for cunit in \
        "${JUCE_DIR}/juce_core/juce_core_zlib.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_Sheenbidi.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libjpg_1.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libjpg_2.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libjpg_3.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libpng.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dec.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_dec.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_dec_avx2.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_dec_sse41.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_enc.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_enc_avx2.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_dsp_enc_sse41.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_enc.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_sharpyuv.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_libwebp_utils.c" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_lunasvg.c"; do
        cobj="${MEL_OBJ}/$(basename "${cunit}" .c).o"
        "${CC}" -O2 "${MEL_DEFINES[@]}" -I "${JUCE_DIR}" -c "${cunit}" -o "${cobj}"
        MEL_C_OBJS+=("${cobj}")
    done

    # On Windows juce_graphics resolves GDI/DirectWrite/D2D symbols, so the
    # harness links the same system libraries the plugin build links.
    MEL_SYSTEM_LIBS=()
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*) MEL_SYSTEM_LIBS=(-lgdi32 -luser32 -lkernel32 -lole32 -luuid -ld2d1 -ldwrite -lshell32 -lcomdlg32) ;;
    esac

    "${CXX}" "${J37_CXX_STD}" -O2 \
        "${MEL_DEFINES[@]}" \
        -I "${JUCE_DIR}" \
        -I "${MELATONIN_DIR}/.." \
        -I "${SOURCE}" \
        "${JUCE_DIR}/juce_core/juce_core.cpp" \
        "${JUCE_DIR}/juce_core/juce_core_CompilationTime.cpp" \
        "${JUCE_DIR}/juce_events/juce_events.cpp" \
        "${JUCE_DIR}/juce_graphics/juce_graphics.cpp" \
        "${JUCE_DIR}/juce_graphics/juce_graphics_Harfbuzz.cpp" \
        "${MELATONIN_DIR}/melatonin_blur.cpp" \
        "${HERE}/melatonin_curve_test.cpp" \
        "${MEL_C_OBJS[@]}" \
        -o "${BUILD}/melatonin_curve_test" \
        "${J37_MATH_LIB[@]}" \
        "${MEL_SYSTEM_LIBS[@]}"

    "${BUILD}/melatonin_curve_test"
    fi
else
    echo
    echo "note: JUCE + build/deps/melatonin_blur are not present - the melatonin"
    echo "      curve comparison was not compiled or measured by this run."
    echo "      Configure once (cmake -S . -B build) to fetch them, then re-run."
fi
