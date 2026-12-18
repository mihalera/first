// =============================================================================
//  Real-Time Cached 1-Point Perspective 3D PBR Raytraced Hardware Knob Renderer.
//
//  Implements genuine single-camera 3D faceplate perspective (as in Arturia's
//  3D-rendered instruments & FX): a single pinhole camera sits over the centre
//  of the plugin window, so every knob's tapered 18-flute anodized gunmetal
//  barrel, diamond-cut 45-degree titanium chamfer bevel, conical lathe-brushed
//  dished cap, recessed mounting well, and directional studio drop shadow
//  project naturally toward the centre of the screen.
//
//  Performance:
//    * Message-thread only (never touched by the audio callback).
//    * Each unique (sizePx, quantized_nx, quantized_ny, darkTheme) knob body
//      is raytraced ONCE at 3x supersampling (9 samples/pixel) and cached in
//      a bounded table (~11 small sprites -> 0.00 ms on subsequent frames).
//    * The rotating milled ivory indicator slot is projected analytically
//      through the exact same pinhole camera onto the outer cap AND folded
//      over the 45-degree chamfer bevel at 60 FPS with zero re-raytracing.
// =============================================================================
#pragma once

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
        float cz = 4.55f;
        float shiftX = 0.0f;
        float shiftY = 0.0f;

        static constexpr float kSpan = 1.38f;
        static constexpr float kHeight = 0.56f;
        static constexpr float kRFlange = 1.00f;
        static constexpr float kRBot = 0.93f;
        static constexpr float kRMid = 0.85f;
        static constexpr float kRTop = 0.74f;
        static constexpr float kZFlange = 0.085f;
        static constexpr float kZChamf = 0.465f;
        static constexpr float kZTop = kHeight;

        static CameraParams forScreenOffset (float nx, float ny) noexcept
        {
            CameraParams p {};
            p.cx = -juce::jlimit (-1.0f, 1.0f, nx) * 1.95f;
            p.cy = -juce::jlimit (-1.0f, 1.0f, ny) * 1.65f;
            p.cz = 4.55f;
            const float projRatio = kHeight / (p.cz - kHeight);
            // Centre visual silhouette midpoint cleanly inside the 270-deg LED ring
            p.shiftX = -p.cx * projRatio * 0.50f;
            p.shiftY = -p.cy * projRatio * 0.50f;
            return p;
        }

        juce::Point<float> projectToDest (float px, float py, float pz,
                                          juce::Rectangle<float> dest) const noexcept
        {
            const float denom = juce::jmax (0.05f, cz - pz);
            const float t = cz / denom;
            const float u = cx + (px - cx) * t + shiftX;
            const float v = cy + (py - cy) * t + shiftY;
            const float normX = (u + kSpan) / (2.0f * kSpan);
            const float normY = (v + kSpan) / (2.0f * kSpan);
            return { dest.getX() + normX * dest.getWidth(),
                     dest.getY() + normY * dest.getHeight() };
        }
    };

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

    inline juce::Image raytraceKnobBody (int sizePx, float nx, float ny, bool darkTheme)
    {
        const int clampedSize = juce::jlimit (24, 256, sizePx);
        constexpr int ss = 3;
        const int W = clampedSize * ss;
        const auto cam = CameraParams::forScreenOffset (nx, ny);

        std::vector<float> buf (static_cast<std::size_t> (W * W * 4), 0.0f);

        const float step = (2.0f * CameraParams::kSpan) / static_cast<float> (W - 1);

        auto norm3 = [] (float x, float y, float z) noexcept -> std::array<float, 3>
        {
            const float inv = 1.0f / std::sqrt (x * x + y * y + z * z);
            return { x * inv, y * inv, z * inv };
        };
        const auto L0 = norm3 (-0.38f, -0.76f, 0.82f); // Upper-left studio softbox key
        const auto L1 = norm3 (0.68f, 0.52f, 0.42f);   // Warm studio console bounce rim
        const auto L2 = norm3 (0.0f, -0.25f, 1.00f);   // Cool overhead fill

        const float themeLift = darkTheme ? 1.0f : 2.15f;

        for (int yi = 0; yi < W; ++yi)
        {
            const float V = -CameraParams::kSpan + static_cast<float> (yi) * step;
            for (int xi = 0; xi < W; ++xi)
            {
                const float U = -CameraParams::kSpan + static_cast<float> (xi) * step;

                float dx = (U - cam.shiftX) - cam.cx;
                float dy = (V - cam.shiftY) - cam.cy;
                float dz = -cam.cz;
                const float invLen = 1.0f / std::sqrt (dx * dx + dy * dy + dz * dz);
                dx *= invLen;
                dy *= invLen;
                dz *= invLen;

                float tBest = 1e9f;
                int partId = 0;

                // 1. Top dished lathe-brushed cap at z = kZTop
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

                // 2. 45-degree diamond-cut titanium chamfer bevel
                {
                    const float tCh = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                        CameraParams::kZChamf, CameraParams::kZTop,
                                                        CameraParams::kRMid, CameraParams::kRTop);
                    if (tCh < tBest)
                    {
                        tBest = tCh;
                        partId = 2;
                    }
                }

                // 3. Tapered 18-flute satin anodized barrel
                {
                    const float tBar = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                         CameraParams::kZFlange, CameraParams::kZChamf,
                                                         CameraParams::kRBot, CameraParams::kRMid);
                    if (tBar < tBest)
                    {
                        tBest = tBar;
                        partId = 3;
                    }
                }

                // 4. Machined base collar flange & shelf
                {
                    const float tFl = intersectFrustum (cam.cx, cam.cy, cam.cz, dx, dy, dz,
                                                        0.0f, CameraParams::kZFlange,
                                                        CameraParams::kRFlange, CameraParams::kRFlange);
                    if (tFl < tBest)
                    {
                        tBest = tFl;
                        partId = 4;
                    }
                    const float tFt = (CameraParams::kZFlange - cam.cz) / dz;
                    if (tFt > 0.0f && tFt < tBest)
                    {
                        const float hx = cam.cx + tFt * dx;
                        const float hy = cam.cy + tFt * dy;
                        if (hx * hx + hy * hy <= CameraParams::kRFlange * CameraParams::kRFlange)
                        {
                            tBest = tFt;
                            partId = 4;
                        }
                    }
                }

                const std::size_t idx = static_cast<std::size_t> ((yi * W + xi) * 4);
                if (partId == 0)
                {
                    // Faceplate z = 0: recessed mounting socket well + directional studio drop shadow
                    const float tPlane = -cam.cz / dz;
                    const float fx = cam.cx + tPlane * dx;
                    const float fy = cam.cy + tPlane * dy;
                    const float fr = std::hypot (fx, fy);

                    // Directional drop shadow cast down-right from upper-left key light
                    const float srDist = std::hypot (fx - 0.13f, fy - 0.18f);
                    const float shCast = juce::jlimit (
                        0.0f, 1.0f, 1.0f - (srDist - CameraParams::kRFlange * 0.78f) / 0.44f);
                    // Tight ambient-occlusion collar seated directly beneath the flange
                    const float shAo = juce::jlimit (
                        0.0f, 1.0f, 1.0f - (fr - CameraParams::kRFlange * 0.94f) / 0.16f);

                    const float shMul = darkTheme ? 1.0f : 0.36f;
                    const float shAlpha = juce::jmax (shCast * shCast * 0.74f, shAo * shAo * 0.86f) * shMul;

                    // Subtle recessed mounting socket bottom-right catchlight lip
                    const float lipDelta = (fr - CameraParams::kRFlange * 1.06f) / 0.032f;
                    const float lip = std::exp (-lipDelta * lipDelta);
                    const float lipDir = juce::jmax (0.0f, (fx * 0.45f + fy * 0.89f) / juce::jmax (fr, 1e-4f));
                    const float glint = darkTheme ? (lip * lipDir * 0.24f) : 0.0f;

                    if (glint > 0.04f)
                    {
                        buf[idx + 0] = glint * 0.85f;
                        buf[idx + 1] = glint * 0.92f;
                        buf[idx + 2] = glint;
                        buf[idx + 3] = juce::jlimit (0.0f, 1.0f, juce::jmax (shAlpha, glint));
                    }
                    else
                    {
                        buf[idx + 3] = shAlpha;
                    }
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

                float nxN = 0.0f;
                float nyN = 0.0f;
                float nzN = 1.0f;
                float fluteWave = 0.0f;
                float heightAo = 1.0f;

                if (partId == 1)
                {
                    // Gently concave dished top cap
                    const float capSlope = 0.095f * (pr / CameraParams::kRTop);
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
                    // 18 sculpted hardware grip flutes (bold & alias-free at 44..64 px)
                    constexpr float nFlutes = 18.0f;
                    fluteWave = std::sin (phi * nFlutes);
                    const float fluteDeriv = std::cos (phi * nFlutes) * 0.54f;
                    const float bSlope = (CameraParams::kRBot - CameraParams::kRMid)
                                         / (CameraParams::kZChamf - CameraParams::kZFlange);
                    nxN = rx - ry * fluteDeriv;
                    nyN = ry + rx * fluteDeriv;
                    nzN = bSlope;
                    const float hz = juce::jlimit (
                        0.0f, 1.0f,
                        (pz - CameraParams::kZFlange) / (CameraParams::kZChamf - CameraParams::kZFlange));
                    heightAo = 0.72f + 0.28f * hz;
                }
                else
                {
                    nxN = rx * 0.52f;
                    nyN = ry * 0.52f;
                    nzN = 0.854f;
                    heightAo = 0.78f;
                }

                const float invN = 1.0f / std::sqrt (nxN * nxN + nyN * nyN + nzN * nzN);
                nxN *= invN;
                nyN *= invN;
                nzN *= invN;

                const float vx = -dx;
                const float vy = -dy;
                const float vz = -dz;

                const float fluteAo = (partId == 3) ? (0.48f + 0.52f * (0.5f + 0.5f * fluteWave)) : 1.0f;
                const float lathe = (partId == 1) ? (0.94f + 0.06f * std::sin (pr * 72.0f)) : 1.0f;
                const float aniso = (partId == 1)
                                        ? (0.16f * std::pow (std::abs (std::cos (phi + 0.62f)), 3.2f)
                                           + 0.05f * std::pow (std::abs (std::cos (phi - 0.95f)), 4.0f))
                                        : 0.0f;

                float baseR = 0.11f, baseG = 0.125f, baseB = 0.15f;
                float shin = 34.0f, specS = 0.38f, diffS = 0.28f;
                if (partId == 2)
                {
                    // Diamond-cut gleaming titanium chamfer
                    baseR = 0.42f; baseG = 0.46f; baseB = 0.52f;
                    shin = 68.0f; specS = 0.94f; diffS = 0.48f;
                }
                else if (partId == 1)
                {
                    // Deep satin anodized gunmetal lathe-brushed cap
                    baseR = 0.095f; baseG = 0.108f; baseB = 0.130f;
                    shin = 26.0f; specS = 0.16f; diffS = 0.24f;
                }
                else if (partId == 3)
                {
                    // Deep obsidian 18-flute barrel with crisp metallic ridge highlights
                    baseR = 0.085f; baseG = 0.098f; baseB = 0.122f;
                    shin = 38.0f; specS = 0.54f; diffS = 0.34f;
                }

                const float ao = fluteAo * heightAo;
                float rCol = baseR * 0.34f * ao * lathe;
                float gCol = baseG * 0.34f * ao * lathe;
                float bCol = baseB * 0.34f * ao * lathe;

                auto addLight = [&] (const std::array<float, 3>& L,
                                     float lr, float lg, float lb,
                                     float shExp, float spStr, float dfStr, float aoMul) noexcept
                {
                    const float ndotl = juce::jmax (0.0f, nxN * L[0] + nyN * L[1] + nzN * L[2]);
                    float hx = L[0] + vx;
                    float hy = L[1] + vy;
                    float hz = L[2] + vz;
                    const float invH = 1.0f / std::sqrt (hx * hx + hy * hy + hz * hz);
                    hx *= invH; hy *= invH; hz *= invH;
                    const float ndoth = juce::jmax (0.0f, nxN * hx + nyN * hy + nzN * hz);
                    const float term = (ndotl * dfStr + std::pow (ndoth, shExp) * spStr) * aoMul;
                    rCol += term * lr;
                    gCol += term * lg;
                    bCol += term * lb;
                };

                addLight (L0, 0.97f, 0.99f, 1.00f, shin, specS, diffS, ao);
                addLight (L1, 0.42f, 0.34f, 0.28f, 18.0f, 0.14f, 0.16f, ao);
                addLight (L2, 0.32f, 0.38f, 0.48f, 14.0f, 0.08f, 0.11f, heightAo);

                rCol += aniso * 0.78f;
                gCol += aniso * 0.83f;
                bCol += aniso * 0.92f;

                if (partId == 2)
                {
                    const float fres = std::pow (1.0f - juce::jmax (0.0f, nxN * vx + nyN * vy + nzN * vz), 3.0f);
                    rCol += fres * 0.18f;
                    gCol += fres * 0.20f;
                    bCol += fres * 0.24f;
                }

                // Crisp machined shadow seam right inside the titanium chamfer
                if (partId == 1 && pr > CameraParams::kRTop * 0.925f)
                {
                    rCol *= 0.56f;
                    gCol *= 0.56f;
                    bCol *= 0.56f;
                }

                if (! darkTheme)
                {
                    rCol = juce::jlimit (0.0f, 1.0f, rCol * themeLift * 0.62f + 0.12f);
                    gCol = juce::jlimit (0.0f, 1.0f, gCol * themeLift * 0.62f + 0.13f);
                    bCol = juce::jlimit (0.0f, 1.0f, bCol * themeLift * 0.62f + 0.15f);
                }

                buf[idx + 0] = juce::jlimit (0.0f, 1.0f, rCol);
                buf[idx + 1] = juce::jlimit (0.0f, 1.0f, gCol);
                buf[idx + 2] = juce::jlimit (0.0f, 1.0f, bCol);
                buf[idx + 3] = 1.0f;
            }
        }

        // Smooth tent/Gaussian 3x3 filter ([1,2,1; 2,4,2; 1,2,1] / 16) for velvet-smooth AA
        static constexpr float kWeights[3][3] {
            { 1.0f / 16.0f, 2.0f / 16.0f, 1.0f / 16.0f },
            { 2.0f / 16.0f, 4.0f / 16.0f, 2.0f / 16.0f },
            { 1.0f / 16.0f, 2.0f / 16.0f, 1.0f / 16.0f }
        };
        juce::Image out (juce::Image::ARGB, clampedSize, clampedSize, true);
        juce::Image::BitmapData dst (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < clampedSize; ++y)
        {
            for (int x = 0; x < clampedSize; ++x)
            {
                float rSum = 0.0f, gSum = 0.0f, bSum = 0.0f, aSum = 0.0f;
                for (int dy = 0; dy < ss; ++dy)
                {
                    for (int dx = 0; dx < ss; ++dx)
                    {
                        const std::size_t si = static_cast<std::size_t> (((y * ss + dy) * W + (x * ss + dx)) * 4);
                        const float kw = kWeights[dy][dx];
                        const float wa = buf[si + 3] * kw;
                        rSum += buf[si + 0] * wa;
                        gSum += buf[si + 1] * wa;
                        bSum += buf[si + 2] * wa;
                        aSum += wa;
                    }
                }
                const float invA = aSum > 1e-5f ? (1.0f / aSum) : 0.0f;
                const auto r8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (rSum * invA * 255.0f)));
                const auto g8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (gSum * invA * 255.0f)));
                const auto b8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (bSum * invA * 255.0f)));
                const auto a8 = static_cast<juce::uint8> (juce::jlimit (0, 255, juce::roundToInt (aSum * 255.0f)));
                dst.setPixelColour (x, y, juce::Colour::fromRGBA (r8, g8, b8, a8));
            }
        }
        return out;
    }

    inline const juce::Image& getCachedKnobBody (int sizePx, float nx, float ny, bool darkTheme)
    {
        struct Entry
        {
            int sizePx = 0;
            int qx = 0;
            int qy = 0;
            bool dark = true;
            juce::Image img;
        };

        const int qSize = juce::jlimit (24, 256, ((sizePx + 1) / 2) * 2);
        const int qx = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, nx) * 10.0f);
        const int qy = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, ny) * 10.0f);

        static std::vector<Entry> cache;
        for (const auto& e : cache)
            if (e.sizePx == qSize && e.qx == qx && e.qy == qy && e.dark == darkTheme)
                return e.img;

        if (cache.size() >= 96)
            cache.erase (cache.begin());

        cache.push_back ({ qSize, qx, qy, darkTheme,
                           raytraceKnobBody (qSize, static_cast<float> (qx) * 0.1f,
                                             static_cast<float> (qy) * 0.1f, darkTheme) });
        return cache.back().img;
    }

    /** Projects a physical engraved studio-ivory indicator slot onto the outer
        half of the lathe-brushed cap AND folds it cleanly over the 45-degree
        chamfer bevel using the exact same 1-point perspective camera. */
    inline void draw3DIndicator (juce::Graphics& g,
                                 juce::Rectangle<float> spriteDest,
                                 float nx, float ny,
                                 float screenAngleRad,
                                 juce::Colour accent,
                                 bool enabled,
                                 bool hovered,
                                 bool isMini,
                                 bool darkTheme = true)
    {
        const auto cam = CameraParams::forScreenOffset (nx, ny);
        const float cosA = std::cos (screenAngleRad);
        const float sinA = std::sin (screenAngleRad);

        // Start cleanly outside the brushed center swirl (0.34 * R_TOP) -> cap rim -> 45-deg chamfer
        const auto p0 = cam.projectToDest (cosA * (CameraParams::kRTop * 0.34f),
                                           sinA * (CameraParams::kRTop * 0.34f),
                                           CameraParams::kZTop, spriteDest);
        const auto p1 = cam.projectToDest (cosA * CameraParams::kRTop,
                                           sinA * CameraParams::kRTop,
                                           CameraParams::kZTop, spriteDest);
        const auto p2 = cam.projectToDest (cosA * CameraParams::kRMid,
                                           sinA * CameraParams::kRMid,
                                           CameraParams::kZChamf, spriteDest);

        const float wCore = isMini ? 1.45f : 1.95f;

        // 1-sided directional engraved recess shadow (casts subtly down-right, zero cartoon outline)
        juce::Path shadowPath;
        shadowPath.startNewSubPath (p0.translated (0.65f, 0.85f));
        shadowPath.lineTo (p1.translated (0.65f, 0.85f));
        shadowPath.lineTo (p2.translated (0.65f, 0.85f));
        g.setColour (juce::Colours::black.withAlpha (0.58f));
        g.strokePath (shadowPath, juce::PathStrokeType (wCore + 0.55f,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));

        // Subtle luminous hover bloom only when actively hovered/dragged
        if (enabled && hovered)
        {
            juce::Path glowPath;
            glowPath.startNewSubPath (p0);
            glowPath.lineTo (p1);
            glowPath.lineTo (p2);
            g.setColour (accent.withAlpha (0.32f));
            g.strokePath (glowPath, juce::PathStrokeType (wCore + 1.6f,
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }

        // Crisp enamel inlay on flat cap face (dark titanium on light themes, ivory-white on dark themes)
        const auto baseCap = darkTheme ? juce::Colour (0xfff2f6fa) : juce::Colour (0xff1c222b);
        const auto capCol = enabled
                                ? (hovered ? accent.interpolatedWith (baseCap, 0.55f) : baseCap)
                                : juce::Colour (0xff788394);
        juce::Path capPath;
        capPath.startNewSubPath (p0);
        capPath.lineTo (p1);
        g.setColour (capCol.withAlpha (0.20f));
        g.strokePath (capPath, juce::PathStrokeType (wCore + 0.85f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
        g.setColour (capCol);
        g.strokePath (capPath, juce::PathStrokeType (wCore,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));

        // Shaded enamel inlay folding physically down over the 45-degree titanium chamfer
        juce::Path bevelPath;
        bevelPath.startNewSubPath (p1);
        bevelPath.lineTo (p2);
        g.setColour (capCol.darker (0.16f).withAlpha (0.94f));
        g.strokePath (bevelPath, juce::PathStrokeType (wCore * 0.92f,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
    }
}
