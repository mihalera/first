#!/usr/bin/env bash
#
# Builds and runs the Mix Box ParametricEq, ChainModel, and UiFormFactor harness.
#
#   tests/eq/run.sh
#
# Compiles the shipping headers directly with zero mocks:
#   * Source/DSP/ParametricEq.h
#   * Source/Graph/ChainModel.h
#   * Source/GUI/FormFactor.h
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-eq-graph-test)"

mkdir -p "${BUILD}"

"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "$(j37_path source)" \
    "${HERE}/eq_graph_test.cpp" -o "${BUILD}/eq_graph_test"

"${BUILD}/eq_graph_test"
