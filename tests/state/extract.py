#!/usr/bin/env python3
"""Cuts the shipping parameter table and saved-state code into the harness's includes.

The harness checks the round trip a session actually makes: a state written by
getStateInformation() is read back by setStateInformation() into the same
parameters, and a state written by an OLDER build is migrated exactly once on the
way in. None of that can be measured against a copy of the code - a copy of the
parameter table would agree with a copy of the migration by construction - so
every line the harness runs is cut out of Source/ at build time:

    extracted_preamble.inc   the parameter table's own constants, the model name
                             lists from Source/ (the saturation ones now beside
                             SaturationCore in Source/DSP/, the vinyl one in
                             Source/DSP/VinylTypes.h), the saved-state format
                             helpers, and the group functions createParameterLayout()
                             is built from
    extracted_members.inc    createParameterLayout() itself, plus the four
                             processor functions the round trip runs through
    mark_preset_clean.inc    the badge bookkeeping setStateInformation() calls,
                             cut out of the class in the header
    expected_parameters.h    how many parameters the shipping table builds

Nothing here retypes a line of the plugin: the pieces are located by the text
that makes them unambiguous, and a piece that has been renamed or reshaped stops
the build with the piece named, rather than quietly measuring something else.

Usage:  python3 tests/state/extract.py <output-dir>
"""

from __future__ import annotations

import argparse
import pathlib
import re

REPO = pathlib.Path(__file__).resolve().parents[2]
PROCESSOR = REPO / "Source" / "PluginProcessor.cpp"
HEADER = REPO / "Source" / "PluginProcessor.h"

# The processor's own source is four files since PluginProcessor.cpp was split, and
# the pieces this harness runs are spread across all of them: the range constants and
# the parameter table moved to ParameterTable.cpp, the preset and A/B code that
# indexes the table to ProcessorPresets.cpp, and the saved-state marker with its
# migration to ProcessorStateFormat.h (a header because the state is written from
# two files now).
#
# They are read as ONE text rather than as four lookups, and that is the point: a
# cut still has to occur EXACTLY ONCE across all of them, so a piece that has been
# duplicated into a second file stops this harness rather than letting it measure
# whichever copy it found first. The marker above each file is what keeps a span
# from being cut across a boundary that no longer exists in any real file - and
# what names the file in the generated preamble, the way the failure report does.
PROCESSOR_SOURCES = [
    PROCESSOR,
    REPO / "Source" / "ParameterTable.cpp",
    REPO / "Source" / "ProcessorPresets.cpp",
    REPO / "Source" / "ProcessorStateFormat.h",
]

# Where a header piece is looked for. Most of what this harness cuts is still in
# PluginProcessor.h; the four non-tape saturation voice lists moved into
# Source/DSP/SaturationCore.h when their struct did, and the fifth - the vinyl
# list, which voices VinylStage rather than SaturationCore - moved into
# Source/DSP/VinylTypes.h when the engine's switch caches needed its count. So
# each piece is looked for in every file here and taken from the one that has
# it: a piece in NEITHER file, or in both, stops the build with the piece
# named, rather than measuring a list that has quietly stopped being the
# shipping one.
HEADER_SOURCES = [HEADER, REPO / "Source" / "DSP" / "SaturationCore.h",
                  REPO / "Source" / "DSP" / "VinylTypes.h"]

# The float constants the parameter table's ranges are built from. Each is one
# line at file scope in the processor's own anonymous namespace.
CONSTANT_ANCHORS = [
    "constexpr float minTrack =",
    "constexpr float maxTrack =",
    "constexpr float minInputDb =",
    "constexpr float maxInputDb =",
]

# The five model lists in the header: a count, an array sized by it, and the
# function that turns it into the juce::StringArray a choice parameter takes -
# the same list the panel's combo box reads, which is why they are cut rather
# than restated here.
NAME_LISTS = ["tapeStock", "valveType", "pentodeType", "triodeType", "transistorType",
              "transformerType", "digitalType", "vinylType"]

# The processor's own definitions the harness runs. Each is cut whole, from its
# signature through its closing brace.
MEMBER_FUNCTIONS = [
    "juce::AudioProcessorValueTreeState::ParameterLayout FirstAudioProcessor::createParameterLayout()",
    "void FirstAudioProcessor::copyToCompareSlot (int slot)",
    "void FirstAudioProcessor::updateCompareDirty()",
    "void FirstAudioProcessor::getStateInformation (juce::MemoryBlock& destData)",
    "void FirstAudioProcessor::setStateInformation (const void* data, int sizeInBytes)",
]

GROUP_SIGNATURE = re.compile(r"^    void (add[A-Za-z]+) \(ParamLayout& layout\)$", re.M)


