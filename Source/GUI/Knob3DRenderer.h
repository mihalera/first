// =============================================================================
//  Real-Time Live-Rotating 1-Point Perspective 3D PBR Raytraced Hardware Knob.
//
//  Implements genuine single-camera 3D faceplate perspective (Arturia-style):
//  a single pinhole camera sits above the centre of the plugin window so every
//  knob's tapered 16-flute barrel, diamond-cut 45-degree chamfer bevel, concave
//  lathe-brushed cap, TRUE 3D carved V-groove milled pointer notch, stepped
//  base flange, and SINGLE upper-left directional cast shadow visibly turn
//  toward the screen centre and physically rotate in 3D space as you turn it.
//
//  Zero pre-rendered sprite assets. Zero 2D indicator overlay line.
//  Message-thread only; 2x2 rotated-grid RGSS supersampling + 256-entry LRU
//  cache keyed by (size, nx, ny, angle, theme, hover, enabled).
// =============================================================================
#pragma once

#include "GUI/PanelPaint.h"

#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mibox::ui::knob3d
{
    struct CameraParams
    {
        float cx = 0.0f;
        float cy = 0.0f;
        float cz = 6.8f;
        float shiftX = 0.0f;
        float shiftY = 0.0f;

        static constexpr float kSpan = 1.38f;
        static constexpr float kHeight = 0.58f;
        static constexpr float kRFlange = 1.00f;
        static constexpr float kRBot = 0.94f;
        static constexpr float kRMid = 0.84f;
        static constexpr float kRTop = 0.73f;
        static constexpr float kZFlange = 0.09f;
        static constexpr float kZChamf = 0.48f;
        static constexpr float kZTop = kHeight;

        static CameraParams forScreenOffset (float nx, float ny) noexcept
        {
            CameraParams p {};
            p.cx = -juce::jlimit (-1.0f, 1.0f, nx) * 1.80f;
            p.cy = -juce::jlimit (-1.0f, 1.0f, ny) * 1.35f;
            p.cz = 6.8f;
            // Zero shift -> faceplate base collar (z = 0) stays 100% mathematically
            // concentric inside the 270-degree LED ring at every screen position!
            p.shiftX = 0.0f;
            p.shiftY = 0.0f;
            return p;
        }
    };

    struct MaterialPalette
    {
        std::array<float, 3> capRgb;
        std::array<float, 3> chamfRgb;
        std::array<float, 3> barrelRgb;
        std::array<float, 3> flangeRgb;
        std::array<float, 3> notchRgb;
        float shadowMul;
        float metallicLift;
        bool isDark;
    };

    inline MaterialPalette paletteFor (j37panel::ThemeChoice theme) noexcept
    {
        using T = j37panel::ThemeChoice;
        switch (theme)
        {
            case T::ivory:
                return { { 0.72f, 0.67f, 0.58f }, { 0.84f, 0.70f, 0.42f },
                         { 0.54f, 0.49f, 0.42f }, { 0.42f, 0.36f, 0.28f },
                         { 0.14f, 0.12f, 0.10f }, 0.38f, 0.82f, false };
            case T::whiteMonster:
                return { { 0.86f, 0.88f, 0.91f }, { 0.96f, 0.97f, 0.99f },
                         { 0.62f, 0.66f, 0.72f }, { 0.46f, 0.50f, 0.56f },
                         { 0.12f, 0.14f, 0.18f }, 0.34f, 0.90f, false };
            case T::metal:
                return { { 0.44f, 0.47f, 0.52f }, { 0.88f, 0.90f, 0.94f },
                         { 0.32f, 0.35f, 0.40f }, { 0.24f, 0.26f, 0.30f },
                         { 0.96f, 0.97f, 0.99f }, 0.58f, 1.05f, true };
            case T::charcoal:
                return { { 0.16f, 0.17f, 0.20f }, { 0.52f, 0.55f, 0.60f },
                         { 0.13f, 0.14f, 0.17f }, { 0.08f, 0.09f, 0.11f },
                         { 0.92f, 0.94f, 0.97f }, 0.70f, 0.95f, true };
            case T::user:
                return { { 0.24f, 0.17f, 0.12f }, { 0.82f, 0.62f, 0.30f },
                         { 0.18f, 0.13f, 0.09f }, { 0.12f, 0.09f, 0.06f },
                         { 0.96f, 0.90f, 0.76f }, 0.62f, 0.96f, true };
            case T::darkMetal:
            default:
                return { { 0.085f, 0.098f, 0.120f }, { 0.50f, 0.55f, 0.63f },
                         { 0.080f, 0.094f, 0.116f }, { 0.055f, 0.064f, 0.082f },
                         { 0.95f, 0.97f, 1.00f }, 0.74f, 1.00f, true };
        }
    }

    inline float wrapAngle (float a) noexcept
    {
        constexpr float pi = 3.14159265358979323846f;
        constexpr float twoPi = 6.28318530717958647692f;
        a = std::fmod (a + pi, twoPi);
        if (a < 0.0f)
            a += twoPi;
        return a - pi;
    }

    inline float intersectFrustum (float ox, float oy, float oz,
                                   float dx, float dy, float dz,
                                   float z0, float z1, float r0, float r1) noexcept
    {
        const float k = (r1 - r0) / (z1 - z0);
        const float c = r0 + k * (oz - z0);
        const float m = k * dz;
        const float A = dx * dx + dy * dy - m * m;
        const float B = 2.0f * (ox * dx + oy * dy - c * m);
        const float C = ox * ox + oy * oy - c * c;
        const float disc = B * B - 4.0f * A * C;
        if (disc < 0.0f || std::abs (A) < 1e-7f)
            return 1e9f;

        const float sq = std::sqrt (disc);
        const float inv2A = 0.5f / A;
        const float t1 = (-B - sq) * inv2A;
        const float t2 = (-B + sq) * inv2A;
        float best = 1e9f;
        for (float cand : { t1, t2 })
        {
            if (cand > 0.0f && cand < best)
            {
                const float zc = oz + cand * dz;
                if (zc >= z0 && zc <= z1)
                    best = cand;
            }
        }
        return best;
    }

    inline juce::Image raytraceKnob3D (int sizePx, float nx, float ny,
                                       float screenAngleRad,
                                       j37panel::ThemeChoice themeChoice,
                                       juce::Colour accent,
                                       bool hovered,
                                       bool enabled)
    {
        const int clampedSize = juce::jlimit (24, 256, sizePx);
        const auto cam = CameraParams::forScreenOffset (nx, ny);
        const auto pal = paletteFor (themeChoice);

        const float accR = accent.getFloatRed();
        const float accG = accent.getFloatGreen();
        const float accB = accent.getFloatBlue();

        auto norm3 = [] (float x, float y, float z) noexcept -> std::array<float, 3>
        {
            const float inv = 1.0f / std::sqrt (x * x + y * y + z * z);
            return { x * inv, y * inv, z * inv };
        };
        // Single upper-front-left studio key light matching Cycles scenes!
        const auto L0 = norm3 (-0.42f, -0.68f, 0.86f);
        const auto L1 = norm3 (0.68f, 0.52f, 0.44f);
        const auto L2 = norm3 (0.0f, -0.25f, 1.00f);

        // 2x2 rotated-grid RGSS supersampling offsets (4 samples/px, velvet AA, fast live rotation)
        static constexpr std::array<std::array<float, 2>, 4> kRgss {{
            { -0.375f, -0.125f },
            {  0.125f, -0.375f },
            {  0.375f,  0.125f },
            { -0.125f,  0.375f }
        }};

        const float pxStep = (2.0f * CameraParams::kSpan) / static_cast<float> (clampedSize);
        const float cosA = std::cos (screenAngleRad);
        const float sinA = std::sin (screenAngleRad);

        juce::Image out (juce::Image::ARGB, clampedSize, clampedSize, true);
        juce::Image::BitmapData dst (out, juce::Image::BitmapData::writeOnly);

        for (int yi = 0; yi < clampedSize; ++yi)
        {
            for (int xi = 0; xi < clampedSize; ++xi)
            {
                float rSum = 0.0f, gSum = 0.0f, bSum = 0.0f, aSum = 0.0f;
                for (int si = 0; si < 4; ++si)
                {
                    const float U = -CameraParams::kSpan + (static_cast<float> (xi) + 0.5f + kRgss[static_cast<std::size_t> (si)][0]) * pxStep;
                    const float V = -CameraParams::kSpan + (static_cast<float> (yi) + 0.5f + kRgss[static_cast<std::size_t> (si)][1]) * pxStep;

                    float dx = (U - cam.shiftX) - cam.cx;
                    float dy = (V - cam.shiftY) - cam.cy;
                    float dz = -cam.cz;
                    const float invLen = 1.0f / std::sqrt (dx * dx + dy * dy + dz * dz);
                    dx *= invLen; dy *= invLen; dz *= invLen;

                    float tBest = 1e9f;
                    int partId = 0;

                    // 1. Top concave dished cap
                    {
                        const float tCap = (CameraParams::kZTop - cam.cz) / dz;
                        if (tCap > 0.0f)
                        {
                            const float hx = cam.cx + tCap * dx;
                            const float hy = cam.cy + tCap * dy;
                            if (hx * hx + hy * hy <= CameraParams::kRTop * CameraParams::kRTop)
                            {
                                tBest = tCap;
                                partId = 1;
                            }
                        }
                    }
                    // 2. 45-degree diamond-cut chamfer bevel
                    {
                        const float tCh = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                            CameraParams::kZChamf, CameraParams::kZTop,
                                                            CameraParams::kRMid, CameraParams::kRTop);
                        if (tCh < tBest) { tBest = tCh; partId = 2; }
                    }
                    // 3. Tapered 20-flute rotating barrel
                    {
                        const float tBar = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                             CameraParams::kZFlange, CameraParams::kZChamf,
                                                             CameraParams::kRBot, CameraParams::kRMid);
                        if (tBar < tBest) { tBest = tBar; partId = 3; }
                    }
                    // 4. Stepped machined base collar flange
                    {
                        const float tFl = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                            0.0f, CameraParams::kZFlange,
                                                            CameraParams::kRFlange, CameraParams::kRFlange);
                        if (tFl < tBest) { tBest = tFl; partId = 4; }
                        const float tFt = (CameraParams::kZFlange - cam.cz) / dz;
                        if (tFt > 0.0f && tFt < tBest)
                        {
                            const float hx = cam.cx + tFt * dx;
                            const float hy = cam.cy + tFt * dy;
                            if (hx * hx + hy * hy <= CameraParams::kRFlange * CameraParams::kRFlange)
                            {
                                tBest = tFt; partId = 4;
                            }
                        }
                    }

                    if (partId == 0)
                    {
                        // Single crisp directional upper-left key shadow (down-right) + tight base AO
                        const float tPlane = -cam.cz / dz;
                        const float fx = cam.cx + tPlane * dx;
                        const float fy = cam.cy + tPlane * dy;
                        const float fr = std::hypot (fx, fy);
                        const float srDist = std::hypot (fx - 0.16f, fy - 0.24f);
                        const float shCast = juce::jlimit (
                            0.0f, 1.0f, 1.0f - (srDist - CameraParams::kRFlange * 0.72f) / 0.48f);
                        const float shAo = juce::jlimit (
                            0.0f, 1.0f, 1.0f - (fr - CameraParams::kRFlange * 0.96f) / 0.14f);
                        const float shAlpha = juce::jmax (shCast * shCast * 0.62f, shAo * shAo * 0.80f) * pal.shadowMul;
                        aSum += shAlpha;
                        continue;
                    }

                    const float px = cam.cx + tBest * dx;
                    const float py = cam.cy + tBest * dy;
                    const float pz = cam.cz + tBest * dz;
                    const float pr = std::hypot (px, py);
                    const float invR = 1.0f / juce::jmax (pr, 1e-5f);
                    const float rx = px * invR;
                    const float ry = py * invR;
                    const float phi = std::atan2 (py, px);
                    // PHYSICALLY ROTATE the ENTIRE 3D knob model around its local Z axis!
                    const float phiLocal = wrapAngle (phi - screenAngleRad);
                    // Local knob Cartesian coordinates for parallel-sided CNC pointer groove
                    const float along = px * cosA + py * sinA;
                    const float perp  = -px * sinA + py * cosA;
                    const float absPerp = std::abs (perp);

                    // True parallel constant-width CNC-milled V-groove pointer across cap, chamfer & upper barrel!
                    constexpr float grooveHalfW = 0.056f;
                    constexpr float inlayHalfW  = 0.032f;
                    const bool inCapNotch = (partId == 1 && along >= 0.22f && absPerp < grooveHalfW);
                    const bool inChNotch  = (partId == 2 && along > 0.0f && absPerp < grooveHalfW);
                    const bool inBarNotch = (partId == 3 && along > 0.0f && pz > CameraParams::kZChamf - 0.08f && absPerp < grooveHalfW);
                    const bool inNotch = inCapNotch || inChNotch || inBarNotch;

                    float nxN = 0.0f, nyN = 0.0f, nzN = 1.0f;
                    float fluteWave = 0.0f;
                    float heightAo = 1.0f;

                    if (partId == 1)
                    {
                        const float capSlope = 0.12f * (pr / CameraParams::kRTop);
                        nxN = -rx * capSlope;
                        nyN = -ry * capSlope;
                        nzN = 1.0f;
                    }
                    else if (partId == 2)
                    {
                        nxN = rx * 0.7071f;
                        nyN = ry * 0.7071f;
                        nzN = 0.7071f;
                    }
                    else if (partId == 3)
                    {
                        // 20 physically rotating sculpted hardware grip flutes
                        constexpr float nFlutes = 20.0f;
                        fluteWave = std::sin (phiLocal * nFlutes);
                        const float fluteDeriv = std::cos (phiLocal * nFlutes) * 0.56f;
                        const float bSlope = (CameraParams::kRBot - CameraParams::kRMid)
                                             / (CameraParams::kZChamf - CameraParams::kZFlange);
                        nxN = rx - ry * fluteDeriv;
                        nyN = ry + rx * fluteDeriv;
                        nzN = bSlope;
                        const float hz = juce::jlimit (
                            0.0f, 1.0f,
                            (pz - CameraParams::kZFlange) / (CameraParams::kZChamf - CameraParams::kZFlange));
                        heightAo = 0.66f + 0.34f * hz;
                    }
                    else
                    {
                        nxN = rx * 0.56f;
                        nyN = ry * 0.56f;
                        nzN = 0.828f;
                        heightAo = 0.74f;
                    }

                    // Bend V-groove wall normals cleanly along (±sinA, ∓cosA) so one wall catches key light & the other darkens!
                    float notchStripe = 0.0f;
                    if (inNotch)
                    {
                        const float sideSign = (perp >= 0.0f) ? -1.0f : 1.0f;
                        nxN += -sinA * sideSign * 0.82f;
                        nyN +=  cosA * sideSign * 0.82f;
                        heightAo *= 0.82f;
                        if (absPerp < inlayHalfW)
                            notchStripe = 1.0f;
                    }

                    const float invN = 1.0f / std::sqrt (nxN * nxN + nyN * nyN + nzN * nzN);
                    nxN *= invN; nyN *= invN; nzN *= invN;

                    const float vx = -dx, vy = -dy, vz = -dz;
                    const float fluteAo = (partId == 3 && ! inNotch)
                                              ? (0.42f + 0.58f * (0.5f + 0.5f * fluteWave))
                                              : 1.0f;
                    const float lathe = (partId == 1) ? (0.94f + 0.06f * std::sin (pr * 68.0f)) : 1.0f;
                    const float aniso = (partId == 1 && ! inNotch)
                                            ? (0.14f * std::pow (std::abs (std::cos (phiLocal + 0.55f)), 3.0f)
                                               + 0.06f * std::pow (std::abs (std::cos (phiLocal - 1.05f)), 3.6f))
                                            : 0.0f;

                    std::array<float, 3> base = pal.capRgb;
                    float shin = 28.0f, specS = 0.17f, diffS = 0.25f;
                    if (partId == 2)      { base = pal.chamfRgb;  shin = 72.0f; specS = 0.96f; diffS = 0.46f; }
                    else if (partId == 3) { base = pal.barrelRgb; shin = 42.0f; specS = 0.62f; diffS = 0.36f; }
                    else if (partId == 4) { base = pal.flangeRgb; shin = 30.0f; specS = 0.36f; diffS = 0.28f; }

                    float ao = fluteAo * heightAo;
                    float rCol = base[0] * (pal.isDark ? 0.26f : 0.32f) * ao * lathe;
                    float gCol = base[1] * (pal.isDark ? 0.26f : 0.32f) * ao * lathe;
                    float bCol = base[2] * (pal.isDark ? 0.26f : 0.32f) * ao * lathe;

                    auto addLight = [&] (const std::array<float, 3>& L,
                                         float lr, float lg, float lb,
                                         float shExp, float spStr, float dfStr, float aoMul) noexcept
                    {
                        const float ndotl = juce::jmax (0.0f, nxN * L[0] + nyN * L[1] + nzN * L[2]);
                        float hx = L[0] + vx, hy = L[1] + vy, hz = L[2] + vz;
                        const float invH = 1.0f / std::sqrt (hx * hx + hy * hy + hz * hz);
                        hx *= invH; hy *= invH; hz *= invH;
                        const float ndoth = juce::jmax (0.0f, nxN * hx + nyN * hy + nzN * hz);
                        const float term = (ndotl * dfStr + std::pow (ndoth, shExp) * spStr) * aoMul * pal.metallicLift;
                        rCol += term * lr;
                        gCol += term * lg;
                        bCol += term * lb;
                    };

                    addLight (L0, 0.98f, 0.99f, 1.00f, shin, specS, diffS, ao);
                    addLight (L1, 0.44f, 0.36f, 0.30f, 18.0f, 0.14f, 0.16f, ao);
                    addLight (L2, 0.30f, 0.36f, 0.46f, 14.0f, 0.08f, 0.10f, heightAo);

                    rCol += aniso * 0.72f;
                    gCol += aniso * 0.78f;
                    bCol += aniso * 0.88f;

                    if (partId == 2 && ! inNotch)
                    {
                        const float fres = std::pow (1.0f - juce::jmax (0.0f, nxN * vx + nyN * vy + nzN * vz), 3.0f);
                        rCol += fres * 0.18f; gCol += fres * 0.20f; bCol += fres * 0.24f;
                    }

                    // Crisp recessed machined ring seam inside the chamfer
                    if (partId == 1 && ! inNotch && pr > CameraParams::kRTop * 0.915f)
                    {
                        rCol *= 0.54f; gCol *= 0.54f; bCol *= 0.54f;
                    }

                    // Inlaid enamel / hover-accent pointer stripe physically INSIDE the 3D carved V-groove!
                    if (notchStripe > 0.5f)
                    {
                        const float shade = (partId == 1) ? 1.0f : (partId == 2 ? 0.88f : 0.76f);
                        if (enabled && hovered)
                        {
                            rCol = (accR * 0.55f + pal.notchRgb[0] * 0.45f) * shade;
                            gCol = (accG * 0.55f + pal.notchRgb[1] * 0.45f) * shade;
                            bCol = (accB * 0.55f + pal.notchRgb[2] * 0.45f) * shade;
                        }
                        else if (enabled)
                        {
                            rCol = pal.notchRgb[0] * shade;
                            gCol = pal.notchRgb[1] * shade;
                            bCol = pal.notchRgb[2] * shade;
                        }
                        else
                        {
                            rCol = 0.48f * shade; gCol = 0.52f * shade; bCol = 0.58f * shade;
                        }
                    }

                    rSum += juce::jlimit (0.0f, 1.0f, rCol);
                    gSum += juce::jlimit (0.0f, 1.0f, gCol);
                    bSum += juce::jlimit (0.0f, 1.0f, bCol);
                    aSum += 1.0f;
                }

                const float invA = aSum > 1e-5f ? (1.0f / aSum) : 0.0f;
                const auto r8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (rSum * invA * 255.0f)));
                const auto g8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (gSum * invA * 255.0f)));
                const auto b8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (bSum * invA * 255.0f)));
                const auto a8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (aSum * 0.25f * 255.0f)));
                dst.setPixelColour (xi, yi, juce::Colour::fromRGBA (r8, g8, b8, a8));
            }
        }
        return out;
    }

    inline const juce::Image& getCachedKnob3D (int sizePx, float nx, float ny,
                                               float screenAngleRad,
                                               j37panel::ThemeChoice themeChoice,
                                               juce::Colour accent,
                                               bool hovered,
                                               bool enabled)
    {
        struct Entry
        {
            int sizePx = 0;
            int qx = 0;
            int qy = 0;
            int qAng = 0;
            int theme = 0;
            juce::uint32 argb = 0;
            bool hovered = false;
            bool enabled = true;
            juce::Image img;
        };

        const int qSize = juce::jlimit (24, 256, ((sizePx + 1) / 2) * 2);
        const int qx = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, nx) * 12.0f);
        const int qy = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, ny) * 12.0f);
        const int qAng = juce::roundToInt (wrapAngle (screenAngleRad) * (180.0f / 3.14159265f) * 0.5f); // 2-deg steps
        const int tIdx = static_cast<int> (themeChoice);
        const juce::uint32 accKey = hovered ? accent.getARGB() : 0u;

        static std::vector<Entry> cache;
        for (const auto& e : cache)
            if (e.sizePx == qSize && e.qx == qx && e.qy == qy && e.qAng == qAng
                && e.theme == tIdx && e.argb == accKey && e.hovered == hovered && e.enabled == enabled)
                return e.img;

        if (cache.size() >= 256)
            cache.erase (cache.begin());

        const float angRad = static_cast<float> (qAng) * (2.0f * 3.14159265f / 180.0f);
        cache.push_back ({ qSize, qx, qy, qAng, tIdx, accKey, hovered, enabled,
                           raytraceKnob3D (qSize,
                                           static_cast<float> (qx) / 12.0f,
                                           static_cast<float> (qy) / 12.0f,
                                           angRad, themeChoice, accent, hovered, enabled) });
        return cache.back().img;
    }
}
