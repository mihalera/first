/*
  ==============================================================================
    SceneModelFormat - the file a 3D model arrives in, and the only reader of it.

    The deck's transport is built from arithmetic today: `TapeScene.cpp` turns a
    few dozen constants in `SceneLayout.h` into a reel, a tape pack, a ribbon and
    a head, and a shader lights them. That is enough for the shapes the scene has
    now, and it is not enough for a machine with a gate arm, a capstan and a
    knurled guide roller - hand-written triangle lists in C++ do not survive a
    form like that.

    So a model is a FILE, and this header is the whole contract with it. It is
    deliberately not glTF: the scene needs position and normal, one material per
    mesh, no textures, no animation, no scene graph, and every one of those is a
    parser and an allocation the render thread cannot afford. A six-float vertex
    and a uint32 index list is what `j37::render::SceneMesh` already is, so a
    model file is that structure's own layout with a header in front, and the
    reader is arithmetic rather than a library.

    What this header owns:
      * the byte layout of the file (see the table below),
      * the limits a model must fit (a budget, not a suggestion),
      * validation - magic, version, sizes, index range, degenerate triangles,
        non-finite values, absurd bounds - because a malformed model must be
        REFUSED and leave the procedural geometry in place, never crash a shader,
      * `encodeSceneModel()` for the exporter and the harness, so the writer and
        the reader are the same file rather than two descriptions of one format.

    The format, little-endian throughout:

        offset  size  field
        ------  ----  -----------------------------------------------------
             0     4  magic "J37M"
             4     2  version, 1
             6     2  material, a SceneMaterial value (informational: the draw
                      list picks the material, the file only remembers what the
                      exporter meant)
             8     4  vertexCount
            12     4  indexCount, a multiple of three
            16    12  boundsMin, three floats
            28    12  boundsMax, three floats
            40     4  reserved, zero
        ------  ----  -----------------------------------------------------
            44  24 * vertexCount   vertex: x, y, z, nx, ny, nz
        ------  ----  -----------------------------------------------------
        ...      4 * indexCount    index: uint32, ascending triangles

    Positions are in the scene's own units and frame - right-handed, +x right,
    +y up, +z toward the eye, the same numbers `SceneLayout.h` uses, where the
    supply reel's radius is 0.22 - with their ORIGIN at the part's pivot, so a
    reel's model spins about its own hub without a matrix. Normals are unit
    length in the same frame and are NOT renormalised by the scene's solid shader
    path, so an exporter that leaves them unnormalised leaves a flat face
    underlit.

    Nothing here touches JUCE, a GPU, a file or the audio thread. The bytes are
    parsed on the message thread when the editor builds its scene; the resulting
    SceneMesh joins the shared mesh array and is uploaded once.
  ==============================================================================
*/

#pragma once

#include "SceneFrame.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

