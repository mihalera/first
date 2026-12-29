// The model format's whole contract, on the shipping header: a mesh written by
// encodeSceneModel() reads back identical, and every way a model can be wrong is
// refused with its own reason and leaves the caller's mesh empty - because a bad
// file must leave the procedural geometry in place, not a half-built part.

#include "../../Source/GUI/SceneModelFormat.h"
#include "../../Source/GUI/SceneModelSlots.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using namespace j37::render;

namespace {

SceneMesh makeQuad()
{
    SceneMesh mesh;
    mesh.vertices.resize(4);

    const float positions[4][3] = { { -0.1f, -0.1f, 0.0f },
                                    {  0.1f, -0.1f, 0.0f },
                                    {  0.1f,  0.1f, 0.0f },
                                    { -0.1f,  0.1f, 0.0f } };

    for (std::size_t i = 0; i < 4; ++i)
    {
        mesh.vertices[i].position = { positions[i][0], positions[i][1], positions[i][2], 0.0f };
        mesh.vertices[i].normal = { 0.0f, 0.0f, 1.0f };
    }

    mesh.indices = { 0, 1, 2, 0, 2, 3 };
    return mesh;
}

/** The bytes of a mesh, with one byte range overwritten - the way a corrupted or
    wrong-version file arrives. */
std::vector<std::uint8_t> patched(const SceneMesh& mesh, std::size_t offset,
                                  const std::vector<std::uint8_t>& replacement)
{
    auto bytes = encodeSceneModel(mesh);
    assert(bytes.size() > offset + replacement.size());

    for (std::size_t i = 0; i < replacement.size(); ++i)
        bytes[offset + i] = replacement[i];

    return bytes;
}

SceneModelError decode(const std::vector<std::uint8_t>& bytes, SceneMesh& mesh)
{
    return decodeSceneModel(bytes.data(), bytes.size(), mesh);
}

void expectRefusal(const std::vector<std::uint8_t>& bytes, SceneModelError expected,
                   const char* what)
{
    SceneMesh mesh = makeQuad(); // pre-filled, to prove a refusal clears it
    const auto error = decode(bytes, mesh);

    if (error != expected)
    {
        std::printf("FAIL %s: expected %s, got %s\n", what, describe(expected), describe(error));
        assert(false);
    }

    assert(mesh.vertices.empty());
    assert(mesh.indices.empty());
}

} // namespace

