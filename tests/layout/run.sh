#!/usr/bin/env bash
# Compiles and runs the pure C++20 Mix Box V4 layout, form-factor, container,
# spectrum metric, and animation timing harness without JUCE.
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-layout-test)"
mkdir -p "${BUILD}"

j37_compile "${BUILD}/v4_layout_test" \
    -I"$(j37_path source)" \
    "${HERE}/v4_layout_test.cpp"

"${BUILD}/v4_layout_test"
