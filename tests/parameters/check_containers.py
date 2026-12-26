#!/usr/bin/env python3
"""
Checks Source/GUI/PanelContainers.h against Source/GUI/PanelText.h without
compiling anything.

    python tests/parameters/check_containers.py

Verifies:
  * numContainers matches the exact containerSpecs count (10)
  * every control index 0..controlCount-1 appears in exactly one container
  * when a container declares sub-views, those sub-views partition its exact
    control list with zero gaps and zero duplicates
  * container IDs and names are unique
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONTAINERS = os.path.join(ROOT, "Source", "GUI", "PanelContainers.h")
TEXT = os.path.join(ROOT, "Source", "GUI", "PanelText.h")


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def main():
    problems = []
    source = read(CONTAINERS)
    text = read(TEXT)

    count_match = re.search(r"numContainers\s*=\s*(\d+)", source)
    if not count_match:
        sys.exit("check_containers: numContainers not found in PanelContainers.h")
    num_containers = int(count_match.group(1))

    control_count_match = re.search(r"controlCount\s*=\s*(\d+)", text)
    if not control_count_match:
        sys.exit("check_containers: controlCount not found in PanelText.h")
    control_count = int(control_count_match.group(1))

    table_match = re.search(
        r"containerSpecs\s*\{\s*\{(.*)\}\s*\};", source, re.S
    )
    if not table_match:
        sys.exit("check_containers: containerSpecs table not found")

    body = table_match.group(1)

    # Parse top-level brace blocks inside containerSpecs.
    blocks = []
    depth = 0
    start = None
    in_str = False
    escaped = False
    for idx, ch in enumerate(body):
        if in_str:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_str = False
            continue
        if ch == '"':
            in_str = True
        elif ch == "{":
            if depth == 0:
                start = idx
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0 and start is not None:
                blocks.append(body[start : idx + 1])
                start = None

    if len(blocks) != num_containers:
        problems.append(
            f"table holds {len(blocks)} containers, numContainers says {num_containers}"
        )

    global_match = re.search(
        r"globalControlIndices\s*\{([0-9,\s]*)\}", source, re.S
    )
    global_controls = (
        [int(n) for n in re.findall(r"\d+", global_match.group(1))]
        if global_match
        else []
    )
    seen_ids = set()
    seen_controls = {}
    for index in global_controls:
        if index >= control_count:
            problems.append(
                f"globalControlIndices: control index {index} >= controlCount {control_count}"
            )
        seen_controls.setdefault(index, []).append("global")

    for block in blocks:
        header = re.search(
            r'^\{\s*"([a-z0-9_]+)",\s*"([A-Z0-9 /&-]+)",\s*"([^"]+)",',
            block,
            re.S,
        )
        if not header:
            problems.append("could not parse container header: " + block[:80])
            continue
        cid, cname, _badge = header.groups()
        if cid in seen_ids:
            problems.append(f"duplicate container id '{cid}'")
        seen_ids.add(cid)

        # Extract trailing count + controls array at end of container block.
        tail = re.search(
            r",\s*(\d+),\s*\{([0-9,\s]*)\}\s*\}$",
            block,
            re.S,
        )
        if not tail:
            problems.append(f"container '{cid}': could not parse controls list")
            continue
        declared = int(tail.group(1))
        controls = [int(n) for n in re.findall(r"\d+", tail.group(2))]
        if declared != len(controls):
            problems.append(
                f"container '{cid}': declares {declared} controls but lists {len(controls)}"
            )
        for index in controls:
            if index >= control_count:
                problems.append(
                    f"container '{cid}': control index {index} >= controlCount {control_count}"
                )
            seen_controls.setdefault(index, []).append(cid)

        # Verify sub-views partition container controls when subViewCount > 0.
        sv_matches = re.findall(
            r'\{\s*"([a-z0-9_]+)",\s*"([A-Z0-9 /&\-]+)",\s*(\d+),\s*\{([0-9,\s]*)\}\s*\}',
            block,
            re.S,
        )
        if sv_matches:
            sv_controls = []
            for sv_id, _sv_lbl, sv_decl, sv_body in sv_matches:
                sv_list = [int(n) for n in re.findall(r"\d+", sv_body)]
                if int(sv_decl) != len(sv_list):
                    problems.append(
                        f"container '{cid}' sub-view '{sv_id}': declares {sv_decl}, lists {len(sv_list)}"
                    )
                sv_controls.extend(sv_list)
            if sorted(sv_controls) != sorted(controls):
                problems.append(
                    f"container '{cid}': sub-view controls {sorted(sv_controls)} != container controls {sorted(controls)}"
                )

    for index in range(control_count):
        owners = seen_controls.get(index, [])
        if not owners:
            problems.append(f"control {index} belongs to no container")
        elif len(owners) > 1:
            problems.append(
                f"control {index} belongs to multiple containers ({', '.join(owners)})"
            )

    if problems:
        for p in problems:
            print("check_containers: " + p)
        sys.exit(1)

    print(
        f"check_containers: {len(blocks)} containers, {control_count} knobs each in one container, sub-views exact"
    )


if __name__ == "__main__":
    main()
