#!/usr/bin/env python3
"""Write a `.j37mesh` model file from an OBJ.

The format and its limits live in `Source/GUI/SceneModelFormat.h`; this script is
the only other thing that writes it. It is authoring-only - neither CMake nor the
plugin imports it - and it needs nothing outside the standard library.

    python Assets/models/export_model.py part.obj Assets/models/model_reel_flange.j37mesh

What it takes from the OBJ:

  * `v` positions and `vn` normals, in the object's own coordinates. The exporter
    does NOT scale or recentre: the model's origin is its pivot (a reel spins
    about its own hub), so the mesh has to be authored about the origin already.
  * `f` faces, of any vertex count, triangulated as a fan.
  * Faces that name normals (`v//vn`, `v/vt/vn`). Faces without a normal are
    refused rather than given a guessed one: a wrong normal lights a face from
    the wrong side, and that is visible.

Normals are normalised here, because the scene's solid shader does not normalise
them again.

The header's limits are enforced before anything is written: 1 .. 65536 vertices,
3 .. 262143 indices in whole triangles, every index inside the vertex list, no
degenerate triangle, and bounds inside 64 scene units. A model that fails one is
reported with the same reason the plugin's reader would give, because both sides
of the format agree on what is legal and the harness checks that they do.
"""

from __future__ import annotations

import argparse
import math
import struct
import sys

MAGIC = b"J37M"
VERSION = 1
MAX_VERTICES = 65536
MAX_INDICES = 262143
MAX_EXTENT = 64.0

MATERIALS = {
    "solid": 0,
    "tapePack": 1,
    "ribbon": 2,
    "controlPanel": 3,
    "knob": 4,
    "key": 5,
    "glow": 6,
}

HEADER_BYTES = 44
VERTEX_BYTES = 24
INDEX_BYTES = 4


class ModelError(Exception):
    pass


def parse_obj(path):
    positions = []
    normals = []
    faces = []  # each face is a list of (position_index, normal_index), 0-based

    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for number, line in enumerate(handle, start=1):
            fields = line.split()

            if not fields or fields[0].startswith("#"):
                continue

            if fields[0] == "v":
                if len(fields) < 4:
                    raise ModelError(f"{path}:{number}: a vertex needs three coordinates")
                positions.append(tuple(float(value) for value in fields[1:4]))

            elif fields[0] == "vn":
                if len(fields) < 4:
                    raise ModelError(f"{path}:{number}: a normal needs three components")
                normals.append(tuple(float(value) for value in fields[1:4]))

            elif fields[0] == "f":
                if len(fields) < 4:
                    raise ModelError(f"{path}:{number}: a face needs three vertices")
                faces.append([_face_corner(field, path, number) for field in fields[1:]])

    if not positions:
        raise ModelError(f"{path}: no vertices")
    if not faces:
        raise ModelError(f"{path}: no faces")
    if not normals:
        raise ModelError(f"{path}: no normals; author vn, an unlit face is worse than none")

    return positions, normals, faces


def _face_corner(field, path, number):
    parts = field.split("/")

    try:
        position = int(parts[0])
        normal = int(parts[2]) if len(parts) > 2 and parts[2] else 0
    except ValueError as error:
        raise ModelError(f"{path}:{number}: '{field}' is not a face corner") from error

    if normal == 0:
        raise ModelError(f"{path}:{number}: '{field}' has no normal")

    return position, normal


def _resolve(index, count, path):
    # OBJ indices are one-based; negative ones count back from the end.
    resolved = index - 1 if index > 0 else count + index

    if not 0 <= resolved < count:
        raise ModelError(f"{path}: index {index} is outside the {count} entries")

    return resolved


def _normalise(vector, path):
    length = math.sqrt(sum(component * component for component in vector))

    if not math.isfinite(length) or length < 1.0e-9:
        raise ModelError(f"{path}: a normal has no direction")

    return tuple(component / length for component in vector)


def build_mesh(positions, normals, faces, path):
    vertices = []
    lookup = {}
    indices = []

    for face in faces:
        corners = []
        for position_index, normal_index in face:
            corner = (
                _resolve(position_index, len(positions), path),
                _resolve(normal_index, len(normals), path),
            )
            key = corner

            if key not in lookup:
                if len(vertices) >= MAX_VERTICES:
                    raise ModelError(f"{path}: more than {MAX_VERTICES} vertices")

                lookup[key] = len(vertices)
                position = positions[corner[0]]
                normal = _normalise(normals[corner[1]], path)
                vertices.append((position, normal))

            corners.append(lookup[key])

        for corner in range(1, len(corners) - 1):
            triangle = (corners[0], corners[corner], corners[corner + 1])

            if len(set(triangle)) != 3:
                raise ModelError(f"{path}: a triangle repeats a vertex")

            indices.extend(triangle)

    if len(indices) > MAX_INDICES:
        raise ModelError(f"{path}: more than {MAX_INDICES} indices ({len(indices) // 3} triangles)")

    for position, _ in vertices:
        for component in position:
            if not math.isfinite(component) or abs(component) > MAX_EXTENT:
                raise ModelError(f"{path}: a position reaches past {MAX_EXTENT} scene units")

    return vertices, indices


def write_model(path, vertices, indices, material):
    low = [min(vertex[0][axis] for vertex in vertices) for axis in range(3)]
    high = [max(vertex[0][axis] for vertex in vertices) for axis in range(3)]

    with open(path, "wb") as handle:
        handle.write(MAGIC)
        handle.write(struct.pack("<HHII", VERSION, material, len(vertices), len(indices)))
        handle.write(struct.pack("<3f", *low))
        handle.write(struct.pack("<3f", *high))
        handle.write(struct.pack("<I", 0))

        for position, normal in vertices:
            handle.write(struct.pack("<3f", *position))
            handle.write(struct.pack("<3f", *normal))

        for index in indices:
            handle.write(struct.pack("<I", index))

    return low, high


def main(argv):
    parser = argparse.ArgumentParser(description="Write a .j37mesh model from an OBJ.")
    parser.add_argument("obj", help="input OBJ with positions, normals and faces")
    parser.add_argument("out", help="output .j37mesh path")
    parser.add_argument("--material", default="solid", choices=sorted(MATERIALS),
                        help="the material the exporter meant (informational)")
    arguments = parser.parse_args(argv)

    try:
        positions, normals, faces = parse_obj(arguments.obj)
        vertices, indices = build_mesh(positions, normals, faces, arguments.obj)
        low, high = write_model(arguments.out, vertices, indices, MATERIALS[arguments.material])
    except ModelError as error:
        print(f"export_model: {error}", file=sys.stderr)
        return 1

    size = HEADER_BYTES + VERTEX_BYTES * len(vertices) + INDEX_BYTES * len(indices)
    span = [high[axis] - low[axis] for axis in range(3)]
    print(f"{arguments.out}: {len(vertices)} vertices, {len(indices) // 3} triangles, "
          f"{size} bytes, {span[0]:.3f} x {span[1]:.3f} x {span[2]:.3f} scene units")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
