#!/usr/bin/env bash
#
# Builds and runs the 3D model format harness.
#
#   tests/scene_models/run.sh
#
# Source/GUI/SceneModelFormat.h is the only reader of a model file, and a model
# is geometry that reaches a shader: an index past the vertex list reads whatever
# follows the buffer, a NaN position becomes an undefined vertex, a count taken
# from a header asks for 4 GiB before anything is checked. None of that is
# visible in a screenshot, and none of it needs a GPU to measure - the format is
# bytes, the reader is arithmetic on them, and encodeSceneModel() is the other
# half of the same file, so the round trip is measured rather than described.
#
# Source/GUI/SceneModelSlots.h is compiled beside it: the triangle budget, the
# six storage names and the slot with no procedural fallback are the part of the
# plan that a table can drift away from without anything failing.
#
# No JUCE, no GPU, no host: the headers include nothing of the toolkit.
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-scene-model-test)"

mkdir -p "${BUILD}"

# J37_SANITIZE=address,undefined puts the harness under the same sanitizers the
# other harnesses take. A malformed file is exactly the input they exist for: a
# wrong length that is read anyway is an out-of-bounds read.
"${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" \
    "${sanitize_flags[@]}" \
    -I "$(j37_path source)" \
    "${HERE}/scene_model_test.cpp" \
    -o "${BUILD}/scene_model_test"

"${BUILD}/scene_model_test"

echo "scene_models checks passed"