namespace j37::render {

//==============================================================================
//  The budget
//
//  A model is a MESH, and a mesh crosses the bus as vertices and indices: 24
//  bytes and 4 bytes per unit. The largest legal model - 65 536 vertices and
//  87 381 triangles - costs 2.50 MiB decoded, and the
//  whole deck's six slots are budgeted at 6 500 triangles in total (see
//  SceneModelSlots.h), so these numbers are a hard ceiling for a mistake, not a
//  target to reach.
//==============================================================================
inline constexpr std::uint32_t sceneModelMaxVertices = 65536;
inline constexpr std::uint32_t sceneModelMaxIndices = 262143; // 87 381 triangles

/** No part of the deck is larger than about 1.1 scene units; a model whose
    bounds reach past this is a unit mix-up (metres, millimetres, pixels) rather
    than a part, and is refused instead of drawn at the wrong scale. */
inline constexpr float sceneModelMaxExtent = 64.0f;

inline constexpr std::size_t sceneModelHeaderBytes = 44;
inline constexpr std::size_t sceneModelVertexBytes = 24;
inline constexpr std::size_t sceneModelIndexBytes = 4;

/** The decoded header, for a caller that wants the exporter's own metadata. */
struct SceneModelHeader
{
    std::uint16_t version = 0;
    std::uint16_t material = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t indexCount = 0;
    std::array<float, 3> boundsMin { 0.0f, 0.0f, 0.0f };
    std::array<float, 3> boundsMax { 0.0f, 0.0f, 0.0f };
};

/** Why a model was refused. `describe()` turns one into the sentence an editor's
    diagnostics or a build script prints. */
enum class SceneModelError : std::uint8_t
{
    ok,
    tooSmall,
    badMagic,
    unsupportedVersion,
    emptyMesh,
    vertexCountOutOfRange,
    indexCountOutOfRange,
    indexCountNotTriangles,
    wrongSize,
    nonFiniteValue,
    boundsOutOfRange,
    indexPastVertex,
    degenerateTriangle
};

inline const char* describe (SceneModelError error) noexcept
{
    switch (error)
    {
        case SceneModelError::ok:                   return "ok";
        case SceneModelError::tooSmall:             return "shorter than the 44-byte header";
        case SceneModelError::badMagic:             return "not a J37M model";
        case SceneModelError::unsupportedVersion:   return "unsupported model version";
        case SceneModelError::emptyMesh:            return "a model with no vertices";
        case SceneModelError::vertexCountOutOfRange:return "vertex count outside 1 .. 65536";
        case SceneModelError::indexCountOutOfRange: return "index count outside 3 .. 262144";
        case SceneModelError::indexCountNotTriangles:return "index count is not a multiple of three";
        case SceneModelError::wrongSize:            return "length does not match the header's counts";
        case SceneModelError::nonFiniteValue:       return "a position, normal or bound is not finite";
        case SceneModelError::boundsOutOfRange:     return "bounds reach past 64 scene units";
        case SceneModelError::indexPastVertex:      return "an index names a vertex the model does not have";
        case SceneModelError::degenerateTriangle:   return "a triangle repeats a vertex";
    }

    return "unknown model error";
}

namespace detail
{
inline std::uint16_t readU16 (const std::uint8_t* bytes) noexcept
{
    return static_cast<std::uint16_t> (static_cast<std::uint16_t> (bytes[0])
                                       | static_cast<std::uint16_t> (bytes[1]) << 8);
}

inline std::uint32_t readU32 (const std::uint8_t* bytes) noexcept
{
    return static_cast<std::uint32_t> (bytes[0])
         | static_cast<std::uint32_t> (bytes[1]) << 8
         | static_cast<std::uint32_t> (bytes[2]) << 16
         | static_cast<std::uint32_t> (bytes[3]) << 24;
}

inline float readF32 (const std::uint8_t* bytes) noexcept
{
    const auto bits = readU32 (bytes);
    float value = 0.0f;
    std::memcpy (&value, &bits, sizeof (value));
    return value;
}

inline void writeU16 (std::uint8_t* bytes, std::uint16_t value) noexcept
{
    bytes[0] = static_cast<std::uint8_t> (value & 0xffu);
    bytes[1] = static_cast<std::uint8_t> ((value >> 8) & 0xffu);
}

inline void writeU32 (std::uint8_t* bytes, std::uint32_t value) noexcept
{
    bytes[0] = static_cast<std::uint8_t> (value & 0xffu);
    bytes[1] = static_cast<std::uint8_t> ((value >> 8) & 0xffu);
    bytes[2] = static_cast<std::uint8_t> ((value >> 16) & 0xffu);
    bytes[3] = static_cast<std::uint8_t> ((value >> 24) & 0xffu);
}

inline void writeF32 (std::uint8_t* bytes, float value) noexcept
{
    std::uint32_t bits = 0;
    std::memcpy (&bits, &value, sizeof (bits));
    writeU32 (bytes, bits);
}
} // namespace detail

//==============================================================================
namespace detail
{
/** The counts, the length they imply, and the budget they must fit: refused
    BEFORE anything is reserved, so a corrupt header cannot ask for 4 GiB. */
inline SceneModelError checkCounts (const SceneModelHeader& header, std::size_t size) noexcept
{
    if (header.version != 1)
        return SceneModelError::unsupportedVersion;

    if (header.vertexCount == 0)
        return SceneModelError::emptyMesh;

    if (header.vertexCount > sceneModelMaxVertices)
        return SceneModelError::vertexCountOutOfRange;

    if (header.indexCount < 3 || header.indexCount > sceneModelMaxIndices)
        return SceneModelError::indexCountOutOfRange;

    if (header.indexCount % 3 != 0)
        return SceneModelError::indexCountNotTriangles;

    const auto expected = sceneModelHeaderBytes
                        + sceneModelVertexBytes * static_cast<std::size_t> (header.vertexCount)
                        + sceneModelIndexBytes * static_cast<std::size_t> (header.indexCount);

    return size == expected ? SceneModelError::ok : SceneModelError::wrongSize;
}

/** The bounds: finite, the right way round, and inside the deck's own scale. A
    part authored in metres or millimetres is a unit mix-up, not a part, and a
    model drawn at the wrong scale is worse than no model. */
inline SceneModelError checkBounds (const SceneModelHeader& header) noexcept
{
    for (int axis = 0; axis < 3; ++axis)
    {
        const auto low = header.boundsMin[static_cast<std::size_t> (axis)];
        const auto high = header.boundsMax[static_cast<std::size_t> (axis)];

        if (! std::isfinite (low) || ! std::isfinite (high))
            return SceneModelError::nonFiniteValue;

        if (low > high
            || std::abs (low) > sceneModelMaxExtent
            || std::abs (high) > sceneModelMaxExtent)
            return SceneModelError::boundsOutOfRange;
    }

    return SceneModelError::ok;
}

/** The header, read field by field: magic, then the counts, then the bounds.

    Split out of decodeSceneModel() because each group of checks is a paragraph
    with its own reason, and a reader that reads top to bottom is the only way to
    see that the counts are refused before anything is reserved.
*/
inline SceneModelError validateHeader (const std::uint8_t* raw,
                                       std::size_t size,
                                       SceneModelHeader& header) noexcept
{
    if (size < sceneModelHeaderBytes)
        return SceneModelError::tooSmall;

    if (std::memcmp (raw, "J37M", 4) != 0)
        return SceneModelError::badMagic;

    header.version = readU16 (raw + 4);
    header.material = readU16 (raw + 6);
    header.vertexCount = readU32 (raw + 8);
    header.indexCount = readU32 (raw + 12);

    for (int axis = 0; axis < 3; ++axis)
    {
        header.boundsMin[static_cast<std::size_t> (axis)] = readF32 (raw + 16 + 4 * axis);
        header.boundsMax[static_cast<std::size_t> (axis)] = readF32 (raw + 28 + 4 * axis);
    }

    const auto countError = checkCounts (header, size);

    if (countError != SceneModelError::ok)
        return countError;

    return checkBounds (header);
}

/** Six floats per vertex into the mesh's own vertex layout. The fourth position
    component is the pack/ribbon payload and a part has neither, so it is zeroed
    rather than read from the file. */
inline SceneModelError readVertices (const std::uint8_t* cursor,
                                     std::uint32_t count,
                                     SceneMesh& mesh) noexcept
{
    mesh.vertices.resize (count);

    for (auto& vertex : mesh.vertices)
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            vertex.position[static_cast<std::size_t> (axis)] = readF32 (cursor + 4 * axis);
            vertex.normal[static_cast<std::size_t> (axis)] = readF32 (cursor + 12 + 4 * axis);
        }