def processor_text() -> str:
    """The processor's source as one text, each file under a marker naming it."""
    chunks = []

    for path in PROCESSOR_SOURCES:
        if not path.exists():
            raise SystemExit(f"extract.py: {path.relative_to(REPO)} is missing; the state "
                             f"harness cuts the processor's own code out of it.")
        chunks.append(f"// ---- {path.relative_to(REPO).as_posix()} ----\n" + path.read_text())

    return "\n".join(chunks)


def source_of(anchor: str) -> str:
    """Which of the processor's files contains `anchor`, for the preamble's labels.

    A piece in two files is a failure here rather than a first match: the labels
    say where the generated text came from, and one that names the wrong file is
    how a reader ends up looking for code that is not there.
    """
    found = [path.relative_to(REPO).as_posix()
             for path in PROCESSOR_SOURCES if anchor in path.read_text()]

    if len(found) != 1:
        raise SystemExit(f"extract.py: `{anchor}` is in {len(found)} of the processor's "
                         f"files ({', '.join(found)}); the preamble cannot name it.")

    return found[0]


def brace_end(text: str, start: int) -> int:
    """The index just past the brace that closes the block opened at or after
    `start`, skipping comments and string/char literals in one pass.

    The scan is a single pass over the real text rather than a filtered copy: a
    filtered copy has different offsets from the text it came from, and this
    function returns an index INTO that text.
    """
    depth = 0
    seen = False
    i = start
    n = len(text)

    while i < n:
        c = text[i]

        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            i = n if j < 0 else j + 1
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif c in "\"'":
            quote = c
            i += 1
            while i < n and text[i] != quote:
                i += 2 if text[i] == "\\" else 1
            i += 1
        else:
            if c == "{":
                depth += 1
                seen = True
            elif c == "}":
                depth -= 1
                if seen and depth == 0:
                    return i + 1
            i += 1

    raise SystemExit("extract.py: a block was opened but never closed")


def cut_block(text: str, anchor: str, trailing_semicolon: bool = False) -> str:
    """The anchor plus the block it opens, through the closing brace."""
    if text.count(anchor) != 1:
        raise SystemExit(f"extract.py: `{anchor}` appears {text.count(anchor)} times in the "
                         f"source; the state harness cannot tell them apart.")
    start = text.index(anchor)
    end = brace_end(text, start)
    piece = text[start:end]
    if trailing_semicolon and piece.rstrip().endswith("}"):
        piece = piece.rstrip() + ";"
    return piece


def cut_line(text: str, anchor: str) -> str:
    matches = [line for line in text.split("\n") if line.strip().startswith(anchor)]
    if len(matches) != 1:
        raise SystemExit(f"extract.py: `{anchor}` matches {len(matches)} lines in the source; "
                         f"the state harness cannot tell them apart.")
    return matches[0].strip()


def header_source(anchor: str) -> tuple[pathlib.Path, str]:
    """The header source that contains `anchor`, and its text.

    The count is a LINE count, the test cut_line applies below, rather than a
    count of occurrences - otherwise the two would disagree about what
    "exactly one" means and the same doubled piece would be reported twice, once
    per end.
    """
    def lines(text: str) -> int:
        return sum(1 for line in text.split("\n") if line.strip().startswith(anchor))

    found = [(path, path.read_text()) for path in HEADER_SOURCES if lines(path.read_text())]

    if len(found) != 1:
        searched = ", ".join(str(path.relative_to(REPO)) for path in HEADER_SOURCES)
        raise SystemExit(f"extract.py: `{anchor}` is in {len(found)} of the header sources "
                         f"({searched}); the state harness cannot tell them apart.")

    return found[0]


