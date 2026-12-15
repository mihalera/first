#pragma once
#include <cstddef>
namespace j37::render::directx {
// One uniform block shared by the vertex and fragment stages. Matrices are
// stored column-major in SceneFrame/SceneDraw; HLSL cbuffer matrices are
// row-major by default, so the adapters transpose on upload (see
// packSceneUniforms in each adapter) and the shader multiplies in the usual
// DirectX order: clip = mul(mul(worldPos, model), mul(viewProjection,...)) is
// avoided by transposing each matrix on the CPU, which makes the shader read
// exactly like the Metal one: viewProjection * model * position.
struct SceneUniforms {
    float viewProjection[16];
    float model[16];
    float normalMatrix[16];
    float baseColour[4];
    float highlightColour[4];
    float parameters[4];      // xyz per-material, w = material selector
    float textureWeights[4];
    float globals[4];         // x time, y drive, z glow, w flutter(frame)
    float lightDirection[4];
};
static_assert(sizeof(SceneUniforms) == (16+16+16+4+4+4+4+4+4)*sizeof(float), "DX uniform block drift");

inline constexpr char vertexShader[] = R"hlsl(
cbuffer SceneUniforms : register(b0) {
    float4x4 viewProjection;
    float4x4 model;
    float4x4 normalMatrix;
    float4 baseColour;
    float4 highlightColour;
    float4 parameters;
    float4 textureWeights;
    float4 globals;
    float4 lightDirection;
};
struct VSIn {
    float4 position : POSITION;
    float3 normal : NORMAL;
};
struct VSOut {
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float2 local : LOCAL;
    float detail : DETAIL;
};
VSOut tapeSceneVertex(VSIn input) {
    VSOut output;
    float3 p = input.position.xyz;
    output.local = input.position.xy;
    output.detail = length(input.position.xy);
    const uint material = (uint)(parameters.w + 0.5);
    if (material == 1) {
        const float radius = lerp(parameters.x, parameters.y, input.position.z);
        p = float3(input.position.xy * radius, input.position.w);
        output.detail = input.position.z;
    } else if (material == 2) {
        const float t = input.position.w;
        const float envelope = t * (1.0 - t) * 4.0;
        p.z += sin(t * 11.0 - globals.x * 6.0) * parameters.x * 0.030 * envelope;
        p.y += sin(t * 7.0 + globals.x * 4.0) * parameters.x * 0.026 * envelope;
        output.detail = t * 40.0;
    }
    output.normal = mul(normalMatrix, float4(input.normal, 0.0)).xyz;
    output.position = mul(viewProjection, mul(model, float4(p, 1.0)));
    return output;
}
)hlsl";