        vertex.position[3] = 0.0f;

        for (const auto component : vertex.position)
            if (! std::isfinite (component))
                return SceneModelError::nonFiniteValue;

        for (const auto component : vertex.normal)
            if (! std::isfinite (component))
                return SceneModelError::nonFiniteValue;

        cursor += sceneModelVertexBytes;
    }

    return SceneModelError::ok;
}

/** The index list, with every entry checked against the vertices that exist. */
inline SceneModelError readIndices (const std::uint8_t* cursor,
                                    std::uint32_t count,
                                    SceneMesh& mesh) noexcept
{
    mesh.indices.resize (count);

    for (auto& index : mesh.indices)
    {
        index = readU32 (cursor);
        cursor += sceneModelIndexBytes;

        if (index >= mesh.vertices.size())
            return SceneModelError::indexPastVertex;
    }

    return SceneModelError::ok;
}

/** A triangle that names one vertex twice has no surface: the solid shader would
    light a degenerate face and the depth buffer would not agree with it. */
inline SceneModelError validateTriangles (const SceneMesh& mesh) noexcept
{
    for (std::size_t triangle = 0; triangle < mesh.indices.size(); triangle += 3)
    {
        const auto a = mesh.indices[triangle];
        const auto b = mesh.indices[triangle + 1];
        const auto c = mesh.indices[triangle + 2];

        if (a == b || b == c || a == c)
            return SceneModelError::degenerateTriangle;
    }

    return SceneModelError::ok;
}

/** The mesh's bounds, or nothing when a vertex the format cannot carry is in it:
    a non-finite position or normal, a position past the extent budget, an index
    past the vertex list. */
inline std::optional<std::array<std::array<float, 3>, 2>> meshBounds (const SceneMesh& mesh)
{
    std::array<std::array<float, 3>, 2> bounds {};

    for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
    {
        const auto& vertex = mesh.vertices[i];

        for (const auto component : vertex.normal)
            if (! std::isfinite (component))
                return std::nullopt;

        for (int axis = 0; axis < 3; ++axis)
        {
            const auto value = vertex.position[static_cast<std::size_t> (axis)];

            if (! std::isfinite (value) || std::abs (value) > sceneModelMaxExtent)
                return std::nullopt;

            const auto slot = static_cast<std::size_t> (axis);
            bounds[0][slot] = i == 0 ? value : std::min (bounds[0][slot], value);
            bounds[1][slot] = i == 0 ? value : std::max (bounds[1][slot], value);
        }
    }

    for (const auto index : mesh.indices)
        if (index >= mesh.vertices.size())
            return std::nullopt;

    return bounds;
}
} // namespace detail

