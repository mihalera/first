#!/usr/bin/env bash
# Shared preamble for every harness under tests/. SOURCE it; never run it.
#
#   source "${HERE}/../lib/harness.sh"
#
# Twenty-eight scripts used to derive the same five facts by hand: the repository
# root, the compiler, the sanitizer flags, the build directory, and where each
# dependency's headers are. The last one is the reason this file exists. When
# signalsmith-linear stopped being a directory inside the stretch checkout and
# became a sibling checkout of its own, that single fact had to be corrected in
# three harnesses in three different syntaxes - and one of the three failures was
# silent, because a comment had been placed inside a backslash-continued argument
# list. CMake already knew the answer; the harnesses kept their own copies.
#
# What this file deliberately does NOT do is decide which optional libraries a
# harness sees. Several harnesses compile the same source twice - once with
# dr_libs or xsimd on the include path and once without - to pin BOTH branches of
# a J37_HAS_* decision. A fixed include list would collapse that pair into one
# shape and quietly delete half of what the harness asserts, so includes are
# asked for by name, per binary: -I "$(j37_path dr_libs)".
#
# Keeping the invocation style is deliberate too: `bash tests/pitch/run.sh` still
# works, still needs no CMake configure, and still finishes in seconds.

J37_HARNESS_PREAMBLE=1

J37_TESTS="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
J37_REPO="$(cd "${J37_TESTS}/.." && pwd)"
J37_SOURCE="${J37_REPO}/Source"
J37_THIRDPARTY="${J37_REPO}/ThirdParty"

# The historical names still resolve, because the harnesses and their comments
# refer to them: REPO is the repository root, CXX/CC the compilers with the same
# defaults they always had.
REPO="${J37_REPO}"
CXX="${CXX:-g++}"
# CC is only used by the harnesses that compile C (the reverb tank's verb.c).
# `cc` is the Unix driver name and does not exist on a Windows/MSVC host, which
# made those harnesses die with "cc: command not found" there. So keep CC when
# the caller set a working one, otherwise take the C driver that matches CXX -
# the same compiler the rest of the harness already uses, so a host with only
# clang++ still gets a clang for its C file.
CC="${CC:-}"
if [ -z "${CC}" ] || ! command -v "${CC}" >/dev/null 2>&1; then
    case "${CXX}" in
        clang++*) CC="$(command -v clang || true)" ;;
        g++*)     CC="$(command -v gcc || true)" ;;
    esac
    if [ -z "${CC}" ]; then
        CC="$(command -v cc || command -v clang || command -v gcc || echo cc)"
    fi
fi

# J37_SANITIZE=address,undefined is what build-linux-debug passes; every harness
# that compiles a binary adds "${sanitize_flags[@]}" to the command line.
sanitize_flags=()
if [ -n "${J37_SANITIZE:-}" ]; then
    sanitize_flags=("-fsanitize=${J37_SANITIZE}" "-fno-sanitize-recover=all"
                    "-fno-omit-frame-pointer" "-g")
    echo "sanitizers: ${J37_SANITIZE}"
fi

# The standard and the warning set every harness compiles with. C++20 is what
# the plugin itself builds with (CMakeLists.txt), so a header that needs a C++20
# facility fails here, in seconds, rather than in the plugin build. A harness may
# override either: J37_CXX_STD=-std=c++17 ./tests/x/run.sh.
J37_CXX_STD="${J37_CXX_STD:--std=c++20}"
J37_WARNINGS=(-Wall -Wextra -Wno-unused-parameter)

# -lm is the Unix maths library. On a Windows host clang targets MSVC, where the
# flag resolves to a nonexistent m.lib and fails the link even though the maths
# functions are in the C runtime already. Ask the platform, not the compiler name.
J37_MATH_LIB=(-lm)
case "$(uname -s 2>/dev/null)" in
    MINGW*|MSYS*|CYGWIN*) J37_MATH_LIB=() ;;
esac

