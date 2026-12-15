#!/usr/bin/env bash
set -euo pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

build_and_run() {
    local name="$1"
    shift
    "$CXX" "${J37_CXX_STD}" "${J37_WARNINGS[@]}" -Werror \
        -I "$ROOT/tests/render_backend/juce_stub" \
        -I "$ROOT/Source" \
        "$ROOT/tests/render_backend/backend_choice_test.cpp" \
        "$@" -o "$TEMP_DIR/$name"
    "$TEMP_DIR/$name"
}

build_and_run auto
build_and_run opengl -DJ37_RENDER_BACKEND_OPENGL=1
build_and_run sokol -DJ37_RENDER_BACKEND_SOKOL=1 -DJ37_NATIVE_SOKOL=1
build_and_run d3d11 -DJ37_RENDER_BACKEND_D3D11=1 -DJ37_NATIVE_D3D11=1
build_and_run d3d12 -DJ37_RENDER_BACKEND_D3D12=1 -DJ37_NATIVE_D3D12=1
build_and_run vulkan -DJ37_RENDER_BACKEND_VULKAN=1 -DJ37_NATIVE_VULKAN=1
build_and_run bgfx -DJ37_RENDER_BACKEND_BGFX=1 -DJ37_NATIVE_BGFX=1

echo "backend choice tests passed (AUTO, OPENGL, SOKOL, D3D11, D3D12, VULKAN, BGFX)"