inline constexpr char fragmentShader[] = R"hlsl(
cbuffer SceneUniforms : register(b0) {
    float4x4 viewProjection;
    float4x4 model;
    float4x4 normalMatrix;
    float4 baseColour;
    float4 highlightColour;
    float4 parameters;
    float4 textureWeights;
    float4 globals;
    float4 lightDirection;
};
struct VSOut {
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float2 local : LOCAL;
    float detail : DETAIL;
};
float hash2(float2 p) {
    return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453123);
}
float valueNoise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(hash2(i), hash2(i + float2(1.0, 0.0)), u.x),
                lerp(hash2(i + float2(0.0, 1.0)), hash2(i + float2(1.0, 1.0)), u.x), u.y);
}
float4 tapeSceneFragment(VSOut input) : SV_TARGET {
    const uint material = (uint)(parameters.w + 0.5);
    float3 n = normalize(input.normal);
    float3 l = normalize(lightDirection.xyz);
    float3 eye = float3(0.0, 0.0, 1.0);
    float3 h = normalize(l + eye);
    float diffuse = max(dot(n, l), 0.0);
    float specular = pow(max(dot(n, h), 0.0), 38.0);
    float rim = pow(1.0 - max(dot(n, eye), 0.0), 3.0);
    float3 colour = baseColour.rgb * (0.20 + 0.90 * diffuse);
    colour += highlightColour.rgb * specular * 0.70;
    colour += highlightColour.rgb * rim * (0.10 + 0.50 * globals.z);
    if (material == 0) {
        colour = lerp(colour, highlightColour.rgb, 0.20 * globals.y) * (1.0 + 0.30 * globals.y);
        const float band = 0.88 + 0.12 * smoothstep(0.18, 0.50, abs(frac(input.detail) - 0.5));
        return float4(clamp(colour * band, 0.0, 1.0), 1.0);
    }
    const float2 face = input.local;
    const float grain = (hash2(face * 7.5) - 0.5) * textureWeights.x;
    const float shimmer = (hash2(face * 40.0 + float2(0.0, globals.x * 6.0)) - 0.5) * textureWeights.y;
    const float wear = (1.0 - valueNoise(face * 4.0)) * textureWeights.z;
    if (material == 3) {
        const float brush = 0.965 + 0.035 * abs(frac(input.local.y * 46.0) - 0.5) * 2.0;
        colour += grain + shimmer - wear;
        return float4(clamp(colour * brush, 0.0, 1.0), 1.0);
    }
    if (material == 4) {
        const float r = length(input.local);
        const float angle = atan2(input.local.x, input.local.y);
        const float t = clamp((angle - parameters.x) / 0.30, 0.0, 1.0);
        const float arc = smoothstep(0.70, 0.80, r) * (1.0 - smoothstep(0.90, 0.99, r));
        colour += highlightColour.rgb * arc * (1.0 - t) * (0.35 + 0.65 * globals.z);
        return float4(clamp(colour, 0.0, 1.0), 1.0);
    }
    if (material == 5) {
        colour *= 1.0 - 0.35 * parameters.y;
        return float4(clamp(colour, 0.0, 1.0), 1.0);
    }
    return float4(highlightColour.rgb * parameters.x, 1.0);
}
)hlsl";

// CPU packing identical to the Metal adapter (NativeRenderer_Metal.mm):
// parameters per material, frame globals, light direction. Matrices are
// transposed here because HLSL cbuffers are row-major: after the transpose
// mul(model, float4(p,1)) in the shader equals Metal's model * float4(p,1)
// on the column-major source matrices.
inline SceneUniforms packSceneUniforms(const float viewProjection[16],
                                       const float model[16],
                                       const float normalMatrix[16],
                                       const float baseColour[4],
                                       const float highlightColour[3],
                                       const float parametersIn[3],
                                       float material,
                                       const float textureWeights[3],
                                       const float globalsIn[3],
                                       const float lightDirection[3]) noexcept {
    SceneUniforms u{};
    auto transpose16 = [](const float* src, float* dst) noexcept {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                dst[r*4+c] = src[c*4+r];
    };
    transpose16(viewProjection, u.viewProjection);
    transpose16(model, u.model);
    // normalMatrix arrives as a mat4 in SceneDraw (16 floats); the shader
    // declares mat4 too, so transpose the full 4x4 the same way.
    transpose16(normalMatrix, u.normalMatrix);
    for (int i = 0; i < 4; ++i) u.baseColour[i] = baseColour[i];
    u.highlightColour[0] = highlightColour[0];
    u.highlightColour[1] = highlightColour[1];
    u.highlightColour[2] = highlightColour[2];
    u.highlightColour[3] = 1.0f;
    u.parameters[0] = parametersIn[0];
    u.parameters[1] = parametersIn[1];
    u.parameters[2] = parametersIn[2];
    u.parameters[3] = material;
    u.textureWeights[0] = textureWeights[0];
    u.textureWeights[1] = textureWeights[1];
    u.textureWeights[2] = textureWeights[2];
    u.textureWeights[3] = 0.0f;
    u.globals[0] = globalsIn[0];
    u.globals[1] = globalsIn[1];
    u.globals[2] = globalsIn[2];
    u.globals[3] = 0.0f;
    u.lightDirection[0] = lightDirection[0];
    u.lightDirection[1] = lightDirection[1];
    u.lightDirection[2] = lightDirection[2];
    u.lightDirection[3] = 0.0f;
    return u;
}
} // namespace j37::render::directx