# j37_path <name> - the directory holding that dependency's headers, which is the
# one fact that used to be spelled out per harness. An unknown name is an error
# rather than an empty string, so a typo fails the harness instead of dropping an
# include path and testing something else.
j37_path() {
    case "${1:-}" in
        repo)                 printf '%s' "${J37_REPO}" ;;
        tests)                printf '%s' "${J37_TESTS}" ;;
        source)               printf '%s' "${J37_SOURCE}" ;;
        source/dsp)           printf '%s' "${J37_SOURCE}/DSP" ;;
        juce)                 printf '%s' "${J37_REPO}/JUCE/modules" ;;
        # The parent of every vendored checkout. A quoted include written as
        # "signalsmith-linear/stft.h" resolves against the INCLUDING file's
        # directory first, so this is what answers it now that linear is a
        # sibling checkout rather than a directory inside the stretch one.
        thirdparty)           printf '%s' "${J37_THIRDPARTY}" ;;
        farbot)               printf '%s' "${J37_THIRDPARTY}/farbot/include" ;;
        pocketfft)            printf '%s' "${J37_THIRDPARTY}/pocketfft" ;;
        glm)                  printf '%s' "${J37_THIRDPARTY}/glm" ;;
        nlohmann_json)        printf '%s' "${J37_THIRDPARTY}/nlohmann_json/single_include" ;;
        nlohmann_json/json)   printf '%s' "${J37_THIRDPARTY}/nlohmann_json/single_include/nlohmann" ;;
        nlohmann_json/embedded) printf '%s' "${J37_THIRDPARTY}/RTNeural/modules/json" ;;
        xsimd)                printf '%s' "${J37_THIRDPARTY}/xsimd/include" ;;
        rtneural)             printf '%s' "${J37_THIRDPARTY}/RTNeural" ;;
        dr_libs)              printf '%s' "${J37_THIRDPARTY}/dr_libs" ;;
        dattorro)             printf '%s' "${J37_THIRDPARTY}/dattorro-verb" ;;
        ebur128)              printf '%s' "${J37_THIRDPARTY}/libebur128" ;;
        eigen)                printf '%s' "${J37_THIRDPARTY}/eigen" ;;
        namcore)              printf '%s' "${J37_THIRDPARTY}/namcore" ;;
        signalsmith-stretch)  printf '%s' "${J37_THIRDPARTY}/signalsmith-stretch/include" ;;
        # CPM fetches dywapitchtrack into .cpm-cache (see cmake/J37Dependencies.cmake:
        # hzeller/pitch-hero, vendored dywapitchtrack.{h,c} unmodified, MIT). The
        # hash suffix is CPM's, so resolve the one checkout that holds the header
        # rather than naming a hash that a cache prune would invalidate.
        dywapitchtrack)       for d in "${J37_REPO}"/.cpm-cache/dywapitchtrack/*/; do [ -f "${d}dywapitchtrack.h" ] && { printf '%s' "${d%/}"; return 0; }; done; printf 'j37_path: dywapitchtrack not found under .cpm-cache\n' >&2; return 1 ;;
        # CPM fetches cycfi/q into .cpm-cache/q_dsp/<hash>; its public headers
        # live under q_lib/include. Resolve the checkout that actually holds
        # q/fx/envelope.hpp rather than naming a hash a prune would move.
        q_dsp)                for d in "${J37_REPO}"/.cpm-cache/q_dsp/*/q_lib/include/; do [ -f "${d}q/fx/envelope.hpp" ] && { printf '%s' "${d%/}"; return 0; }; done; printf 'j37_path: q_dsp not found under .cpm-cache\n' >&2; return 1 ;;
        # cycfi/infra is Q's support dependency (infra/support.hpp and friends).
        # Q is MIT; infra ships no licence file upstream, which is exactly why
        # Q is measured in a harness here and not linked into the plugin.
        cycfi_infra)          for d in "${J37_REPO}"/.cpm-cache/cycfi_infra/*/include/; do [ -d "${d}infra" ] && { printf '%s' "${d%/}"; return 0; }; done; printf 'j37_path: cycfi_infra not found under .cpm-cache\n' >&2; return 1 ;;
        *)
            printf 'j37_path: unknown dependency "%s"\n' "${1:-}" >&2
            return 1
            ;;
    esac
}

# j37_build <name> - a scratch directory for one harness, created on the spot.
j37_build() {
    local dir="${TMPDIR:-/tmp}/${1}"
    mkdir -p "${dir}"
    printf '%s' "${dir}"
}

# j37_compile <output> [compiler arguments...] - compile one harness binary
# through the shared warning-gate compiler and standard harness flags.
j37_compile() {
    local output="${1}"
    shift
    "${CXX}" "${J37_CXX_STD}" -O2 "${J37_WARNINGS[@]}" "${sanitize_flags[@]}" \
        "$@" -o "${output}"
}

# ==============================================================================
#  The warnings gate.
#
#  A build that warns is not a build that passed: every warning from Source/ or
#  tests/ is a caller to fix, and a zero only stays a zero if the run that broke
#  it fails. The compiler each harness invokes is wrapped here, so this one file
#  covers all twenty-nine harnesses - the CMake builds are gated in the workflows
#  with the same scanner, tests/lib/check_compiler_warnings.py.
#
#  J37_NO_WARNING_GATE=1 is for a run whose warnings are the point (the fuzz
#  harness compiling a mutated-by-design source, or a bisect).
# ==============================================================================
if [ -z "${J37_NO_WARNING_GATE:-}" ] && [ -z "${j37_warning_gate_log:-}" ]; then
    j37_python=""
    if command -v python3 >/dev/null 2>&1; then
        j37_python=python3
    elif command -v python >/dev/null 2>&1; then
        j37_python=python
    fi

    j37_warning_gate_log=""
    if [ -n "${j37_python}" ]; then
        j37_warning_gate_log="$(mktemp "${TMPDIR:-/tmp}/j37-harness-warnings.XXXXXXXX")"
        j37_warning_gate_bin="$(mktemp -d "${TMPDIR:-/tmp}/j37-harness-cc.XXXXXXXX")"

        # j37_wrap_compiler <compiler> <wrapper name> - a pass-through that keeps
        # what the compiler said. stderr is collected rather than streamed, so
        # the compiler's exit status stays the wrapper's own: a harness that
        # checks that status must keep seeing it.
        j37_wrap_compiler() {
            local real="${1}" wrapper="${j37_warning_gate_bin}/${2}"
            {
                printf '#!/usr/bin/env bash
'
                #  Only stderr is kept: that is where a compiler writes warnings,
                #  and the probes that pipe a translation unit through -E keep
                #  their stdout untouched instead of filling the log with it.
                printf 'err="$(mktemp "${TMPDIR:-/tmp}/j37-compiler-err.XXXXXXXX")"
'
                printf '"%s" "$@" 2> "$err"
' "${real}"
                printf 'status=$?
'
                printf 'cat "$err" >&2
'
                printf 'cat "$err" >> "%s"
' "${j37_warning_gate_log}"
                printf 'rm -f "$err"
'
                printf 'exit $status
'
            } > "${wrapper}"
            chmod +x "${wrapper}"
            printf '%s' "${wrapper}"
        }

        CXX="$(j37_wrap_compiler "${CXX}" c++)"
        CC="$(j37_wrap_compiler "${CC}" cc)"

        # The gate runs on the way out, after the harness has printed its own
        # verdict, and it can only turn a pass into a failure.
        j37_warning_gate_exit() {
            local status=$?
            #  Unconditional: a silent compiler is the common case, and the gate
            #  says so in one line rather than staying invisible until it fires.
            "${j37_python}" "${J37_TESTS}/lib/check_compiler_warnings.py" "${j37_warning_gate_log}" || status=1
            rm -f "${j37_warning_gate_log}"
            rm -rf "${j37_warning_gate_bin}"
            exit "${status}"
        }
        trap j37_warning_gate_exit EXIT
    fi
fi
