#!/usr/bin/env bash
# Runtime smoke for the native scene adapters (DirectX 11/12, Vulkan, bgfx,
# Sokol, Metal). tests/render_backend compiles adapters with a stub JUCE and
# never calls drawScene; this builds a real JUCE program, opens a hidden
# window, and asks each compiled-in adapter to initialise, draw real
# TapeScene frames, resize, shut down.
#
#   tests/render_smoke/run.sh [d3d11|d3d12|vulkan|bgfx|sokol|metal|all]   (default: all)
#
# Exit 0 = every backend built on this machine drew. A backend that cannot be
# built here prints SKIP with the missing piece and is never counted as pass.
# One binary per backend: adapter bodies are selected by J37_NATIVE_* macros,
# exactly as CMakeLists.txt selects them for the plugin.
#
# Sokol needs its implementation TU (SokolGfxImpl.cpp) linked next to the
# adapter; Metal needs the .mm adapter compiled as Objective-C++.

# No -u: macOS runners ship bash 3.2, where expanding an empty array under
# set -u is an unbound-variable error, and several backend branches below
# legitimately pass empty flag lists.
set -o pipefail
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../lib/harness.sh"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$(j37_build j37-render-smoke)"
mkdir -p "${BUILD}"
WANT="${1:-all}"

header_present() {
    printf '#include <%s>\nint main() { return 0; }\n' "$1" \
        | "${CXX}" -fsyntax-only -Wno-cpp -x c++ - >/dev/null 2>&1
}

