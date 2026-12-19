# AI contributor guide

## Project

MiBoX is a JUCE 9.0.5 audio effect plugin built with CMake and C++20. It ships VST3 and CLAP formats on desktop platforms and a Standalone app on Android. JUCE is a pinned git submodule; the remaining dependencies are vendored under `ThirdParty/`.

## Product direction

MiBoX is evolving into a modular audio studio for mixing, mastering, vocal processing, and creative effects. It takes functional inspiration from Ozone, Neutron, Nectar, and RC-20. Build independent DSP modules with a clean default chain, flexible routing, and clear controls. Tape coloration is optional. The DSP roadmap is in `docs/dsp-refresh-plan.md`.

MiBoX is in active development with no users relying on pre-release sessions. Agents may replace the tape-centered architecture, remove obsolete processing, and change parameter IDs, presets, and state formats when the task benefits. Do not retain legacy routes or migrations solely for compatibility. A released contract or an explicit user request can require compatibility.

Start with the narrowest useful reference:

- `docs/architecture.md` for ownership, threading, and source locations.
- `docs/signal-path.md` for audio-stage order and rate domains.
- `tests/README.md` for the harnesses, what they compile, and their limits.
- `README.md` for product behavior and build instructions.
- `docs/release-checklist.md` before any binary distribution.

Avoid reading the whole `README.md` or the very large processor/editor files. Run `graphify query` when the graph exists, or use a focused `rg` search and a small line range, to answer the question.

## Source map

- `Source/PluginProcessor.*`: processor lifecycle, host state, and shared declarations.
- `Source/ProcessorSignalPath.cpp`: the audio signal path.
- `Source/ParameterTable.cpp`: host-visible parameter IDs, ranges, defaults, and grouping.
- `Source/ProcessorPresets.*` and `Source/ProcessorStateFormat.h`: presets and state serialization.
- `Source/DSP/`: focused DSP stages and helpers.
- `Source/PluginEditor.*` and `Source/GUI/`: editor, layout, drawing, and renderer adapters.
- `CMakeLists.txt` and `cmake/`: the source of truth for targets, dependencies, and platform builds.
- `tests/`: direct-source harnesses and structural checks; see its README before choosing one. Use the `mibox-validation` skill (`.agents/skills/mibox-validation/SKILL.md`; `mibox-test-router` in `.claude/skills/`) to route a change to the narrowest useful check.

## Agent workflow

- Work autonomously on clear, low-risk, reversible steps. Ask before destructive, irreversible, credential-gated, or scope-changing actions.
- Verify before you claim completion; report evidence and any validation gap.
- Use subagents for independent bounded tasks when that improves speed or quality, at most 6 at once. Keep integration and final verification in the main agent. Every subagent prompt that explores code carries the graphify rule below.
- Load a skill's `SKILL.md` before following it. Project skills live in `.agents/skills/` and `.claude/skills/`; Codex subagent roles live in `.codex/agents/`.
- Installed workflow skills and orchestration tools may help with planning, delegation, or debugging, but this file remains the source of truth for MiBoX contracts and validation scope.
- Treat newer user instructions and tool output as the current source of truth over earlier assumptions.
- Keep changes reviewable. Split large architectural changes into verifiable steps. Prefer deleting or reusing code over adding new layers or dependencies.

## Decision priorities

Follow the user's current direction and the engineering contracts below. When choosing between valid designs, prioritize sound quality, independent modules, real-time safety and measured performance, flexible routing, clear controls, and verifiable behavior. Rework large components when the design requires it. Record material tradeoffs and measure audio changes with repeatable renders.

Tests should protect intended behavior. When replacing an obsolete design, update or remove tests that enforce the old design and add checks for the new contract. Keep useful numerical, real-time, state round-trip, and host integration coverage.

## Agent tools

- **Graphify** is configured for this repository (`.graphifyignore` excludes `JUCE/` and `ThirdParty/`). For codebase questions, run `graphify query` before the first `rg`, file search, or source read when the graph exists. Verify graph results against source. Documentation-only edits that do not require codebase exploration may skip the query.
- **Context7** for current external-library documentation when the pinned source in `JUCE/`, `ThirdParty/`, or the project docs do not answer the question. Verify behavior against the checked-in version before changing code.
- **Impeccable** only when a task changes visual design. Its automatic detector targets web UI source and does not validate JUCE C++ drawing code.
- **grill-me** when the user asks to pressure-test a design or plan. Keep ordinary implementation requests moving without turning them into interviews.

## Engineering contracts

- Keep the audio callback real-time safe: do not add heap allocation, blocking locks, file/network I/O, waits, or editor/UI calls to audio-thread code. Prepare state outside the callback and use the existing atomics/queues for cross-thread communication.
- Keep the editor from reaching into live DSP state. The editor reads published values and writes through the existing parameter/atomic pathways.
- Keep the current parameter table, DSP routing, presets, and state serialization consistent with each change. Test save/load round trips for the current format and host automation for the current parameter IDs. Update documentation alongside changed contracts.
- DSP headers should own one concern, include what they use, and remain directly testable where practical. Tests that cover a moved stage should include the shipping header rather than a copied implementation.
- Do not edit `JUCE/` or vendored `ThirdParty/` code for a MiBoX change unless the task is specifically about maintaining that dependency or patch.
- Treat `build/`, CMake output, generated project files, plugin bundles, and downloaded dependency caches as artifacts, not source.
- Keep release/license constraints in mind: a local build is not permission to distribute a binary. Follow `docs/release-checklist.md` first.

## Style and build

- Follow `.clang-format`: LLVM style, four spaces, 100-column limit. The project build uses C++20; some standalone test harnesses intentionally need only C++17.
- The documented Windows release build is:

  ```powershell
  cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_BUILD_TYPE=Release
  cmake --build build --config Release --parallel
  ```

- Build output is under `build/first_artefacts/Release/`. Do not add `COPY_PLUGIN_AFTER_BUILD=TRUE` unless local installation was requested.
- The developer-only CMake tests are off by default and fetched with `-DJ37_BUILD_TESTS=ON`. The many fast harnesses under `tests/` are run directly; they are not all CTest targets.
- On Windows, the shell harnesses require Bash (Git Bash or WSL) and a C++ compiler on `PATH`. Use Python checks directly with `python` or `py`.
- Run the smallest relevant check for a source change and report exactly what ran. Use `tests/README.md` to select it; do not imply a full build or suite passed if it was not run.
- The build is held to zero warnings from `Source/**` and `tests/**`: `tests/lib/check_compiler_warnings.py` scans every build log in CI and every harness run, and fails on one. Warnings from `JUCE/` and `ThirdParty/` are ignored.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

When the user types `/graphify`, use the installed graphify skill or instructions before doing anything else.

Rules:
- When `graphify-out/graph.json` exists, run `graphify query "<question>"` before your first search or source-file read for a codebase question. Include this rule in subagent prompts that explore code. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. Use focused searches and small source ranges to confirm findings or fill gaps.
- Documentation-only edits that do not require codebase exploration can skip the query. Also skip it when investigating stale or incorrect graph output or when the user requests it. Dirty graph files alone do not prevent using the graph.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
- A committed graphify-out/graph.json is rewritten whole on every build, so a large diff to it in a pull request is expected. Do not flag it as churn or suggest skipping the graph rebuild or its hooks.
