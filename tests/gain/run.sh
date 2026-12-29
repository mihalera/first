#!/usr/bin/env bash
#
# Builds and runs the per-module AUTO GAIN harness (Source/DSP/ModuleAutoGain.h).
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-gain-test)"

mkdir -p "${BUILD}"

"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "$(j37_path source)" \
    "${HERE}/gain_test.cpp" -o "${BUILD}/gain_test"

"${BUILD}/gain_test"
