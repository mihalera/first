// =============================================================================
//  Shared message-thread loader & cache for embedded `.j37mesh` 3D assets.
//
//  Reads from `BinaryData::getNamedResource("<symbol>_j37mesh", ...)` once per
//  symbol, validates via `j37::render::decodeSceneModel()`, and caches the
//  immutable `SceneMesh` for both the GPU (`TapeScene`) and CPU studio
//  rasterizer (`SceneSoftwareRenderer`) paths. Never called on audio threads.
// =============================================================================
#pragma once

#include "SceneModelFormat.h"

#include <BinaryData.h>
#include <juce_core/juce_core.h>

#include <memory>
#include <string>
#include <unordered_map>

namespace j37::render
{

inline std::shared_ptr<const SceneMesh> loadEmbeddedModel (const char* symbol)
{
    if (symbol == nullptr || *symbol == '\0')
        return {};

    static std::unordered_map<std::string, std::shared_ptr<const SceneMesh>> cache;
    const std::string key (symbol);
    if (const auto it = cache.find (key); it != cache.end())
        return it->second;

    const auto resourceName = key + "_j37mesh";
    int size = 0;
    const char* data = BinaryData::getNamedResource (resourceName.c_str(), size);
    if (data == nullptr || size <= 0)
    {
        cache.emplace (key, nullptr);
        return {};
    }

    auto decoded = std::make_shared<SceneMesh>();
    if (decodeSceneModel (data, static_cast<std::size_t> (size), *decoded) != SceneModelError::ok)
    {
        cache.emplace (key, nullptr);
        return {};
    }

    cache.emplace (key, decoded);
    return decoded;
}

} // namespace j37::render