int main()
{
    //==========================================================================
    //  A model round-trips exactly
    //==========================================================================
    {
        const auto mesh = makeQuad();
        const auto bytes = encodeSceneModel(mesh, SceneMaterial::solid);
        assert(bytes.size() == sceneModelHeaderBytes + 4 * sceneModelVertexBytes
                                                 + 6 * sceneModelIndexBytes);

        SceneMesh decoded;
        SceneModelHeader header;
        assert(decodeSceneModel(bytes.data(), bytes.size(), decoded, &header)
               == SceneModelError::ok);

        assert(header.version == 1);
        assert(header.vertexCount == 4);
        assert(header.indexCount == 6);
        assert(header.boundsMin[0] == -0.1f && header.boundsMax[0] == 0.1f);
        assert(header.boundsMin[2] == 0.0f && header.boundsMax[2] == 0.0f);

        assert(decoded.vertices.size() == mesh.vertices.size());
        assert(decoded.indices == mesh.indices);

        for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                assert(decoded.vertices[i].position[static_cast<std::size_t>(axis)]
                       == mesh.vertices[i].position[static_cast<std::size_t>(axis)]);
                assert(decoded.vertices[i].normal[static_cast<std::size_t>(axis)]
                       == mesh.vertices[i].normal[static_cast<std::size_t>(axis)]);
            }

            // A part has no pack/ribbon payload.
            assert(decoded.vertices[i].position[3] == 0.0f);
        }

        // The material bit survives, because the exporter's intent is metadata
        // even though the draw list decides what a mesh is drawn as.
        header = {};
        assert(decodeSceneModel(bytes.data(), bytes.size(), decoded, &header)
               == SceneModelError::ok);
        assert(header.material == static_cast<std::uint16_t>(SceneMaterial::solid));
    }

    //==========================================================================
    //  Every malformed model is refused, by name, and leaves no mesh
    //==========================================================================
    {
        const auto mesh = makeQuad();

        SceneMesh empty;
        assert(decodeSceneModel(nullptr, 0, empty) == SceneModelError::tooSmall);
        assert(empty.vertices.empty());

        const std::vector<std::uint8_t> tiny { 'J', '3', '7' };
        expectRefusal(tiny, SceneModelError::tooSmall, "a three-byte file");

        // magic
        expectRefusal(patched(mesh, 0, { 'G', 'L', 'T', 'F' }),
                      SceneModelError::badMagic, "a glTF magic");

        // version
        expectRefusal(patched(mesh, 4, { 2, 0 }),
                      SceneModelError::unsupportedVersion, "version 2");

        // a vertex count above the budget: rejected before anything is reserved
        expectRefusal(patched(mesh, 8, { 0xff, 0xff, 0x01, 0x00 }),
                      SceneModelError::vertexCountOutOfRange, "70 000 vertices");

        // count of one (the header's own zero case is `emptyMesh`)
        expectRefusal(patched(mesh, 8, { 0, 0, 0, 0 }),
                      SceneModelError::emptyMesh, "zero vertices");

        // indices: fewer than a triangle, over the budget, and not a triangle list
        expectRefusal(patched(mesh, 12, { 2, 0, 0, 0 }),
                      SceneModelError::indexCountOutOfRange, "two indices");
        expectRefusal(patched(mesh, 12, { 0x01, 0x00, 0x04, 0x00 }),
                      SceneModelError::indexCountOutOfRange, "262 145 indices");
        expectRefusal(patched(mesh, 12, { 4, 0, 0, 0 }),
                      SceneModelError::indexCountNotTriangles, "four indices");

        // a length that does not match: short, and with trailing slack
        {
            auto bytes = encodeSceneModel(mesh);
            bytes.pop_back();
            expectRefusal(bytes, SceneModelError::wrongSize, "a truncated model");

            bytes = encodeSceneModel(mesh);
            bytes.push_back(0);
            expectRefusal(bytes, SceneModelError::wrongSize, "a model with a trailing byte");
        }

        // a NaN position, written where the vertex data begins
        {
            const auto nan = std::numeric_limits<float>::quiet_NaN();
            std::vector<std::uint8_t> bits(4, 0);
            std::uint32_t raw = 0;
            std::memcpy(&raw, &nan, sizeof(raw));
            bits[0] = static_cast<std::uint8_t>(raw & 0xffu);
            bits[1] = static_cast<std::uint8_t>((raw >> 8) & 0xffu);
            bits[2] = static_cast<std::uint8_t>((raw >> 16) & 0xffu);
            bits[3] = static_cast<std::uint8_t>((raw >> 24) & 0xffu);

            expectRefusal(patched(mesh, sceneModelHeaderBytes, bits),
                          SceneModelError::nonFiniteValue, "a NaN position");

            // the normal of the last vertex
            const auto lastNormal = sceneModelHeaderBytes
                                  + 3 * sceneModelVertexBytes + 12;
            expectRefusal(patched(mesh, lastNormal, bits),
                          SceneModelError::nonFiniteValue, "a NaN normal");
        }

        // bounds in the wrong units: a metre-scale part reaching past 64 units,
        // and a pair that is the wrong way round
        {
            std::vector<std::uint8_t> big(4, 0);
            const float thousand = 1000.0f;
            std::memcpy(big.data(), &thousand, 4);
            expectRefusal(patched(mesh, 16, big),
                          SceneModelError::boundsOutOfRange, "1000-unit bounds");

            const float smaller = -5.0f;
            std::memcpy(big.data(), &smaller, 4);
            expectRefusal(patched(mesh, 28, big),
                          SceneModelError::boundsOutOfRange, "max below min");
        }

        // an index past the four vertices
        {
            const auto firstIndex = sceneModelHeaderBytes + 4 * sceneModelVertexBytes;
            expectRefusal(patched(mesh, firstIndex, { 4, 0, 0, 0 }),
                          SceneModelError::indexPastVertex, "index 4 of 4");

            expectRefusal(patched(mesh, firstIndex, { 0xff, 0xff, 0xff, 0xff }),
                          SceneModelError::indexPastVertex, "index 4294967295");
        }

        // a triangle that names one vertex twice
        {
            const auto firstIndex = sceneModelHeaderBytes + 4 * sceneModelVertexBytes;
            expectRefusal(patched(mesh, firstIndex + 4, { 0, 0, 0, 0 }),
                          SceneModelError::degenerateTriangle, "indices 0, 0, 2");
        }
    }

    //==========================================================================
    //  The writer refuses what the reader would refuse
    //==========================================================================
    {
        auto mesh = makeQuad();

        mesh.indices = { 0, 1, 2, 0, 2 };            // five is not a triangle list
        assert(encodeSceneModel(mesh).empty());

        mesh = makeQuad();
        mesh.indices.back() = 4;                      // past the four vertices
        assert(encodeSceneModel(mesh).empty());

        mesh = makeQuad();
        mesh.vertices[2].position[1] = std::numeric_limits<float>::infinity();
        assert(encodeSceneModel(mesh).empty());

        mesh = makeQuad();
        mesh.vertices[0].normal[0] = std::numeric_limits<float>::quiet_NaN();
        assert(encodeSceneModel(mesh).empty());

        mesh = makeQuad();
        mesh.vertices[0].position[0] = 65.0f;         // past the extent budget
        assert(encodeSceneModel(mesh).empty());

        SceneMesh nothing;
        assert(encodeSceneModel(nothing).empty());
    }

    //==========================================================================
    //  The budget and the slot table agree with the plan
    //==========================================================================
    {
        assert(sceneModelMaxVertices >= 1);
        assert(sceneModelMaxIndices % 3 == 0);

        // 65 536 vertices and 87 381 triangles are 2.50 MiB decoded - the ceiling
        // a model can cost, and why the slots below spend a fraction of it.
        const auto ceiling = sceneModelHeaderBytes
                           + sceneModelVertexBytes * sceneModelMaxVertices
                           + sceneModelIndexBytes * sceneModelMaxIndices;
        assert(ceiling == 44u + 24u * 65536u + 4u * 262143u);
        assert(ceiling == 2621480u);

        assert(scene::modelTriangleBudget() == 25900);
        assert(scene::modelSlots.size() == 14);

        for (std::size_t i = 0; i < scene::modelSlots.size(); ++i)
        {
            const auto& slot = scene::modelSlots[i];
            assert(slot.symbol != nullptr && slot.purpose != nullptr && slot.fallback != nullptr);
            assert(slot.triangleBudget > 0);

            // `model_` prefixed, because the symbol is the BinaryData name.
            assert(std::string(slot.symbol).rfind("model_", 0) == 0);

            for (std::size_t j = i + 1; j < scene::modelSlots.size(); ++j)
                assert(std::string(slot.symbol) != scene::modelSlots[j].symbol);
        }

        // All six slots now name a procedural fallback so no slot can leave a
        // hole in the deck when its model asset is absent or refused.
        int planned = 0;
        for (const auto& slot : scene::modelSlots)
            if (std::string(slot.fallback).rfind("planned", 0) == 0)
                ++planned;

        assert(planned == 0);
        assert(std::string(scene::modelSlots[3].symbol) == "model_guide_roller");
    }

    //==========================================================================
    //  Shipped `.j37mesh` assets decode cleanly and obey their slot budgets
    //==========================================================================
    {
        for (const auto& slot : scene::modelSlots)
        {
            const auto path = std::string("Assets/models/") + slot.symbol + ".j37mesh";
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (! f.is_open())
                continue;

            const auto size = f.tellg();
            std::vector<std::uint8_t> bytes;
            if (size > 0)
            {
                bytes.resize(static_cast<std::size_t>(size));
                f.seekg(0, std::ios::beg);
                f.read(reinterpret_cast<char*>(bytes.data()), size);
                bytes.resize(static_cast<std::size_t>(f.gcount()));
            }

            SceneMesh decoded;
            SceneModelHeader header;
            assert(decodeSceneModel(bytes.data(), bytes.size(), decoded, &header)
                   == SceneModelError::ok);
            const auto triangles = header.indexCount / 3u;
            assert(triangles >= 1 && triangles <= slot.triangleBudget);
        }
    }

    std::printf("scene_model checks passed\n");
    return 0;
}