def cut_banner_block(text: str, title: str) -> int:
    """Where the banner comment that introduces a section begins.

    Both sections the harness cuts carry a note explaining WHY the code is shaped
    the way it is, and that note is part of what is being measured, so the cut
    starts at the rule above the title rather than at the title itself. The rule
    is found by walking back over the comment lines instead of by matching a
    fixed string, because one of the two banners is indented and the other is
    not.
    """
    title_at = text.index(title)
    line_start = text.rindex("\n", 0, title_at) + 1
    position = line_start

    while position > 0:
        previous_end = position - 1
        previous_start = text.rindex("\n", 0, previous_end) + 1
        line = text[previous_start:previous_end].strip()

        if line.startswith("//") and len(line) > 12 and set(line[2:].strip()) == {"="}:
            return previous_start

        if not line.startswith("//"):
            break

        position = previous_start

    return line_start


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("output_dir", nargs="?", default="extracted_state")
    args = parser.parse_args()

    destination = pathlib.Path(args.output_dir)
    destination.mkdir(parents=True, exist_ok=True)

    processor = processor_text()
    header = HEADER.read_text()

    # ------------------------------------------------------------------
    #  Everything that has to be at file scope before the harness's stand-in
    #  processor is declared.
    # ------------------------------------------------------------------
    preamble = ["// GENERATED FILE - do not edit. Cut verbatim out of Source/ by tests/state/extract.py.",
                "",
                "// The helper the model lists convert through, from the shipping header - the",
                "// lists below are cut out of Source/, so their bodies name the same helper the",
                "// plugin compiles rather than a copy of it.",
                "#include \"DSP/ModelTypeList.h\"",
                "",
                "// ---- the range constants the parameter table is built from "
                f"({source_of('constexpr float minTrack =')}) ----",
                "namespace",
                "{"]
    for anchor in CONSTANT_ANCHORS:
        preamble.append("    " + cut_line(processor, anchor))
    preamble.append("} // namespace")
    preamble.append("")

    for name in NAME_LISTS:
        # The count anchors the trio: the array is sized by it and the StringArray
        # conversion follows it, so all three are in the file the count is in.
        path, text = header_source(f"inline constexpr int {name}Count")
        preamble.append(f"// ---- the {name} model list ({path.relative_to(REPO)}) ----")
        preamble.append(cut_line(text, f"inline constexpr int {name}Count"))
        preamble.append(cut_block(text,
                                  f"inline constexpr std::array<const char*, {name}Count> {name}Names",
                                  trailing_semicolon=True))
        preamble.append(cut_block(text, f"inline juce::StringArray {name}NameList()"))
        preamble.append("")

    # The saved-state format: its property name, its version, the migration and
    # the capture helper. Cut from the banner above them so the note explaining
    # WHY the marker exists travels with the code that implements it.
    format_start = cut_banner_block(processor, "//  Saved-state format")
    helpers_end = brace_end(processor, processor.index("juce::ValueTree captureState", format_start))
    preamble.append("// ---- the saved-state format marker and its helpers "
                    f"({source_of('//  Saved-state format')}) ----")
    preamble.append(processor[format_start:helpers_end])
    preamble.append("")

    # The group functions the table is built from, with the banner that explains
    # the split, through the namespace's closing brace.
    groups_start = cut_banner_block(processor, "//  The parameter table, built in groups.")
    namespace_at = processor.index("namespace\n{\n", groups_start)
    groups_end = brace_end(processor, namespace_at)
    while processor[groups_end] != "\n":
        groups_end += 1          # keep the `// namespace` marker on the closing brace
    groups = processor[groups_start:groups_end]
    found = GROUP_SIGNATURE.findall(groups)
    if len(found) < 10:
        raise SystemExit(f"extract.py: found {len(found)} parameter group functions inside the "
                         f"table's namespace; the table is built by named groups.")
    preamble.append("// ---- the parameter table's group functions "
                    f"({source_of('//  The parameter table, built in groups.')}) ----")
    preamble.append(groups)
    preamble.append("")
    (destination / "extracted_preamble.inc").write_text("\n".join(preamble))
    print(f"wrote {destination / 'extracted_preamble.inc'} "
          f"({len(preamble)} lines, {len(found)} parameter groups)")

    # ------------------------------------------------------------------
    #  The functions themselves.
    # ------------------------------------------------------------------
    members = ["// GENERATED FILE - do not edit. Cut verbatim out of Source/ by tests/state/extract.py.", ""]
    for signature in MEMBER_FUNCTIONS:
        members.append(f"// ---- {signature.split(' ')[-1]} ----")
        members.append(cut_block(processor, signature))
        members.append("")
    (destination / "extracted_members.inc").write_text("\n".join(members))
    print(f"wrote {destination / 'extracted_members.inc'} ({len(members)} lines)")

    badge = cut_block(header, "    void markPresetClean (const juce::String& name)")
    (destination / "mark_preset_clean.inc").write_text(
        "// GENERATED FILE - do not edit. Cut verbatim out of Source/PluginProcessor.h by\n"
        "// tests/state/extract.py: the badge bookkeeping a session load performs.\n"
        + badge + "\n")
    print(f"wrote {destination / 'mark_preset_clean.inc'} ({len(badge.splitlines())} lines)")

    # The parameter count the table is expected to hold, counted the way the
    # preset checker counts ids - so a group the extractor no longer cuts cannot
    # quietly leave parameters out of the harness's table.
    parameters = len(re.findall(r"std::make_unique<juce::AudioParameter", processor))
    parameters_file = source_of("std::make_unique<juce::AudioParameter")
    (destination / "expected_parameters.h").write_text(
        "// GENERATED FILE - do not edit. See tests/state/extract.py.\n"
        "// How many parameters the shipping parameter table builds. Counted from the source\n"
        f"// ({parameters_file}, the file the table is in), so a group the extractor does not\n"
        "// cut is a failing check rather than a table that quietly holds fewer parameters\n"
        "// than the plugin has.\n"
        f"constexpr int expectedParameterCount = {parameters};\n")
    print(f"wrote {destination / 'expected_parameters.h'} (expectedParameterCount = {parameters})")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