# Windows SDK import libraries (latest installed version that has d3d11.lib).
sdk_lib=""
for candidate in "/c/Program Files (x86)/Windows Kits/10/Lib"/*/um/x64; do
    [ -f "${candidate}/d3d11.lib" ] && sdk_lib="${candidate}"
done

# JUCE 9 splits each module into several numbered amalgamated sources.
# juce_core needs zlib (its own copy under juce_core/zip/zlib, compiled as
# juce_core_zlib.c by CMake's JUCE module libraries) and the Windows
# shell/COM import libraries.
JUCE_CPP=()
JUCE_C_SOURCES=("$(j37_path juce)/juce_core/juce_core_zlib.c")
for module in juce_core juce_events juce_data_structures juce_graphics juce_gui_basics juce_opengl juce_gui_extra; do
    # On macOS each module's entry TU is Objective-C++: juce_<module>.mm,
    # which #includes juce_<module>.cpp. Compiling that .cpp as plain C++
    # fails on its #import lines, so take the .mm that JUCE's own build
    # takes. The numbered splits stay .cpp on every platform.
    if [ "$(uname -s)" = "Darwin" ] && [ -f "$(j37_path juce)/${module}/${module}.mm" ]; then
        JUCE_CPP+=("$(j37_path juce)/${module}/${module}.mm")
    else
        JUCE_CPP+=("$(j37_path juce)/${module}/${module}.cpp")
    fi
    for src in "$(j37_path juce)/${module}/${module}_"*.cpp; do
        [ -f "${src}" ] && JUCE_CPP+=("${src}")
    done
done
# The amalgamated third-party C sources JUCE's module libraries compile:
# libpng/libjpeg/libwebp for juce_graphics. They are named *.c next to the
# module, so the *.cpp glob above misses them.
for src in "$(j37_path juce)"/juce_graphics/juce_graphics_*.c; do
    [ -f "${src}" ] && JUCE_C_SOURCES+=("${src}")
done

cat > "${BUILD}/JuceHeader.h" <<'EOF'
#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_opengl/juce_opengl.h>
#include <juce_data_structures/juce_data_structures.h>
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif
EOF

DEFINES=(
    -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    -DJUCE_DEBUG=0
    -DJUCE_DISPLAY_SPLASH_SCREEN=0
    -DJUCE_WEB_BROWSER=0
    -DJUCE_MODULE_AVAILABLE_juce_core=1
    -DJUCE_MODULE_AVAILABLE_juce_events=1
    -DJUCE_MODULE_AVAILABLE_juce_graphics=1
    -DJUCE_MODULE_AVAILABLE_juce_gui_basics=1
    -DJUCE_MODULE_AVAILABLE_juce_gui_extra=1
    -DJUCE_MODULE_AVAILABLE_juce_opengl=1
    -DJucePlugin_Name='"J37"'
    -DJucePlugin_IsSynth=0
    -DJucePlugin_WantsMidiInput=0
    -DJucePlugin_ProducesMidiOutput=0
    -DJucePlugin_IsMidiEffect=0
)

INCLUDES=(-I "${BUILD}" -I "$(j37_path source)" -I "$(j37_path juce)" -I "$(j37_path glm)")

# Vulkan SPIR-V, produced by the same embed script CMake uses.
glslang=""
for candidate in "$(command -v glslangValidator 2>/dev/null)" \
                 "${TMP:-/tmp}/j37vulkan/bin/glslang.exe" \
                 "${TEMP:-}/j37vulkan/bin/glslang.exe" \
                 "${VULKAN_SDK:-}/Bin/glslangValidator.exe" \
                 "${VULKAN_SDK:-}/Bin/glslangValidator"; do
    [ -n "${candidate}" ] && [ -f "${candidate}" ] && { glslang="${candidate}"; break; }
done
vk_spirv_dir=""
vk_inc=""
vk_lib_dir=""
if [ -n "${VULKAN_SDK:-}" ] && [ -f "${VULKAN_SDK}/Include/vulkan/vulkan.h" ]; then
    vk_inc="${VULKAN_SDK}/Include"
    [ -f "${VULKAN_SDK}/Lib/vulkan-1.lib" ] && vk_lib_dir="${VULKAN_SDK}/Lib"
fi
if [ -z "${vk_inc}" ]; then
    for tree in "/tmp/j37vulkan/include" "${TMP:-/tmp}/j37vulkan/include" "${TEMP:-}/j37vulkan/include"; do
        [ -n "${tree}" ] && [ -f "${tree}/vulkan/vulkan.h" ] && vk_inc="${tree}"
    done
fi
# A scratch stub import library works when the full SDK is absent but the
# loader DLL and LLVM dlltool are present: generate the .def from the DLL's
# own export table (its stderr line must not land in the .def file).
if [ -z "${vk_lib_dir}" ] && [ -n "${vk_inc}" ]; then
    for tree in "/tmp/j37vulkan/lib" "${TMP:-/tmp}/j37vulkan/lib" "${TEMP:-}/j37vulkan/lib"; do
        [ -f "${tree}/vulkan-1.lib" ] && vk_lib_dir="${tree}" && break
    done
    if [ -z "${vk_lib_dir}" ]; then
        stub_dir="${TMP:-/tmp}/j37vulkan/lib"
        mkdir -p "${stub_dir}"
        if python3 "${HERE}/vulkan_stub.py" "C:/Windows/System32/vulkan-1.dll" > "${stub_dir}/vulkan-1.def" 2>/dev/null \
           && sed -i 's/\r$//' "${stub_dir}/vulkan-1.def" \
           && "${LLVM_DLLTOOL:-llvm-dlltool}" -m i386:x86-64 -d "${stub_dir}/vulkan-1.def" -l "${stub_dir}/vulkan-1.lib" >/dev/null 2>&1; then
            vk_lib_dir="${stub_dir}"
        fi
    fi
fi
if [ -n "${glslang}" ]; then
    mkdir -p "${BUILD}/vulkan"
    if "${glslang}" -V -S vert -o "${BUILD}/vulkan/vert.spv" "${REPO}/tests/shaders/VulkanSceneShaders/vert.glsl" >/dev/null 2>&1 \
       && "${glslang}" -V -S frag -o "${BUILD}/vulkan/frag.spv" "${REPO}/tests/shaders/VulkanSceneShaders/frag.glsl" >/dev/null 2>&1 \
       && python3 "${REPO}/cmake/VulkanEmbedSpv.py" --input "${BUILD}/vulkan/vert.spv" \
              --header "${BUILD}/vulkan/J37VulkanSceneSpirv.h" --symbol j37_vulkan_vert_spirv >/dev/null 2>&1 \
       && python3 "${REPO}/cmake/VulkanEmbedSpv.py" --input "${BUILD}/vulkan/frag.spv" \
              --header "${BUILD}/vulkan/frag_spirv.h" --symbol j37_vulkan_frag_spirv >/dev/null 2>&1 \
       && cat "${BUILD}/vulkan/J37VulkanSceneSpirv.h" "${BUILD}/vulkan/frag_spirv.h" > "${BUILD}/vulkan/J37VulkanSceneSpirv.all.h" \
       && mv "${BUILD}/vulkan/J37VulkanSceneSpirv.all.h" "${BUILD}/vulkan/J37VulkanSceneSpirv.h"; then
        vk_spirv_dir="${BUILD}/vulkan"
    fi
fi

# bgfx tree: the plugin build fetches bgfx.cmake by CPM into build/_deps.
# This harness does not fetch it itself; it reuses a scratch CMake build
# (configure the plugin with -DJ37_RENDER_BACKEND=BGFX once) that already
# produced bgfx.lib/bx.lib/bimg.lib and generated/bgfx/TapeSceneBgfxCompiled.h
# via shaderc. Override the location with J37_BGFX_BUILD_DIR/J37_BGFX_SRC.
bgfx_build_dir="${J37_BGFX_BUILD_DIR:-}"
bgfx_src_dir="${J37_BGFX_SRC:-}"
if [ -z "${bgfx_build_dir}" ]; then
    for tree in "/tmp/j37-bgfx-build" "${TMP:-/tmp}/j37-bgfx-build" "${TEMP:-}/j37-bgfx-build"; do
        [ -f "${tree}/generated/bgfx/TapeSceneBgfxCompiled.h" ] && bgfx_build_dir="${tree}" && break
    done
fi
if [ -z "${bgfx_src_dir}" ]; then
    for tree in "/tmp/j37-bgfx-src" "${TMP:-/tmp}/j37-bgfx-src" "${TEMP:-}/j37-bgfx-src" "${REPO}/build/_deps"; do
        if [ -f "${tree}/bgfx/include/bgfx/bgfx.h" ]; then bgfx_src_dir="${tree}"; break; fi
        if [ -f "${tree}/include/bgfx/bgfx.h" ]; then bgfx_src_dir="${tree}/.."; break; fi
    done
fi
shaderc="$(command -v shaderc 2>/dev/null || true)"

run_backend() {
    # $1 id, $2 adapter file stem, $3 backend macro, $4 native macro
    local id="$1" stem="$2" backend_macro="$3" native_macro="$4"
    local adapter="${REPO}/Source/GUI/NativeRenderer_${stem}.cpp"
    local extra_includes=() extra_defs=() extra_libs=()

    case "${id}" in
        d3d11|d3d12)
            if ! header_present d3d11.h || ! header_present d3d12.h || [ -z "${sdk_lib}" ]; then
                echo "render-smoke ${id} SKIP no Windows SDK headers/import libraries on this machine"
                return 77
            fi
            extra_libs=(-L "${sdk_lib}" -ld3d11 -ldxgi -ld3dcompiler -ldxguid)
            [ "${id}" = "d3d12" ] && extra_libs+=(-ld3d12)
            ;;
        vulkan)
            if [ -z "${vk_inc}" ] || [ -z "${vk_spirv_dir}" ]; then
                echo "render-smoke vulkan SKIP no vulkan/vulkan.h or no glslangValidator (set VULKAN_SDK, or provide the scratch SDK)"
                return 77
            fi
            if [ -z "${vk_lib_dir}" ]; then
                echo "render-smoke vulkan SKIP headers exist but no vulkan-1.lib (VULKAN_SDK Lib/ missing; loader DLL alone cannot link)"
                return 77
            fi
            extra_includes=(-I "${vk_inc}" -I "${vk_spirv_dir}")
            extra_defs=(-DVK_USE_PLATFORM_WIN32_KHR=1)
            extra_libs=(-L "${vk_lib_dir}" -lvulkan-1)
            ;;
        sokol)
            if [ ! -f "${REPO}/Source/GUI/SokolGfxImpl.cpp" ] || [ ! -f "$(j37_path thirdparty)/sokol/sokol_gfx.h" ]; then
                echo "render-smoke sokol SKIP no sokol_gfx implementation or headers in this tree"
                return 77
            fi
            extra_includes=(-I "$(j37_path thirdparty)/sokol")
            ;;
        metal)
            if [ "$(uname -s)" != "Darwin" ]; then
                echo "render-smoke metal SKIP Metal requires macOS"
                return 77
            fi
            # JUCE_MAC comes from juce_TargetPlatform.h on Apple compilers;
            # defining it on the command line as well is at best noise.
            # Frameworks: Metal/QuartzCore/AppKit/Foundation for the adapter
            # and NSViewComponent, the rest for the JUCE GUI modules this
            # program links (Cocoa and friends for the *_mac.cpp code,
            # IOKit for juce_gui_extra's HID imports, OpenGL for juce_opengl).
            extra_libs=(-framework Metal -framework QuartzCore -framework AppKit -framework Foundation
                        -framework Cocoa -framework CoreAudio -framework CoreGraphics
                        -framework CoreText -framework IOKit -framework Security
                        -framework Carbon -framework OpenGL)
            ;;
        bgfx)
            if [ -z "${bgfx_build_dir}" ] || [ ! -f "${bgfx_build_dir}/generated/bgfx/TapeSceneBgfxCompiled.h" ] || [ -z "${bgfx_src_dir}" ] || [ ! -f "${bgfx_src_dir}/bgfx/include/bgfx/bgfx.h" ]; then
                echo "render-smoke bgfx SKIP no scratch bgfx build (configure once with -DJ37_RENDER_BACKEND=BGFX; set J37_BGFX_BUILD_DIR/J37_BGFX_SRC)"
                return 77
            fi
            local bgfx_lib_path bx_lib_path bimg_lib_path
            bgfx_lib_path="$(find "${bgfx_build_dir}/_deps" -name bgfx.lib -o -name libbgfx.a 2>/dev/null | head -1)"
            bx_lib_path="$(find "${bgfx_build_dir}/_deps" -name bx.lib -o -name libbx.a 2>/dev/null | head -1)"
            bimg_lib_path="$(find "${bgfx_build_dir}/_deps" -name bimg.lib -o -name libbimg.a 2>/dev/null | head -1)"
            if [ -z "${bgfx_lib_path}" ] || [ -z "${bx_lib_path}" ] || [ -z "${bimg_lib_path}" ]; then
                echo "render-smoke bgfx SKIP scratch build is missing a bgfx/bx/bimg library (build the bgfx target first)"
                return 77
            fi
            extra_includes=(-I "${bgfx_src_dir}/bgfx/include" -I "${bgfx_src_dir}/bx/include" -I "${bgfx_src_dir}/bimg/include" -I "${bgfx_build_dir}/generated/bgfx" -I "${bgfx_src_dir}/bgfx/3rdparty")
            # The bgfx library was compiled with these public config macros;
            # without the same values here, bx inline functions (mutexes) get a
            # different layout in this TU and crash on first bgfx call.
            extra_defs=(-DBGFX_CONFIG_DEBUG_ANNOTATION=0 -DBGFX_CONFIG_MULTITHREADED=1 -DBGFX_CONFIG_VIDEO=0 -DBX_CONFIG_DEBUG=0 -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS)
            extra_libs=("${bgfx_lib_path}" "${bx_lib_path}" "${bimg_lib_path}")
            if [ -n "${sdk_lib}" ]; then
                extra_libs+=(-L "${sdk_lib}" -ld3d11 -ldxgi -ld3dcompiler)
            fi
            ;;
    esac

    local exe="${BUILD}/smoke_${id}.exe"
    # The C sources must compile as C (the image codecs are C89/C99), so they
    # are built to objects first and linked with the C++ objects.
    local c_objects=()
    local c_index=0
    for c_src in "${JUCE_C_SOURCES[@]}"; do
        local c_obj="${BUILD}/c_${id}_${c_index}.obj"
        c_index=$((c_index + 1))
        c_objects+=("${c_obj}")
        if ! "${CC}" -O1 -Wno-cpp -Wno-unused-parameter \
            "${INCLUDES[@]}" "${extra_includes[@]}" "${DEFINES[@]}" \
            -D"${backend_macro}" -D"${native_macro}" "${extra_defs[@]}" \
            -c "${c_src}" -o "${c_obj}" > "${BUILD}/build_${id}_c${c_index}.log" 2>&1; then
            echo "render-smoke ${id} FAIL C source failed to compile (${c_src}):"
            tail -20 "${BUILD}/build_${id}_c${c_index}.log"
            return 1
        fi
    done
    local sys_libs=()
    case "$(uname -s 2>/dev/null)" in
        MINGW*|MSYS*|CYGWIN*)
            if [ -n "${sdk_lib}" ]; then
                sys_libs=(-L "${sdk_lib}" -lole32 -loleaut32 -lshlwapi -lshell32 -lws2_32 -lwinmm -limm32 -lversion -lhid -lsetupapi -lgdi32 -luser32 -lkernel32 -ladvapi32 -lcomdlg32 -lwininet)
            fi
            ;;
    esac
    local extra_sources=()
    case "${id}" in
        sokol) extra_sources=()
               adapter="${REPO}/Source/GUI/NativeRenderer_Sokol.cpp"
               extra_sources+=("${REPO}/Source/GUI/SokolGfxImpl.cpp") ;;
        metal) adapter=""
               extra_sources=("${REPO}/Source/GUI/NativeRenderer_Metal.mm") ;;
    esac

    echo "render-smoke ${id} building with ${native_macro}"
    # Metal is Objective-C++: compile the adapter separately with that mode,
    # so the rest of the program stays plain C++ (a global -x would make
    # every TU it precedes Objective-C++).
    local adapter_object=""
    if [ "${id}" = "metal" ]; then
        adapter_object="${BUILD}/metal_adapter.o"
        if ! "${CXX}" "${J37_CXX_STD}" -O1 -Wno-cpp -Wno-unused-parameter \
            -x objective-c++ \
            "${INCLUDES[@]}" "${extra_includes[@]}" \
            "${DEFINES[@]}" -D"${backend_macro}" -D"${native_macro}" "${extra_defs[@]}" \
            -c "${extra_sources[0]}" -o "${adapter_object}" > "${BUILD}/build_${id}.log" 2>&1; then
            echo "render-smoke metal FAIL the Metal adapter did not compile:"
            tail -40 "${BUILD}/build_${id}.log"
            return 1
        fi
        extra_sources=()
    fi
    local object_flags=()
    [ -n "${adapter_object}" ] && object_flags=("${adapter_object}")
    # An empty "${adapter}" reaches clang++ as an empty filename argument
    # ("error: no input files"), so the adapter is passed through an array
    # that is empty for Metal, whose object is already built above.
    local adapter_flags=()
    [ -n "${adapter}" ] && adapter_flags=("${adapter}")
    "${CXX}" "${J37_CXX_STD}" -O1 -Wno-cpp -Wno-unused-parameter \
        "${INCLUDES[@]}" "${extra_includes[@]}" \
        "${DEFINES[@]}" -D"${backend_macro}" -D"${native_macro}" "${extra_defs[@]}" \
        "${HERE}/smoke_main.cpp" \
        "${REPO}/Source/GUI/NativeRenderer.cpp" \
        "${adapter_flags[@]}" \
        "${extra_sources[@]}" \
        "${object_flags[@]}" \
        "${REPO}/Source/GUI/SceneFrame.cpp" \
        "${REPO}/Source/GUI/TapeScene.cpp" \
        "${REPO}/Source/GUI/TapeSceneFrame.cpp" \
        "${REPO}/Source/Diagnostics/DiagCore.cpp" \
        "${REPO}/Source/Diagnostics/Platform.cpp" \
        "${JUCE_CPP[@]}" \
        "${c_objects[@]}" \
        "${extra_libs[@]}" \
        "${sys_libs[@]}" \
        -o "${exe}" > "${BUILD}/build_${id}.log" 2>&1
    local build_status=$?
    if [ "${build_status}" -ne 0 ]; then
        echo "render-smoke ${id} FAIL build failed; compiler output:"
        # The error lines first: a tail of the log is all JUCE_DEBUG-redefine
        # noise on macOS and hides the actual failure.
        grep -E "error:|undefined symbol|ld: " "${BUILD}/build_${id}.log" | head -60
        tail -40 "${BUILD}/build_${id}.log"
        return 1
    fi

    echo "render-smoke ${id} running"
    "${exe}"
    local run_status=$?
    [ "${run_status}" -ne 0 ] && echo "render-smoke ${id} FAIL adapter failed at runtime (exit ${run_status})"
    return "${run_status}"
}

overall=0 built=0 skipped=0
one() {
    local st
    case "$1" in
        d3d11)  run_backend d3d11  D3D11  J37_RENDER_BACKEND_D3D11=1  J37_NATIVE_D3D11=1 ;;
        d3d12)  run_backend d3d12  D3D12  J37_RENDER_BACKEND_D3D12=1  J37_NATIVE_D3D12=1 ;;
        vulkan) run_backend vulkan Vulkan J37_RENDER_BACKEND_VULKAN=1 J37_NATIVE_VULKAN=1 ;;
        bgfx)   run_backend bgfx   Bgfx   J37_RENDER_BACKEND_BGFX=1   J37_NATIVE_BGFX=1 ;;
        sokol)  run_backend sokol  Sokol  J37_RENDER_BACKEND_SOKOL=1  J37_NATIVE_SOKOL=1 ;;
        metal)  run_backend metal  Metal  J37_RENDER_BACKEND_METAL=1  J37_NATIVE_METAL=1 ;;
        *) echo "render-smoke: unknown backend '$1' (want d3d11|d3d12|vulkan|bgfx|sokol|metal|all)" >&2; return 2 ;;
    esac
    st=$?
    case "${st}" in
        0)  built=$((built + 1)) ;;
        77) skipped=$((skipped + 1)); st=0 ;;
        *)  overall=1 ;;
    esac
    return "${st}"
}

if [ "${WANT}" = "all" ]; then
    for b in d3d11 d3d12 vulkan bgfx sokol metal; do one "${b}" || true; done
    echo "render-smoke: ${built} backend(s) drew, ${skipped} skipped for a missing SDK/tool"
else
    one "${WANT}" || true
    if [ "${skipped}" -gt 0 ]; then
        echo "render-smoke: ${WANT} was skipped; nothing was tested"
        exit 0
    fi
    exit "${overall}"
fi
exit "${overall}"
