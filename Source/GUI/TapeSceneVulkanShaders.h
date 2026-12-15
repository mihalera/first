#pragma once
#include <stddef.h>
#include <cstring>

namespace j37::render::vulkan
{

/**
 * Vulkan scene shaders - GLSL 450 source plus the SPIR-V embed plumbing the
 * Vulkan renderer consumes.
 *
 * The GLSL source lives in tests/shaders/VulkanSceneShaders/vert.glsl and
 * frag.glsl. That source is the contract; SPIR-V is derived data produced by
 * VulkanShaderGen.cmake / glslangValidator at build time and embedded here
 * through the same shape as TapeSceneMetalShaders.h.
 *
 * When no validator is available, VulkanShaderGen.cmake currently emits
 * placeholder headers (empty array, *_spirv_words = 0). That is the expected
 * abstract-correctness state for the plumbing itself; a real SPIR-V embed needs
 * the .spv input the CMake block already describes.
 *
 * The Vulkan adapter consumes these uniforms exactly as Metal does, field by
 * field (see SceneUniforms.h). The material selector is packed into the w
 * component of `parameters`, matching Metal.
 */

// Vulkan scene shaders live under tests/shaders/VulkanSceneShaders/ because the
// GLSL source is one of the things tests/shaders/check_shaders.py can inspect.
// The embed header is written by the build and included from there; this header
// is the umbrella the Vulkan adapter includes once the build plumbing exists.
//
// Until the build plumbing is wired, this is the contract document for the Vulkan
// scene shaders: the uniform layout, the material selector packing, and the
// sources the SPIR-V is derived from.
//
// GLSL source anchors (the contract the SPIR-V is derived from):
//  - vertex: tests/shaders/VulkanSceneShaders/vert.glsl
//  - fragment: tests/shaders/VulkanSceneShaders/frag.glsl
//
// Reference shader for the same scene: Source/GUI/TapeSceneMetalShaders.h
// (commit e382d6ea).
//
// Build plumbing that derives the SPIR-V: cmake/VulkanShaderGen.cmake,
// cmake/VulkanExtractGlsl.py, cmake/VulkanEmbedSpv.py, and a local
// glslangValidator.

// Uniform block the GLSL shaders and the Vulkan adapter agree on.
// This layout is the GLSL 450 spelling of the Metal `MetalUniforms` block; the
// Vulkan adapter uploads it field-for-field from SceneFrame + SceneDraw, same as
// Metal does from SceneFrame::viewProjection / frame.draws[i].
struct VulkanSceneUniforms
{
    float viewProjection[16];
    float model[16];
    float normalMatrix[12]; // std140 mat3: three vec3 columns, stride 16 bytes, pad slots 3/7/11
    float baseColour[4];
    float highlightColour[4];
    float parameters[4];   // xyz = per-material parameters[0..2]; w = material selector
    float globals[4];      // x = timeSeconds, y = drive, z = glow, w = textureWeights[2]
    float lightDirection[4]; // xyz = light dir, w = textureWeights[1]
};

// Vertex input layout the Vulkan adapter uses for SceneVertex.
// Matches the Metal vertex layout (float4 position, float3 normal), interleaved,
// same offset/stride discipline as TapeSceneMetalShaders.h + NativeRenderer_Metal.mm.
struct VulkanSceneVertex
{
    float position[4];
    float normal[3];
};

inline constexpr std::size_t kVulkanSceneUniformsBytes = 256; // 0..255: see offsets below
static_assert (sizeof (VulkanSceneUniforms) == kVulkanSceneUniformsBytes,
               "std140 uniform block size drifted");

/** Packs one draw into the std140 block the GLSL reads.
    Byte offsets: viewProjection 0, model 64, normalMatrix 128 (mat3 columns
    at 128/144/160, stride 16), baseColour 176, highlightColour 192,
    parameters 208, globals 224, lightDirection 240. Matrices arrive
    column-major (GLM order in SceneFrame/SceneDraw) and GLSL mat4 is
    column-major too, so they copy straight across; only the mat3 column
    stride differs from the source mat4 (4 floats per column). */
inline VulkanSceneUniforms packVulkanSceneUniforms (const float viewProjection[16],
                                                    const float model[16],
                                                    const float normalMatrix16[16],
                                                    const float baseColour[4],
                                                    const float highlightColour[3],
                                                    const float parametersIn[3],
                                                    float material,
                                                    const float textureWeights[3],
                                                    const float globalsIn[3],  // time, drive, glow
                                                    const float lightDirection[3]) noexcept
{
    VulkanSceneUniforms u {};
    std::memcpy (u.viewProjection, viewProjection, sizeof (u.viewProjection));
    std::memcpy (u.model, model, sizeof (u.model));
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r)
            u.normalMatrix[c * 4 + r] = normalMatrix16[c * 4 + r];
    std::memcpy (u.baseColour, baseColour, sizeof (u.baseColour));
    u.highlightColour[0] = highlightColour[0];
    u.highlightColour[1] = highlightColour[1];
    u.highlightColour[2] = highlightColour[2];
    u.highlightColour[3] = 1.0f;
    u.parameters[0] = parametersIn[0];
    u.parameters[1] = parametersIn[1];
    u.parameters[2] = parametersIn[2];
    u.parameters[3] = material;
    u.globals[0] = globalsIn[0];
    u.globals[1] = globalsIn[1];
    u.globals[2] = globalsIn[2];
    u.globals[3] = textureWeights[2];
    u.lightDirection[0] = lightDirection[0];
    u.lightDirection[1] = lightDirection[1];
    u.lightDirection[2] = lightDirection[2];
    u.lightDirection[3] = textureWeights[1];
    return u;
}

// SPIR-V definitions live in the build-generated J37VulkanSceneSpirv.h
// (cmake/VulkanShaderGen.cmake): j37_vulkan_vert_spirv[],
// j37_vulkan_frag_spirv[] and their *_words counts. The Vulkan adapter
// includes that header; nothing is declared extern here.


} // namespace j37::render::vulkan
