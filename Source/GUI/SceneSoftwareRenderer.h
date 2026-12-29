// =============================================================================
//  Studio-grade header-only 3D software rasterizer for live MiBoX hardware.
//
//  Renders real watertight `.j37mesh` geometry (Tape deck, Vinyl turntable,
//  Vacuum tubes) with 2x2 supersampling, perspective-correct Phong shading,
//  analytical dual-softbox studio IBL, anisotropic brushed metal & concentric
//  vinyl micro-grooves, incandescent emissive cores, Fresnel transparent glass
//  pass, grounded contact shadows, and optional warm tube bloom.
//
//  JUCE-free core in `j37::render::sw3d`; optional thin JUCE Image blit helper.
//  Zero heap allocations per frame once the internal framebuffer fits the view.
// =============================================================================
#pragma once

#include "SceneFrame.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#if defined(JUCE_MODULE_AVAILABLE_juce_graphics) && JUCE_MODULE_AVAILABLE_juce_graphics
#include <juce_graphics/juce_graphics.h>
#endif

namespace j37::render::sw3d
{

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+ (const Vec3& o) const noexcept { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator- (const Vec3& o) const noexcept { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator* (float s) const noexcept { return { x * s, y * s, z * s }; }
    Vec3 operator* (const Vec3& o) const noexcept { return { x * o.x, y * o.y, z * o.z }; }
};

inline Vec3 operator* (float s, const Vec3& v) noexcept { return { v.x * s, v.y * s, v.z * s }; }

inline float dot (const Vec3& a, const Vec3& b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross (const Vec3& a, const Vec3& b) noexcept
{
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline Vec3 normalize (const Vec3& v) noexcept
{
    const float l2 = dot (v, v);
    if (! std::isfinite (l2) || l2 < 1.0e-12f)
        return { 0.0f, 0.0f, 1.0f };
    const float inv = 1.0f / std::sqrt (l2);
    return { v.x * inv, v.y * inv, v.z * inv };
}

inline float clamp01 (float v) noexcept
{
    if (! std::isfinite (v))
        return 0.0f;
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float lerp (float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

inline Vec3 lerp (const Vec3& a, const Vec3& b, float t) noexcept
{
    return a * (1.0f - t) + b * t;
}

struct Vec4
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

// Column-major 4x4 matrix (m[col * 4 + row]).
struct Mat4
{
    std::array<float, 16> m {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    static Mat4 identity() noexcept { return {}; }

    static Mat4 multiply (const Mat4& a, const Mat4& b) noexcept
    {
        Mat4 r;
        r.m.fill (0.0f);
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row)
            {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k)
                    s += a.m[static_cast<std::size_t> (k * 4 + row)]
                         * b.m[static_cast<std::size_t> (col * 4 + k)];
                r.m[static_cast<std::size_t> (col * 4 + row)] = s;
            }
        return r;
    }

    static Mat4 translate (float x, float y, float z) noexcept
    {
        Mat4 r;
        r.m[12] = x;
        r.m[13] = y;
        r.m[14] = z;
        return r;
    }

    static Mat4 scale (float x, float y, float z) noexcept
    {
        Mat4 r;
        r.m[0] = x;
        r.m[5] = y;
        r.m[10] = z;
        return r;
    }

    static Mat4 rotateX (float rad) noexcept
    {
        const float c = std::cos (rad);
        const float s = std::sin (rad);
        Mat4 r;
        r.m[5] = c;
        r.m[6] = s;
        r.m[9] = -s;
        r.m[10] = c;
        return r;
    }

    static Mat4 rotateY (float rad) noexcept
    {
        const float c = std::cos (rad);
        const float s = std::sin (rad);
        Mat4 r;
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }

    static Mat4 rotateZ (float rad) noexcept
    {
        const float c = std::cos (rad);
        const float s = std::sin (rad);
        Mat4 r;
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    static Mat4 lookAt (const Vec3& eye, const Vec3& target, const Vec3& upHint) noexcept
    {
        const Vec3 f = normalize (target - eye);
        const Vec3 s = normalize (cross (f, upHint));
        const Vec3 u = cross (s, f);

        Mat4 r;
        r.m[0] = s.x;  r.m[4] = s.y;  r.m[8] = s.z;   r.m[12] = -dot (s, eye);
        r.m[1] = u.x;  r.m[5] = u.y;  r.m[9] = u.z;   r.m[13] = -dot (u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot (f, eye);
        r.m[3] = 0.0f; r.m[7] = 0.0f; r.m[11] = 0.0f; r.m[15] = 1.0f;
        return r;
    }

    static Mat4 perspective (float fovDeg, float aspect, float zNear, float zFar) noexcept
    {
        const float safeAspect = std::max (0.1f, aspect);
        const float safeNear = std::max (0.01f, zNear);
        const float safeFar = std::max (safeNear + 0.1f, zFar);
        const float f = 1.0f / std::tan (fovDeg * 0.5f * 0.017453292519943295f);

        Mat4 r;
        r.m.fill (0.0f);
        r.m[0] = f / safeAspect;
        r.m[5] = f;
        r.m[10] = (safeFar + safeNear) / (safeNear - safeFar);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * safeFar * safeNear) / (safeNear - safeFar);
        return r;
    }

    Vec4 transformPoint (const Vec3& p) const noexcept
    {
        return {
            m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14],
            m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15]
        };
    }

    Vec3 transformDir (const Vec3& v) const noexcept
    {
        return {
            m[0] * v.x + m[4] * v.y + m[8] * v.z,
            m[1] * v.x + m[5] * v.y + m[9] * v.z,
            m[2] * v.x + m[6] * v.y + m[10] * v.z
        };
    }

    // Upper-left 3x3 inverse-transpose for correct non-uniform scale normals.
    std::array<float, 9> normalMatrix() const noexcept
    {
        const float a00 = m[0], a01 = m[4], a02 = m[8];
        const float a10 = m[1], a11 = m[5], a12 = m[9];
        const float a20 = m[2], a21 = m[6], a22 = m[10];

        const float b01 = a22 * a11 - a12 * a21;
        const float b11 = -a22 * a10 + a12 * a20;
        const float b21 = a21 * a10 - a11 * a20;
        const float det = a00 * b01 + a01 * b11 + a02 * b21;
        if (! std::isfinite (det) || std::abs (det) < 1.0e-12f)
            return { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f };

        const float inv = 1.0f / det;
        // Row-major inverse-transpose entries (applied to local normal).
        return {
            b01 * inv,
            b11 * inv,
            b21 * inv,
            (-a22 * a01 + a02 * a21) * inv,
            (a22 * a00 - a02 * a20) * inv,
            (-a21 * a00 + a01 * a20) * inv,
            (a12 * a01 - a02 * a11) * inv,
            (-a12 * a00 + a02 * a10) * inv,
            (a11 * a00 - a01 * a10) * inv
        };
    }

    bool isFinite() const noexcept
    {
        for (float v : m)
            if (! std::isfinite (v))
                return false;
        return true;
    }
};

enum class MaterialKind : std::uint8_t
{
    standard,
    brushedMetal,
    vinylDisc,
    emissive,
    glass
};

struct Material
{
    MaterialKind kind = MaterialKind::standard;
    Vec3 baseColor { 0.72f, 0.75f, 0.79f };
    Vec3 accentColor { 0.55f, 0.45f, 0.90f };
    float metallic = 0.0f;
    float roughness = 0.35f;
    float emissiveStrength = 0.0f;
    float opacity = 1.0f;
    float radialScale = 1.0f;
};

struct DrawItem
{
    const SceneMesh* mesh = nullptr;
    Mat4 model;
    Material mat;
};

struct SceneConfig
{
    Vec3 eye { 0.0f, -2.2f, 1.4f };
    Vec3 target { 0.0f, 0.0f, 0.0f };
    Vec3 up { 0.0f, 0.0f, 1.0f };
    float fovDeg = 28.0f;
    bool darkTheme = true;

    // Grounded contact shadow ellipse on the plane orthogonal to `up` (Z-up or Y-up).
    bool enableShadow = true;
    bool yUp = false;
    Vec3 shadowCenter { 0.0f, 0.0f, -0.10f };
    float shadowRadiusU = 0.90f;
    float shadowRadiusV = 0.55f;
    float shadowAlpha = 0.45f;

    // Optional warm point lights (e.g. glowing vacuum tube filaments)
    int warmLightCount = 0;
    std::array<Vec3, 3> warmLightPos {};
    Vec3 warmLightColor { 1.0f, 0.48f, 0.14f };
    float warmLightStrength = 0.0f;
    float bloomRadiusPx = 0.0f;
};

struct Framebuffer
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba; // premultiplied RGBA8
    std::vector<float> depth;

    void resize (int w, int h)
    {
        if (w <= 0 || h <= 0)
        {
            width = 0;
            height = 0;
            rgba.clear();
            depth.clear();
            return;
        }
        const std::size_t pixels = static_cast<std::size_t> (w) * static_cast<std::size_t> (h);
        if (width != w || height != h)
        {
            width = w;
            height = h;
            rgba.resize (pixels * 4u);
            depth.resize (pixels);
        }
    }

    void clear() noexcept
    {
        std::fill (rgba.begin(), rgba.end(), static_cast<std::uint8_t> (0));
        std::fill (depth.begin(), depth.end(), 1.0f);
    }
};

namespace detail
{

inline Vec3 srgbToLinear (const Vec3& c) noexcept
{
    auto dec = [] (float v) noexcept -> float
    {
        const float x = clamp01 (v);
        return x <= 0.04045f ? x / 12.92f : std::pow ((x + 0.055f) / 1.055f, 2.4f);
    };
    return { dec (c.x), dec (c.y), dec (c.z) };
}

inline Vec3 linearToSrgb (const Vec3& c) noexcept
{
    auto enc = [] (float v) noexcept -> float
    {
        const float x = clamp01 (v);
        return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow (x, 1.0f / 2.4f) - 0.055f;
    };
    return { enc (c.x), enc (c.y), enc (c.z) };
}

inline Vec3 sampleStudioEnv (const Vec3& dir, float rough, bool darkTheme, bool yUp) noexcept
{
    const float upC = yUp ? dir.y : dir.z;
    const float sideC = dir.x;
    const float fwdC = yUp ? dir.z : dir.y;

    const float skyT = clamp01 (upC * 0.5f + 0.5f);
    const Vec3 floorCol = darkTheme ? Vec3 { 0.020f, 0.024f, 0.032f } : Vec3 { 0.12f, 0.13f, 0.15f };
    const Vec3 horizCol = darkTheme ? Vec3 { 0.085f, 0.095f, 0.12f } : Vec3 { 0.36f, 0.38f, 0.42f };
    const Vec3 skyCol = darkTheme ? Vec3 { 0.24f, 0.27f, 0.34f } : Vec3 { 0.80f, 0.82f, 0.86f };

    Vec3 col = skyT < 0.5f ? lerp (floorCol, horizCol, skyT * 2.0f)
                           : lerp (horizCol, skyCol, (skyT - 0.5f) * 2.0f);

    // Two overhead rectangular studio softbox strips for crisp metallic & glass catchlights
    const float sharpness = lerp (28.0f, 4.5f, clamp01 (rough));
    const Vec3 sbLeft = normalize (yUp ? Vec3 { -0.58f, 0.72f, 0.38f } : Vec3 { -0.58f, -0.38f, 0.72f });
    const Vec3 sbRight = normalize (yUp ? Vec3 { 0.62f, 0.64f, 0.46f } : Vec3 { 0.62f, -0.46f, 0.64f });
    const Vec3 sbRim = normalize (yUp ? Vec3 { 0.0f, 0.50f, -0.86f } : Vec3 { 0.0f, 0.86f, 0.50f });

    const float dL = std::pow (clamp01 (dot (dir, sbLeft)), sharpness);
    const float dR = std::pow (clamp01 (dot (dir, sbRight)), sharpness);
    const float dRim = std::pow (clamp01 (dot (dir, sbRim)), sharpness * 0.75f);

    // Subtle vertical strip light accents (authentic glass tube reflections!)
    const float vertStripL = std::exp (-std::pow ((sideC + 0.62f) * 6.5f, 2.0f)) * clamp01 (0.5f - fwdC * 0.8f);
    const float vertStripR = std::exp (-std::pow ((sideC - 0.64f) * 6.5f, 2.0f)) * clamp01 (0.5f - fwdC * 0.8f);
    const float stripSharp = (1.0f - clamp01 (rough)) * (1.0f - clamp01 (rough));

    const Vec3 sbCol = darkTheme ? Vec3 { 1.15f, 1.18f, 1.25f } : Vec3 { 1.10f, 1.09f, 1.06f };
    col = col + sbCol * (dL * 0.95f + dR * 0.82f + dRim * 0.48f);
    col = col + sbCol * ((vertStripL * 0.55f + vertStripR * 0.48f) * stripSharp);
    return col;
}

inline Vec3 shadeSurface (const Material& mat,
                          const Vec3& worldPos,
                          const Vec3& localPos,
                          const Vec3& N,
                          const Vec3& V,
                          const SceneConfig& cfg,
                          float& outAlpha) noexcept
{
    const bool dark = cfg.darkTheme;
    const Vec3 keyDir = normalize (cfg.yUp ? Vec3 { -0.45f, 0.78f, 0.58f } : Vec3 { -0.45f, -0.58f, 0.78f });
    const Vec3 fillDir = normalize (cfg.yUp ? Vec3 { 0.72f, 0.42f, 0.48f } : Vec3 { 0.72f, -0.48f, 0.42f });
    const Vec3 rimDir = normalize (cfg.yUp ? Vec3 { 0.08f, 0.55f, -0.82f } : Vec3 { 0.08f, 0.82f, 0.55f });

    Vec3 normal = normalize (N);
    if (dot (normal, V) < 0.0f)
        normal = normal * -1.0f;

    const float ndv = clamp01 (dot (normal, V));

    if (mat.kind == MaterialKind::emissive)
    {
        outAlpha = clamp01 (mat.opacity);
        const Vec3 baseLin = srgbToLinear (mat.baseColor);
        const float core = 0.45f + 0.55f * ndv;
        const Vec3 hot = lerp (baseLin, Vec3 { 1.0f, 0.72f, 0.28f }, clamp01 (mat.emissiveStrength * 0.28f * core));
        return hot * (0.28f + mat.emissiveStrength * (0.72f + 0.38f * core));
    }

    if (mat.kind == MaterialKind::glass)
    {
        const float f0 = 0.045f;
        const float fresnel = f0 + (1.0f - f0) * std::pow (1.0f - ndv, 3.6f);
        const Vec3 R = normalize (normal * (2.0f * dot (normal, V)) - V);
        const Vec3 env = sampleStudioEnv (R, mat.roughness, dark, cfg.yUp);

        const Vec3 hKey = normalize (keyDir + V);
        const Vec3 hFill = normalize (fillDir + V);
        const float specKey = std::pow (clamp01 (dot (normal, hKey)), 96.0f);
        const float specFill = std::pow (clamp01 (dot (normal, hFill)), 72.0f);

        // Twin vertical softbox reflections across the cylindrical borosilicate glass
        const float sideBandL = std::exp (-std::pow ((normal.x + 0.58f) * 8.2f, 2.0f)) * clamp01 (-normal.y + 0.25f);
        const float sideBandR = std::exp (-std::pow ((normal.x - 0.60f) * 8.5f, 2.0f)) * clamp01 (-normal.y + 0.25f);

        Vec3 glassRgb = mat.baseColor * env * (dark ? 0.55f : 0.35f)
                        + Vec3 { 1.25f, 1.28f, 1.35f } * (specKey * 1.15f + specFill * 0.55f)
                        + Vec3 { 1.05f, 1.08f, 1.14f } * (sideBandL * 0.52f + sideBandR * 0.38f);

        // Warm internal orange glow scattering into the glass envelope from nearby tube heater
        if (cfg.warmLightStrength > 0.001f)
        {
            for (int i = 0; i < cfg.warmLightCount; ++i)
            {
                const Vec3 d = cfg.warmLightPos[static_cast<std::size_t> (i)] - worldPos;
                const float dist2 = dot (d, d);
                const float att = cfg.warmLightStrength / (0.04f + dist2 * 7.5f);
                glassRgb = glassRgb + cfg.warmLightColor * (att * (0.10f + 0.14f * (1.0f - ndv)));
            }
        }

        const float specAlpha = clamp01 (specKey * 0.72f + specFill * 0.35f + sideBandL * 0.36f + sideBandR * 0.26f);
        outAlpha = clamp01 (mat.opacity * (0.45f + 0.55f * fresnel) + fresnel * 0.58f + specAlpha);
        return glassRgb;
    }

    Vec3 albedo = srgbToLinear (mat.baseColor);
    const Vec3 accentLin = srgbToLinear (mat.accentColor);
    float rough = clamp01 (mat.roughness);
    float metal = clamp01 (mat.metallic);
    float anisoBoost = 0.0f;

    if (mat.kind == MaterialKind::brushedMetal)
    {
        const float px = localPos.x * mat.radialScale;
        const float py = localPos.y * mat.radialScale;
        const float r = std::sqrt (px * px + py * py);
        const float theta = std::atan2 (py, px);
        // Anisotropic radial brushed-aluminum butterfly sheen + subtle concentric lathe micro-lines
        const float micro = 0.93f + 0.07f * std::sin (r * 190.0f);
        const float butterfly = 0.5f + 0.5f * std::cos (2.0f * (theta + 0.65f));
        albedo = albedo * (micro * (0.78f + 0.30f * std::pow (butterfly, 1.35f)));
        anisoBoost = 0.28f * std::pow (butterfly, 2.0f);
    }
    else if (mat.kind == MaterialKind::vinylDisc)
    {
        const float r = std::sqrt (localPos.x * localPos.x + localPos.y * localPos.y);
        if (r < 0.025f)
        {
            albedo = { 0.008f, 0.008f, 0.010f };
            rough = 0.6f;
            metal = 0.0f;
        }
        else if (r < 0.165f)
        {
            // Clean satin studio center record label tinted by module accent + subtle concentric print rings
            const float ring = (std::abs (r - 0.152f) < 0.004f || std::abs (r - 0.088f) < 0.003f) ? 0.22f : 0.0f;
            albedo = lerp (accentLin, Vec3 { 0.88f, 0.86f, 0.82f }, ring + (dark ? 0.06f : 0.10f));
            rough = 0.62f;
            metal = 0.04f;
        }
        else if (r < 0.465f)
        {
            // Deep jet-black grooved PVC with concentric groove shimmer & crisp butterfly specular sweep
            const float theta = std::atan2 (localPos.y, localPos.x);
            const float groove = std::sin (r * 620.0f);
            const float trackGap = (std::abs (std::fmod (r - 0.17f, 0.058f)) < 0.0045f) ? 0.012f : 0.0f;
            const float butterfly = std::pow (0.5f + 0.5f * std::cos (2.0f * (theta - 0.52f)), 3.6f);
            albedo = Vec3 { 0.007f + trackGap, 0.008f + trackGap, 0.010f + trackGap } * (0.80f + 0.30f * groove);
            rough = 0.18f - 0.03f * groove;
            metal = 0.18f;
            anisoBoost = 0.34f * butterfly * (0.70f + 0.30f * groove);
            // Subtle radial normal tilt for groove specular sparkle
            if (r > 1.0e-4f)
            {
                const float gSlope = 0.085f * std::cos (r * 620.0f);
                normal = normalize (Vec3 { normal.x + (localPos.x / r) * gSlope,
                                           normal.y + (localPos.y / r) * gSlope,
                                           normal.z });
            }
        }
        else
        {
            albedo = { 0.006f, 0.007f, 0.009f };
            rough = 0.16f;
            metal = 0.20f;
        }
    }

    const float ndlKey = clamp01 (dot (normal, keyDir));
    const float ndlFill = clamp01 (dot (normal, fillDir));
    const float ndlRim = clamp01 (dot (normal, rimDir));

    const Vec3 hKey = normalize (keyDir + V);
    const Vec3 hFill = normalize (fillDir + V);
    const float specPow = lerp (92.0f, 9.0f, rough);
    const float specKey = std::pow (clamp01 (dot (normal, hKey)), specPow) * (1.0f - 0.55f * rough);
    const float specFill = std::pow (clamp01 (dot (normal, hFill)), specPow * 0.65f) * 0.45f;

    const Vec3 f0 = lerp (Vec3 { 0.04f, 0.04f, 0.04f }, albedo, metal);
    const float fresnel = 0.04f + 0.96f * std::pow (1.0f - ndv, 4.2f);
    const Vec3 F = lerp (f0, Vec3 { 1.0f, 1.0f, 1.0f }, fresnel * (1.0f - 0.5f * rough));

    const Vec3 R = normalize (normal * (2.0f * dot (normal, V)) - V);
    const Vec3 env = sampleStudioEnv (R, rough, dark, cfg.yUp);

    const float amb = dark ? 0.14f : 0.28f;
    const Vec3 diffLight = Vec3 { 1.04f, 1.02f, 0.98f } * (ndlKey * (dark ? 0.92f : 0.78f))
                           + Vec3 { 0.76f, 0.84f, 0.96f } * (ndlFill * (dark ? 0.34f : 0.38f))
                           + Vec3 { 0.96f, 0.97f, 1.04f } * (ndlRim * 0.26f)
                           + Vec3 { amb, amb * 1.02f, amb * 1.06f };

    Vec3 color = albedo * diffLight * (1.0f - metal * 0.68f)
                 + env * F * (0.28f + 0.72f * metal + (mat.kind == MaterialKind::vinylDisc ? 0.35f : 0.0f))
                 + lerp (Vec3 { 1.0f, 1.0f, 1.0f }, albedo, metal * 0.6f) * (specKey * 0.75f + specFill * 0.45f)
                 + Vec3 { 0.92f, 0.95f, 1.0f } * anisoBoost;

    // Warm incandescent point-light spill (from active vacuum tube heaters onto anodes, mica & sockets)
    if (cfg.warmLightStrength > 0.001f && cfg.warmLightCount > 0)
    {
        for (int i = 0; i < cfg.warmLightCount; ++i)
        {
            const Vec3 toL = cfg.warmLightPos[static_cast<std::size_t> (i)] - worldPos;
            const float dist2 = dot (toL, toL);
            const Vec3 L = normalize (toL);
            const float ndlW = 0.22f + 0.78f * clamp01 (dot (normal, L));
            const float att = cfg.warmLightStrength / (0.045f + dist2 * 10.5f);
            color = color + albedo * cfg.warmLightColor * (ndlW * att * 0.65f);
            const Vec3 hw = normalize (L + V);
            const float sw = std::pow (clamp01 (dot (normal, hw)), 24.0f) * att * (0.35f + 0.55f * metal);
            color = color + cfg.warmLightColor * sw;
        }
    }

    outAlpha = clamp01 (mat.opacity);
    return color;
}

inline void rasterizeTriangle (Framebuffer& fb,
                               const Mat4& vp,
                               const Mat4& model,
                               const std::array<float, 9>& nMat,
                               const SceneVertex& v0,
                               const SceneVertex& v1,
                               const SceneVertex& v2,
                               const Material& mat,
                               const SceneConfig& cfg,
                               bool isGlassPass) noexcept
{
    const Vec3 p0l { v0.position[0], v0.position[1], v0.position[2] };
    const Vec3 p1l { v1.position[0], v1.position[1], v1.position[2] };
    const Vec3 p2l { v2.position[0], v2.position[1], v2.position[2] };

    const Vec4 w0 = model.transformPoint (p0l);
    const Vec4 w1 = model.transformPoint (p1l);
    const Vec4 w2 = model.transformPoint (p2l);

    const Vec4 c0 = vp.transformPoint ({ w0.x, w0.y, w0.z });
    const Vec4 c1 = vp.transformPoint ({ w1.x, w1.y, w1.z });
    const Vec4 c2 = vp.transformPoint ({ w2.x, w2.y, w2.z });

    if (c0.w <= 0.05f || c1.w <= 0.05f || c2.w <= 0.05f)
        return;

    const float iw0 = 1.0f / c0.w;
    const float iw1 = 1.0f / c1.w;
    const float iw2 = 1.0f / c2.w;

    const float fw = static_cast<float> (fb.width);
    const float fh = static_cast<float> (fb.height);

    const float sx0 = (c0.x * iw0 * 0.5f + 0.5f) * fw;
    const float sy0 = (0.5f - c0.y * iw0 * 0.5f) * fh;
    const float sz0 = c0.z * iw0 * 0.5f + 0.5f;

    const float sx1 = (c1.x * iw1 * 0.5f + 0.5f) * fw;
    const float sy1 = (0.5f - c1.y * iw1 * 0.5f) * fh;
    const float sz1 = c1.z * iw1 * 0.5f + 0.5f;

    const float sx2 = (c2.x * iw2 * 0.5f + 0.5f) * fw;
    const float sy2 = (0.5f - c2.y * iw2 * 0.5f) * fh;
    const float sz2 = c2.z * iw2 * 0.5f + 0.5f;

    const float area = (sx1 - sx0) * (sy2 - sy0) - (sx2 - sx0) * (sy1 - sy0);
    if (! std::isfinite (area) || std::abs (area) < 1.0e-4f)
        return;

    // Backface cull only on glass front pass (keep two-sided safe for opaque thin ribbons/caps)
    if (isGlassPass && area > 0.0f)
        return;

    const int minX = std::max (0, static_cast<int> (std::floor (std::min ({ sx0, sx1, sx2 }))));
    const int maxX = std::min (fb.width - 1, static_cast<int> (std::ceil (std::max ({ sx0, sx1, sx2 }))));
    const int minY = std::max (0, static_cast<int> (std::floor (std::min ({ sy0, sy1, sy2 }))));
    const int maxY = std::min (fb.height - 1, static_cast<int> (std::ceil (std::max ({ sy0, sy1, sy2 }))));
    if (minX > maxX || minY > maxY)
        return;

    auto xfNorm = [&nMat] (const std::array<float, 3>& n) noexcept -> Vec3
    {
        return normalize ({
            nMat[0] * n[0] + nMat[1] * n[1] + nMat[2] * n[2],
            nMat[3] * n[0] + nMat[4] * n[1] + nMat[5] * n[2],
            nMat[6] * n[0] + nMat[7] * n[1] + nMat[8] * n[2]
        });
    };
    const Vec3 n0 = xfNorm (v0.normal);
    const Vec3 n1 = xfNorm (v1.normal);
    const Vec3 n2 = xfNorm (v2.normal);
    const Vec3 wp0 { w0.x, w0.y, w0.z };
    const Vec3 wp1 { w1.x, w1.y, w1.z };
    const Vec3 wp2 { w2.x, w2.y, w2.z };

    const float invArea = 1.0f / area;

    for (int py = minY; py <= maxY; ++py)
    {
        const float y = static_cast<float> (py) + 0.5f;
        for (int px = minX; px <= maxX; ++px)
        {
            const float x = static_cast<float> (px) + 0.5f;
            const float b0 = ((sx1 - x) * (sy2 - y) - (sx2 - x) * (sy1 - y)) * invArea;
            const float b1 = ((sx2 - x) * (sy0 - y) - (sx0 - x) * (sy2 - y)) * invArea;
            const float b2 = 1.0f - b0 - b1;
            if (b0 < -1.0e-4f || b1 < -1.0e-4f || b2 < -1.0e-4f)
                continue;

            const float z = b0 * sz0 + b1 * sz1 + b2 * sz2;
            const std::size_t idx = static_cast<std::size_t> (py) * static_cast<std::size_t> (fb.width)
                                    + static_cast<std::size_t> (px);
            if (z < 0.0f || z > 1.0f || z >= fb.depth[idx])
                continue;

            const float invW = b0 * iw0 + b1 * iw1 + b2 * iw2;
            if (! std::isfinite (invW) || invW <= 1.0e-8f)
                continue;
            const float w = 1.0f / invW;
            const float k0 = (b0 * iw0) * w;
            const float k1 = (b1 * iw1) * w;
            const float k2 = (b2 * iw2) * w;

            const Vec3 worldP = wp0 * k0 + wp1 * k1 + wp2 * k2;
            const Vec3 localP = p0l * k0 + p1l * k1 + p2l * k2;
            const Vec3 worldN = n0 * k0 + n1 * k1 + n2 * k2;
            const Vec3 viewDir = normalize (cfg.eye - worldP);

            float alpha = 1.0f;
            Vec3 lin = shadeSurface (mat, worldP, localP, worldN, viewDir, cfg, alpha);
            // Soft Reinhard highlight rolloff so metallic specular stays silky, never harsh clipped
            lin = { lin.x / (1.0f + 0.25f * lin.x),
                    lin.y / (1.0f + 0.25f * lin.y),
                    lin.z / (1.0f + 0.25f * lin.z) };
            const Vec3 srgb = linearToSrgb (lin);

            const std::size_t o = idx * 4u;
            if (! isGlassPass)
            {
                fb.depth[idx] = z;
                fb.rgba[o + 0] = static_cast<std::uint8_t> (clamp01 (srgb.x) * 255.0f + 0.5f);
                fb.rgba[o + 1] = static_cast<std::uint8_t> (clamp01 (srgb.y) * 255.0f + 0.5f);
                fb.rgba[o + 2] = static_cast<std::uint8_t> (clamp01 (srgb.z) * 255.0f + 0.5f);
                fb.rgba[o + 3] = 255;
            }
            else
            {
                const float sa = clamp01 (alpha);
                const float invSa = 1.0f - sa;
                const float dstR = fb.rgba[o + 0] / 255.0f;
                const float dstG = fb.rgba[o + 1] / 255.0f;
                const float dstB = fb.rgba[o + 2] / 255.0f;
                const float dstA = fb.rgba[o + 3] / 255.0f;
                fb.rgba[o + 0] = static_cast<std::uint8_t> (clamp01 (srgb.x * sa + dstR * invSa) * 255.0f + 0.5f);
                fb.rgba[o + 1] = static_cast<std::uint8_t> (clamp01 (srgb.y * sa + dstG * invSa) * 255.0f + 0.5f);
                fb.rgba[o + 2] = static_cast<std::uint8_t> (clamp01 (srgb.z * sa + dstB * invSa) * 255.0f + 0.5f);
                fb.rgba[o + 3] = static_cast<std::uint8_t> (clamp01 (sa + dstA * invSa) * 255.0f + 0.5f);
            }
        }
    }
}

inline void drawContactShadow (Framebuffer& fb, const Mat4& vp, const SceneConfig& cfg) noexcept
{
    if (! cfg.enableShadow || cfg.shadowAlpha <= 0.001f)
        return;

    const float fw = static_cast<float> (fb.width);
    const float fh = static_cast<float> (fb.height);
    const Vec4 cc = vp.transformPoint (cfg.shadowCenter);
    if (cc.w <= 0.05f)
        return;

    const float cx = (cc.x / cc.w * 0.5f + 0.5f) * fw;
    const float cy = (0.5f - cc.y / cc.w * 0.5f) * fh;

    const Vec3 edgeU = cfg.shadowCenter + Vec3 { cfg.shadowRadiusU, 0.0f, 0.0f };
    const Vec3 edgeV = cfg.shadowCenter + (cfg.yUp ? Vec3 { 0.0f, 0.0f, cfg.shadowRadiusV }
                                                     : Vec3 { 0.0f, cfg.shadowRadiusV, 0.0f });
    const Vec4 cu = vp.transformPoint (edgeU);
    const Vec4 cv = vp.transformPoint (edgeV);
    if (cu.w <= 0.05f || cv.w <= 0.05f)
        return;

    const float rx = std::max (8.0f, std::abs ((cu.x / cu.w * 0.5f + 0.5f) * fw - cx));
    const float ry = std::max (4.0f, std::abs ((0.5f - cv.y / cv.w * 0.5f) * fh - cy));

    const int minX = std::max (0, static_cast<int> (cx - rx));
    const int maxX = std::min (fb.width - 1, static_cast<int> (cx + rx));
    const int minY = std::max (0, static_cast<int> (cy - ry));
    const int maxY = std::min (fb.height - 1, static_cast<int> (cy + ry));

    for (int py = minY; py <= maxY; ++py)
    {
        const float dy = (static_cast<float> (py) + 0.5f - cy) / ry;
        for (int px = minX; px <= maxX; ++px)
        {
            const float dx = (static_cast<float> (px) + 0.5f - cx) / rx;
            const float d2 = dx * dx + dy * dy;
            if (d2 >= 1.0f)
                continue;
            const float falloff = (1.0f - d2) * (1.0f - d2);
            const std::uint8_t a = static_cast<std::uint8_t> (clamp01 (cfg.shadowAlpha * falloff) * 255.0f + 0.5f);
            const std::size_t o = (static_cast<std::size_t> (py) * static_cast<std::size_t> (fb.width)
                                   + static_cast<std::size_t> (px)) * 4u;
            fb.rgba[o + 0] = 0;
            fb.rgba[o + 1] = 0;
            fb.rgba[o + 2] = 0;
            fb.rgba[o + 3] = a;
        }
    }
}

inline void addWarmBloom (Framebuffer& fb, const Mat4& vp, const SceneConfig& cfg) noexcept
{
    if (cfg.warmLightStrength <= 0.01f || cfg.warmLightCount <= 0 || cfg.bloomRadiusPx <= 1.0f)
        return;

    const float fw = static_cast<float> (fb.width);
    const float fh = static_cast<float> (fb.height);
    const float rad = cfg.bloomRadiusPx;
    const float invR2 = 1.0f / (rad * rad);

    for (int i = 0; i < cfg.warmLightCount; ++i)
    {
        const Vec4 cp = vp.transformPoint (cfg.warmLightPos[static_cast<std::size_t> (i)]);
        if (cp.w <= 0.05f)
            continue;
        const float cx = (cp.x / cp.w * 0.5f + 0.5f) * fw;
        const float cy = (0.5f - cp.y / cp.w * 0.5f) * fh;

        const int minX = std::max (0, static_cast<int> (cx - rad));
        const int maxX = std::min (fb.width - 1, static_cast<int> (cx + rad));
        const int minY = std::max (0, static_cast<int> (cy - rad));
        const int maxY = std::min (fb.height - 1, static_cast<int> (cy + rad));

        const float intensity = (cfg.darkTheme ? 0.30f : 0.14f) * clamp01 (cfg.warmLightStrength);
        for (int py = minY; py <= maxY; ++py)
        {
            const float dy = static_cast<float> (py) + 0.5f - cy;
            for (int px = minX; px <= maxX; ++px)
            {
                const float dx = static_cast<float> (px) + 0.5f - cx;
                const float d2 = (dx * dx + dy * dy) * invR2;
                if (d2 >= 1.0f)
                    continue;
                const float g = intensity * std::exp (-d2 * 3.8f) * (1.0f - d2);
                const std::size_t o = (static_cast<std::size_t> (py) * static_cast<std::size_t> (fb.width)
                                       + static_cast<std::size_t> (px)) * 4u;
                fb.rgba[o + 0] = static_cast<std::uint8_t> (std::min (255.0f, fb.rgba[o + 0] + cfg.warmLightColor.x * g * 255.0f));
                fb.rgba[o + 1] = static_cast<std::uint8_t> (std::min (255.0f, fb.rgba[o + 1] + cfg.warmLightColor.y * g * 255.0f));
                fb.rgba[o + 2] = static_cast<std::uint8_t> (std::min (255.0f, fb.rgba[o + 2] + cfg.warmLightColor.z * g * 255.0f));
                fb.rgba[o + 3] = static_cast<std::uint8_t> (std::min (255.0f, fb.rgba[o + 3] + g * 120.0f));
            }
        }
    }
}

inline void downsample2x (const Framebuffer& src, Framebuffer& dst) noexcept
{
    const int dw = src.width / 2;
    const int dh = src.height / 2;
    if (dw <= 0 || dh <= 0)
        return;

    dst.resize (dw, dh);
    for (int y = 0; y < dh; ++y)
    {
        for (int x = 0; x < dw; ++x)
        {
            const std::size_t i00 = (static_cast<std::size_t> (y * 2) * static_cast<std::size_t> (src.width) + static_cast<std::size_t> (x * 2)) * 4u;
            const std::size_t i10 = i00 + 4u;
            const std::size_t i01 = i00 + static_cast<std::size_t> (src.width) * 4u;
            const std::size_t i11 = i01 + 4u;
            const std::size_t o = (static_cast<std::size_t> (y) * static_cast<std::size_t> (dw) + static_cast<std::size_t> (x)) * 4u;
            for (std::size_t c = 0; c < 4u; ++c)
                dst.rgba[o + c] = static_cast<std::uint8_t> (
                    (static_cast<unsigned> (src.rgba[i00 + c])
                     + static_cast<unsigned> (src.rgba[i10 + c])
                     + static_cast<unsigned> (src.rgba[i01 + c])
                     + static_cast<unsigned> (src.rgba[i11 + c]) + 2u) >> 2u);
        }
    }
}

} // namespace detail

inline void render (int outW,
                    int outH,
                    const std::vector<DrawItem>& items,
                    const SceneConfig& cfg,
                    Framebuffer& ssBuffer,
                    Framebuffer& outBuffer,
                    bool supersample2x = true) noexcept
{
    if (outW <= 0 || outH <= 0 || items.empty())
    {
        outBuffer.resize (0, 0);
        return;
    }

    const int scale = supersample2x ? 2 : 1;
    Framebuffer& target = supersample2x ? ssBuffer : outBuffer;
    target.resize (outW * scale, outH * scale);
    target.clear();

    const float aspect = static_cast<float> (target.width) / static_cast<float> (target.height);
    const Mat4 view = Mat4::lookAt (cfg.eye, cfg.target, cfg.up);
    const Mat4 proj = Mat4::perspective (cfg.fovDeg, aspect, 0.1f, 32.0f);
    const Mat4 vp = Mat4::multiply (proj, view);
    if (! vp.isFinite())
    {
        outBuffer.resize (0, 0);
        return;
    }

    detail::drawContactShadow (target, vp, cfg);

    // Pass 1: opaque geometry
    for (const auto& item : items)
    {
        if (item.mesh == nullptr || item.mat.kind == MaterialKind::glass || ! item.model.isFinite())
            continue;
        const auto nMat = item.model.normalMatrix();
        const auto& verts = item.mesh->vertices;
        const auto& idxs = item.mesh->indices;
        for (std::size_t i = 0; i + 2 < idxs.size(); i += 3)
        {
            const auto i0 = idxs[i];
            const auto i1 = idxs[i + 1];
            const auto i2 = idxs[i + 2];
            if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size())
                continue;
            detail::rasterizeTriangle (target, vp, item.model, nMat,
                                       verts[i0], verts[i1], verts[i2],
                                       item.mat, cfg, false);
        }
    }

    // Pass 2: transparent refractive glass (depth-tested, no depth write)
    for (const auto& item : items)
    {
        if (item.mesh == nullptr || item.mat.kind != MaterialKind::glass || ! item.model.isFinite())
            continue;
        const auto nMat = item.model.normalMatrix();
        const auto& verts = item.mesh->vertices;
        const auto& idxs = item.mesh->indices;
        for (std::size_t i = 0; i + 2 < idxs.size(); i += 3)
        {
            const auto i0 = idxs[i];
            const auto i1 = idxs[i + 1];
            const auto i2 = idxs[i + 2];
            if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size())
                continue;
            detail::rasterizeTriangle (target, vp, item.model, nMat,
                                       verts[i0], verts[i1], verts[i2],
                                       item.mat, cfg, true);
        }
    }

    detail::addWarmBloom (target, vp, cfg);

    if (supersample2x)
        detail::downsample2x (ssBuffer, outBuffer);
}

// Reusable procedural primitives for supporting hardware (ribbon, tape pack, mounting rail).
inline SceneMesh makeBoxMesh (float sx, float sy, float sz)
{
    const float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    SceneMesh m;
    m.vertices.reserve (24);
    m.indices.reserve (36);
    const Vec3 p[8] = {
        { -hx, -hy, -hz }, { hx, -hy, -hz }, { hx, hy, -hz }, { -hx, hy, -hz },
        { -hx, -hy,  hz }, { hx, -hy,  hz }, { hx, hy,  hz }, { -hx, hy,  hz }
    };
    const std::uint32_t f[6][4] = {
        { 4, 5, 6, 7 }, { 1, 0, 3, 2 },
        { 5, 1, 2, 6 }, { 0, 4, 7, 3 },
        { 7, 6, 2, 3 }, { 0, 1, 5, 4 }
    };
    const Vec3 n[6] = {
        { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }
    };
    for (int i = 0; i < 6; ++i)
    {
        const auto base = static_cast<std::uint32_t> (m.vertices.size());
        for (int k = 0; k < 4; ++k)
        {
            const auto& v = p[f[i][k]];
            m.vertices.push_back ({ { v.x, v.y, v.z, 0.0f }, { n[i].x, n[i].y, n[i].z } });
        }
        m.indices.insert (m.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
    return m;
}

inline SceneMesh makeCylinderMesh (float radius, float height, int segs = 32)
{
    SceneMesh m;
    const float hz = height * 0.5f;
    constexpr float twoPi = 6.28318530717958647692f;
    const auto topC = static_cast<std::uint32_t> (m.vertices.size());
    m.vertices.push_back ({ { 0.0f, 0.0f, hz, 0.0f }, { 0.0f, 0.0f, 1.0f } });
    const auto botC = static_cast<std::uint32_t> (m.vertices.size());
    m.vertices.push_back ({ { 0.0f, 0.0f, -hz, 0.0f }, { 0.0f, 0.0f, -1.0f } });

    const auto topStart = static_cast<std::uint32_t> (m.vertices.size());
    for (int i = 0; i < segs; ++i)
    {
        const float a = twoPi * static_cast<float> (i) / static_cast<float> (segs);
        m.vertices.push_back ({ { std::cos (a) * radius, std::sin (a) * radius, hz, 0.0f }, { 0, 0, 1 } });
    }
    const auto botStart = static_cast<std::uint32_t> (m.vertices.size());
    for (int i = 0; i < segs; ++i)
    {
        const float a = twoPi * static_cast<float> (i) / static_cast<float> (segs);
        m.vertices.push_back ({ { std::cos (a) * radius, std::sin (a) * radius, -hz, 0.0f }, { 0, 0, -1 } });
    }
    const auto sideStart = static_cast<std::uint32_t> (m.vertices.size());
    for (int i = 0; i < segs; ++i)
    {
        const float a = twoPi * static_cast<float> (i) / static_cast<float> (segs);
        const float c = std::cos (a), s = std::sin (a);
        m.vertices.push_back ({ { c * radius, s * radius, hz, 0.0f }, { c, s, 0 } });
        m.vertices.push_back ({ { c * radius, s * radius, -hz, 0.0f }, { c, s, 0 } });
    }
    for (int i = 0; i < segs; ++i)
    {
        const auto next = static_cast<std::uint32_t> ((i + 1) % segs);
        const auto u = static_cast<std::uint32_t> (i);
        m.indices.insert (m.indices.end(), { topC, topStart + u, topStart + next });
        m.indices.insert (m.indices.end(), { botC, botStart + next, botStart + u });
        const auto s0 = sideStart + u * 2u;
        const auto s1 = sideStart + next * 2u;
        m.indices.insert (m.indices.end(), { s0, s0 + 1, s1 + 1, s0, s1 + 1, s1 });
    }
    return m;
}

#if defined(JUCE_MODULE_AVAILABLE_juce_graphics) && JUCE_MODULE_AVAILABLE_juce_graphics
inline void blitToJuceImage (const Framebuffer& fb, juce::Image& img)
{
    if (fb.width <= 0 || fb.height <= 0)
        return;
    if (! img.isValid() || img.getWidth() != fb.width || img.getHeight() != fb.height)
        img = juce::Image (juce::Image::ARGB, fb.width, fb.height, false);

    juce::Image::BitmapData dst (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < fb.height; ++y)
    {
        auto* row = reinterpret_cast<juce::PixelARGB*> (dst.getLinePointer (y));
        const std::uint8_t* src = fb.rgba.data()
                                  + static_cast<std::size_t> (y) * static_cast<std::size_t> (fb.width) * 4u;
        for (int x = 0; x < fb.width; ++x)
        {
            row[x].setARGB (src[3], src[0], src[1], src[2]);
            src += 4;
        }
    }
}
#endif

} // namespace j37::render::sw3d