//==============================================================================
/** Reads a model's bytes into a `SceneMesh`, or refuses it and leaves `mesh`
    empty.

    `mesh` is cleared first in every case: a refusal must not leave half a model
    behind for the scene to draw, which is the same rule the asset slots follow -
    missing or broken art leaves the procedural geometry, never a hole. The parse
    goes into a local mesh and is handed over only once every check has passed.

    Nothing here allocates beyond the mesh itself, and the two counts are checked
    against the budget BEFORE anything is reserved, so a corrupt header cannot
    ask for 4 GiB.
*/
inline SceneModelError decodeSceneModel (const void* bytes,
                                         std::size_t size,
                                         SceneMesh& mesh,
                                         SceneModelHeader* headerOut = nullptr) noexcept
{
    mesh = {};

    if (bytes == nullptr)
        return SceneModelError::tooSmall;

    const auto* raw = static_cast<const std::uint8_t*> (bytes);

    SceneModelHeader header;
    const auto headerError = detail::validateHeader (raw, size, header);

    if (headerError != SceneModelError::ok)
        return headerError;

    SceneMesh parsed;
    auto error = detail::readVertices (raw + sceneModelHeaderBytes, header.vertexCount, parsed);

    const auto indexCursor = raw + sceneModelHeaderBytes
                           + sceneModelVertexBytes * static_cast<std::size_t> (header.vertexCount);

    if (error == SceneModelError::ok)
        error = detail::readIndices (indexCursor, header.indexCount, parsed);

    if (error == SceneModelError::ok)
        error = detail::validateTriangles (parsed);

    if (error != SceneModelError::ok)
        return error;

    mesh = std::move (parsed);

    if (headerOut != nullptr)
        *headerOut = header;

    return SceneModelError::ok;
}

/** The writer half of the same format: what `Assets/models/export_model.py`
    produces and what the harness round-trips.

    A mesh the format refuses (an index past its own vertices, a NaN) is written
    as an empty vector rather than as bytes that would not read back, so the two
    halves cannot disagree about what is legal.
*/
inline std::vector<std::uint8_t> encodeSceneModel (const SceneMesh& mesh,
                                                   SceneMaterial material = SceneMaterial::solid)
{
    if (mesh.vertices.empty()
        || mesh.vertices.size() > sceneModelMaxVertices
        || mesh.indices.size() < 3
        || mesh.indices.size() > sceneModelMaxIndices
        || mesh.indices.size() % 3 != 0)
        return {};

    const auto bounds = detail::meshBounds (mesh);

    if (! bounds.has_value())
        return {};

    std::vector<std::uint8_t> bytes (sceneModelHeaderBytes
                                     + sceneModelVertexBytes * mesh.vertices.size()
                                     + sceneModelIndexBytes * mesh.indices.size(),
                                     0);

    auto* cursor = bytes.data();
    std::memcpy (cursor, "J37M", 4);
    detail::writeU16 (cursor + 4, 1);
    detail::writeU16 (cursor + 6, static_cast<std::uint16_t> (material));
    detail::writeU32 (cursor + 8, static_cast<std::uint32_t> (mesh.vertices.size()));
    detail::writeU32 (cursor + 12, static_cast<std::uint32_t> (mesh.indices.size()));

    for (int axis = 0; axis < 3; ++axis)
    {
        detail::writeF32 (cursor + 16 + 4 * axis, (*bounds)[0][static_cast<std::size_t> (axis)]);
        detail::writeF32 (cursor + 28 + 4 * axis, (*bounds)[1][static_cast<std::size_t> (axis)]);
    }

    detail::writeU32 (cursor + 40, 0);
    cursor += sceneModelHeaderBytes;

    for (const auto& vertex : mesh.vertices)
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            detail::writeF32 (cursor + 4 * axis, vertex.position[static_cast<std::size_t> (axis)]);
            detail::writeF32 (cursor + 12 + 4 * axis, vertex.normal[static_cast<std::size_t> (axis)]);
        }

        cursor += sceneModelVertexBytes;
    }

    for (const auto index : mesh.indices)
    {
        detail::writeU32 (cursor, index);
        cursor += sceneModelIndexBytes;
    }

    return bytes;
}

} // namespace j37::render
