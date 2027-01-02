// =============================================================================
//  Mix Box V4 Unified Rack Strip + Single Pinned '+' + 'ALL' (P2, P7, §7).
//
//  Studio-grade module cards:
//    * Clean 01..10 slot index (or insert label), glowing status LED (click to
//      bypass ANY module), subtle top-right 'x' button (click to remove ANY
//      module), centered custom vector glyph for all 16 module kinds, accent
//      tint wash + 'IN PATH' badge on the active card, and tabular MIX %.
//    * Desktop: single scrollable horizontal card strip + ONE permanently
//      pinned '+' button and 'ALL' button docked on the right edge.
//    * Desktop 'ALL' expand mode: crisp multi-row wrap grid.
//    * Phone Portrait / Landscape: vertical touch-friendly list rows (>= 48 px
//      targets) with pinned thumb-zone '+ ADD MODULE' footer.
//    * Real pointer drag-and-drop reorder, arrow-key navigation, 'B' bypass,
//      'Delete'/'Backspace' remove, and 2 px WCAG 2.2 AA focus rings.
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "GUI/PanelContainers.h"
#include "GUI/PanelPaint.h"
#include "Graph/ChainModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace mibox::ui
{
    struct RackCardModel
    {
        ModuleKind kind = ModuleKind::tape;
        int instance = 0; // 0 = core container, 1..4 = insert instance
        InsertZone zone = InsertZone::mid;
        juce::String badge;
        juce::String title;
        float mixPercent = 100.0f;
        bool bypassed = false;
        bool isInsert = false;
        bool soloed = false;
        float activity01 = 0.0f;
        bool isGainReduction = false;
        juce::Colour accent { 0xff34d399 };
        juce::String statusNote; // optional e.g. "3 ON" for RACK active stage count
    };

    namespace detail
    {
        inline void drawModuleGlyph (juce::Graphics& g,
                                     ModuleKind kind,
                                     juce::Rectangle<float> box,
                                     juce::Colour accent,
                                     juce::Colour neutral,
                                     bool active,
                                     bool bypassed)
        {
            // Curated studio jewel-tone icons: each module keeps its own refined colour identity!
            const auto col = bypassed ? neutral.withAlpha (0.28f)
                                      : (active ? accent.brighter (0.18f)
                                                : accent.interpolatedWith (neutral, 0.28f).withAlpha (0.88f));
            const auto accentSoft = bypassed ? neutral.withAlpha (0.18f)
                                             : accent.withAlpha (active ? 0.96f : 0.78f);
            const float cx = box.getCentreX();
            const float cy = box.getCentreY();
            const float w = box.getWidth();
            const float h = box.getHeight();

            switch (kind)
            {
                case ModuleKind::preamp:
                {
                    // Clean gain-stage triangle amplifier symbol
                    const float tw = juce::jmin (w * 0.44f, h * 0.85f);
                    const float th = tw * 0.82f;
                    juce::Path tri;
                    tri.startNewSubPath (cx - tw * 0.5f, cy - th * 0.5f);
                    tri.lineTo (cx + tw * 0.5f, cy);
                    tri.lineTo (cx - tw * 0.5f, cy + th * 0.5f);
                    tri.closeSubPath();
                    g.setColour (col.withAlpha (active ? 0.16f : 0.08f));
                    g.fillPath (tri);
                    g.setColour (col);
                    g.strokePath (tri, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                             juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.drawLine (cx - tw * 0.82f, cy, cx - tw * 0.5f, cy, 1.3f);
                    g.drawLine (cx + tw * 0.5f, cy, cx + tw * 0.82f, cy, 1.3f);
                    break;
                }
                case ModuleKind::tape:
                {
                    // Unified precision technical line-art twin reels + lower tape path
                    const float r = juce::jmin (h * 0.42f, w * 0.19f);
                    const float dx = r * 1.38f;
                    const float ry = cy - 1.5f;
                    for (float side : { -1.0f, 1.0f })
                    {
                        const float rx = cx + side * dx;
                        g.setColour (col.withAlpha (active ? 0.14f : 0.06f));
                        g.fillEllipse (rx - r, ry - r, r * 2.0f, r * 2.0f);
                        g.setColour (col);
                        g.drawEllipse (rx - r, ry - r, r * 2.0f, r * 2.0f, 1.35f);
                        g.drawEllipse (rx - r * 0.32f, ry - r * 0.32f, r * 0.64f, r * 0.64f, 1.1f);
                        for (int k = 0; k < 3; ++k)
                        {
                            const float a = static_cast<float> (k) * 2.0944f - 0.52f;
                            juce::Path spoke;
                            spoke.startNewSubPath (rx + std::cos (a) * r * 0.34f, ry + std::sin (a) * r * 0.34f);
                            spoke.lineTo (rx + std::cos (a) * r * 0.90f, ry + std::sin (a) * r * 0.90f);
                            g.strokePath (spoke, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved,
                                                                       juce::PathStrokeType::rounded));
                        }
                    }
                    g.setColour (accentSoft);
                    g.drawLine (cx - dx, ry + r + 1.8f, cx + dx, ry + r + 1.8f, 1.35f);
                    g.drawRoundedRectangle (cx - 4.0f, ry + r - 0.5f, 8.0f, 3.6f, 1.2f, 1.1f);
                    break;
                }
                case ModuleKind::satValve:
                {
                    // Zero axis + clipped S-curve sine transfer
                    g.setColour (neutral.withAlpha (0.25f));
                    g.drawHorizontalLine (juce::roundToInt (cy), cx - w * 0.38f, cx + w * 0.38f);
                    juce::Path wave;
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float amp = h * 0.38f;
                    for (int i = 0; i <= 24; ++i)
                    {
                        const float t = static_cast<float> (i) / 24.0f;
                        const float px = x0 + t * span;
                        const float s = std::tanh (std::sin (t * juce::MathConstants<float>::twoPi) * 1.9f);
                        const float py = cy - s * amp;
                        if (i == 0) wave.startNewSubPath (px, py);
                        else wave.lineTo (px, py);
                    }
                    g.setColour (col);
                    g.strokePath (wave, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::delay:
                {
                    // Concentric echo arcs + trailing tap dots
                    const float ax = cx - w * 0.14f;
                    for (int k = 0; k < 3; ++k)
                    {
                        const float r = 4.0f + static_cast<float> (k) * 4.5f;
                        juce::Path arc;
                        arc.addCentredArc (ax, cy, r, r, 0.0f, 2.35f, 3.93f, true);
                        g.setColour (col.withAlpha (0.90f - static_cast<float> (k) * 0.22f));
                        g.strokePath (arc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved,
                                                                 juce::PathStrokeType::rounded));
                    }
                    for (int d = 0; d < 3; ++d)
                    {
                        const float dr = 2.6f - static_cast<float> (d) * 0.45f;
                        const float dx = cx + 2.0f + static_cast<float> (d) * 6.0f;
                        g.setColour (accentSoft.withAlpha (0.92f - static_cast<float> (d) * 0.24f));
                        g.fillEllipse (dx - dr, cy - dr, dr * 2.0f, dr * 2.0f);
                    }
                    break;
                }
                case ModuleKind::space:
                {
                    // 3D acoustic chamber wireframe
                    const float ow = juce::jmin (w * 0.56f, 34.0f);
                    const float oh = juce::jmin (h * 0.72f, 20.0f);
                    const auto outer = juce::Rectangle<float> (cx - ow * 0.5f, cy - oh * 0.5f, ow, oh);
                    const auto inner = outer.reduced (ow * 0.24f, oh * 0.24f);
                    g.setColour (accentSoft.withAlpha (0.20f));
                    g.fillRect (inner);
                    g.setColour (col);
                    g.drawRoundedRectangle (outer, 2.5f, 1.35f);
                    g.drawRoundedRectangle (inner, 1.5f, 1.15f);
                    juce::Path ribs;
                    ribs.startNewSubPath (outer.getX() + 1.0f, outer.getY() + 1.0f);
                    ribs.lineTo (inner.getX(), inner.getY());
                    ribs.startNewSubPath (outer.getRight() - 1.0f, outer.getY() + 1.0f);
                    ribs.lineTo (inner.getRight(), inner.getY());
                    ribs.startNewSubPath (outer.getX() + 1.0f, outer.getBottom() - 1.0f);
                    ribs.lineTo (inner.getX(), inner.getBottom());
                    ribs.startNewSubPath (outer.getRight() - 1.0f, outer.getBottom() - 1.0f);
                    ribs.lineTo (inner.getRight(), inner.getBottom());
                    g.strokePath (ribs, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::vinyl:
                {
                    // Vinyl disc grooves + center spindle label
                    const float r = juce::jmin (h * 0.44f, 12.0f);
                    g.setColour (col.withAlpha (0.22f));
                    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
                    g.setColour (col);
                    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.35f);
                    g.setColour (col.withAlpha (0.52f));
                    g.drawEllipse (cx - r * 0.68f, cy - r * 0.68f, r * 1.36f, r * 1.36f, 1.15f);
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - r * 0.30f, cy - r * 0.30f, r * 0.60f, r * 0.60f);
                    g.setColour (juce::Colour (0xff12171e));
                    g.fillEllipse (cx - 1.4f, cy - 1.4f, 2.8f, 2.8f);
                    break;
                }
                case ModuleKind::dynamics:
                case ModuleKind::insertComp:
                {
                    // Compression knee transfer graph
                    const float sz = juce::jmin (w * 0.56f, h * 0.78f);
                    const auto boxR = juce::Rectangle<float> (cx - sz * 0.5f, cy - sz * 0.5f, sz, sz);
                    g.setColour (neutral.withAlpha (0.24f));
                    juce::Path refLine;
                    refLine.startNewSubPath (boxR.getX(), boxR.getBottom());
                    refLine.lineTo (boxR.getRight(), boxR.getY());
                    g.strokePath (refLine, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved,
                                                                 juce::PathStrokeType::rounded));
                    juce::Path knee;
                    knee.startNewSubPath (boxR.getX(), boxR.getBottom());
                    knee.lineTo (boxR.getX() + sz * 0.48f, boxR.getY() + sz * 0.48f);
                    knee.quadraticTo (boxR.getX() + sz * 0.62f, boxR.getY() + sz * 0.34f,
                                      boxR.getRight(), boxR.getY() + sz * 0.28f);
                    g.setColour (col);
                    g.strokePath (knee, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.fillEllipse (boxR.getX() + sz * 0.48f - 2.2f, boxR.getY() + sz * 0.48f - 2.2f, 4.4f, 4.4f);
                    break;
                }
                case ModuleKind::rider:
                {
                    // Vertical studio volume fader + horizontal auto-loudness target mark
                    const float trackX = cx;
                    const float topY = cy - h * 0.40f;
                    const float botY = cy + h * 0.40f;
                    g.setColour (neutral.withAlpha (0.32f));
                    g.drawLine (trackX, topY, trackX, botY, 1.8f);
                    g.setColour (accentSoft.withAlpha (0.85f));
                    g.drawLine (cx - w * 0.28f, cy - h * 0.14f, cx + w * 0.28f, cy - h * 0.14f, 1.15f);
                    const auto cap = juce::Rectangle<float> (cx - 6.0f, cy + h * 0.04f - 3.0f, 12.0f, 6.0f);
                    g.setColour (col);
                    g.fillRoundedRectangle (cap, 1.8f);
                    g.setColour (juce::Colour (0xff12171e));
                    g.drawLine (cap.getX() + 2.0f, cap.getCentreY(), cap.getRight() - 2.0f, cap.getCentreY(), 1.0f);
                    break;
                }
                case ModuleKind::cleanup:
                {
                    // Clean filtered wave + shield/sweep bars representing audio restoration
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float amp = h * 0.30f;
                    g.setColour (neutral.withAlpha (0.28f));
                    g.drawLine (x0, cy, x0 + span, cy, 1.0f);
                    juce::Path clean;
                    clean.startNewSubPath (x0, cy);
                    clean.lineTo (x0 + span * 0.22f, cy - amp * 0.9f);
                    clean.lineTo (x0 + span * 0.44f, cy + amp * 0.7f);
                    clean.lineTo (x0 + span * 0.66f, cy - amp * 0.35f);
                    clean.lineTo (x0 + span, cy);
                    g.setColour (col);
                    g.strokePath (clean, juce::PathStrokeType (1.65f, juce::PathStrokeType::curved,
                                                                juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.fillEllipse (x0 + span * 0.78f - 2.0f, cy - amp * 0.70f - 2.0f, 4.0f, 4.0f);
                    break;
                }
                case ModuleKind::limiter:
                {
                    // Brickwall ceiling line + clamped peak wave + GR chevron
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float ceilY = cy - h * 0.22f;
                    g.setColour (accentSoft.withAlpha (0.9f));
                    g.drawLine (x0, ceilY, x0 + span, ceilY, 1.8f);
                    juce::Path wave;
                    wave.startNewSubPath (x0, cy + h * 0.24f);
                    wave.lineTo (x0 + span * 0.20f, ceilY + 1.0f);
                    wave.lineTo (x0 + span * 0.46f, ceilY + 1.0f);
                    wave.lineTo (x0 + span * 0.68f, cy + h * 0.20f);
                    wave.lineTo (x0 + span, cy + h * 0.04f);
                    g.setColour (col);
                    g.strokePath (wave, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
                    juce::Path chev;
                    chev.startNewSubPath (cx - 3.5f, ceilY - 6.5f);
                    chev.lineTo (cx, ceilY - 2.5f);
                    chev.lineTo (cx + 3.5f, ceilY - 6.5f);
                    g.setColour (col);
                    g.strokePath (chev, juce::PathStrokeType (1.3f, juce::PathStrokeType::mitered,
                                                               juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::clipper:
                {
                    // Clipped bipolar S-curve transfer shape + knee marker dot
                    const float x0 = cx - w * 0.34f;
                    const float span = w * 0.68f;
                    const float amp = h * 0.28f;
                    g.setColour (neutral.withAlpha (0.24f));
                    g.drawLine (x0, cy, x0 + span, cy, 0.9f);
                    g.drawLine (cx, cy - h * 0.36f, cx, cy + h * 0.36f, 0.9f);
                    juce::Path curve;
                    curve.startNewSubPath (x0, cy + amp);
                    curve.lineTo (x0 + span * 0.26f, cy + amp);
                    curve.quadraticTo (x0 + span * 0.38f, cy + amp, cx, cy);
                    curve.quadraticTo (x0 + span * 0.62f, cy - amp, x0 + span * 0.74f, cy - amp);
                    curve.lineTo (x0 + span, cy - amp);
                    g.setColour (col);
                    g.strokePath (curve, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved,
                                                                juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.fillEllipse (x0 + span * 0.74f - 2.2f, cy - amp - 2.2f, 4.4f, 4.4f);
                    break;
                }
                case ModuleKind::subfund:
                {
                    // Deep subharmonic octave staircase wave
                    const float x0 = cx - w * 0.34f;
                    const float span = w * 0.68f;
                    juce::Path p;
                    for (int i = 0; i <= 24; ++i)
                    {
                        const float t = static_cast<float> (i) / 24.0f;
                        const float y = cy - h * 0.28f * std::sin (t * 6.2831853f)
                                        + h * 0.09f * std::sin (t * 12.56637f);
                        if (i == 0) p.startNewSubPath (x0 + t * span, y);
                        else p.lineTo (x0 + t * span, y);
                    }
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::antiResonant:
                {
                    // Dynamic resonance notch dips below baseline (Soothe-style)
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float baseY = cy - h * 0.18f;
                    g.setColour (neutral.withAlpha (0.28f));
                    g.drawLine (x0, baseY, x0 + span, baseY, 0.9f);
                    juce::Path p;
                    p.startNewSubPath (x0, baseY);
                    p.lineTo (x0 + span * 0.24f, baseY);
                    p.quadraticTo (x0 + span * 0.31f, cy + h * 0.34f, x0 + span * 0.38f, baseY);
                    p.lineTo (x0 + span * 0.56f, baseY);
                    p.quadraticTo (x0 + span * 0.66f, cy + h * 0.24f, x0 + span * 0.76f, baseY);
                    p.lineTo (x0 + span, baseY);
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::gate:
                {
                    // Gate transfer knee with vertical threshold line and muted floor
                    const float x0 = cx - w * 0.34f;
                    const float span = w * 0.68f;
                    const float yTop = cy - h * 0.30f;
                    const float yBot = cy + h * 0.30f;
                    const float kneeX = x0 + span * 0.48f;
                    g.setColour (neutral.withAlpha (0.28f));
                    g.drawLine (kneeX, yTop - 1.5f, kneeX, yBot + 1.5f, 1.0f);
                    juce::Path p;
                    p.startNewSubPath (x0, yBot);
                    p.lineTo (kneeX, yBot);
                    p.lineTo (kneeX, cy);
                    p.lineTo (x0 + span, yTop);
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.65f, juce::PathStrokeType::mitered,
                                                           juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.fillEllipse (kneeX - 2.2f, cy - 2.2f, 4.4f, 4.4f);
                    break;
                }
                case ModuleKind::utility:
                {
                    // Balanced stereo gain / pan slider crossbar
                    const float x0 = cx - w * 0.34f;
                    const float x1 = cx + w * 0.34f;
                    const float yA = cy - h * 0.18f;
                    const float yB = cy + h * 0.18f;
                    g.setColour (neutral.withAlpha (0.45f));
                    g.drawLine (x0, yA, x1, yA, 1.2f);
                    g.drawLine (x0, yB, x1, yB, 1.2f);
                    g.setColour (col);
                    g.fillEllipse (cx + w * 0.08f - 2.6f, yA - 2.6f, 5.2f, 5.2f);
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - w * 0.12f - 2.6f, yB - 2.6f, 5.2f, 5.2f);
                    g.setColour (neutral.withAlpha (0.28f));
                    g.drawLine (cx, yA - 4.0f, cx, yB + 4.0f, 1.0f);
                    break;
                }
                case ModuleKind::stereoControl:
                {
                    // Concentric stereo field arcs (vectorscope diamond/width)
                    const float rx = w * 0.34f;
                    const float ry = h * 0.30f;
                    g.setColour (neutral.withAlpha (0.26f));
                    g.drawLine (cx - rx, cy, cx + rx, cy, 0.9f);
                    g.drawLine (cx, cy - ry, cx, cy + ry, 0.9f);
                    g.setColour (col);
                    g.drawEllipse (cx - rx, cy - ry * 0.72f, rx * 2.0f, ry * 1.44f, 1.4f);
                    g.setColour (accentSoft);
                    g.drawEllipse (cx - rx * 0.45f, cy - ry * 0.45f, rx * 0.90f, ry * 0.90f, 1.2f);
                    g.fillEllipse (cx - 1.8f, cy - 1.8f, 3.6f, 3.6f);
                    break;
                }
                case ModuleKind::exciter:
                {
                    // Rising harmonic air burst bars
                    g.setColour (col);
                    for (int i = 0; i < 4; ++i)
                    {
                        const float x = cx - w * 0.28f + static_cast<float> (i) * (w * 0.19f);
                        const float bh = h * (0.20f + 0.15f * static_cast<float> (i));
                        g.drawLine (x, cy + h * 0.28f, x, cy + h * 0.28f - bh, 1.7f);
                    }
                    g.setColour (accentSoft);
                    g.fillEllipse (cx + w * 0.26f, cy - h * 0.28f, 3.0f, 3.0f);
                    break;
                }
                case ModuleKind::unmask:
                {
                    // Carved frequency window with dynamic dip bars
                    g.setColour (col);
                    g.drawLine (cx - w * 0.36f, cy - h * 0.24f, cx + w * 0.36f, cy - h * 0.24f, 1.2f);
                    for (int i = 0; i < 4; ++i)
                    {
                        const float x = cx - w * 0.24f + static_cast<float> (i) * (w * 0.16f);
                        const float d = (i == 1 || i == 2) ? h * 0.44f : h * 0.18f;
                        g.drawLine (x, cy - h * 0.24f, x, cy - h * 0.24f + d, 1.8f);
                    }
                    break;
                }
                case ModuleKind::vocalVoices:
                {
                    // Center lead dot flanked by twin harmony voice arcs
                    g.setColour (col);
                    g.fillEllipse (cx - 2.4f, cy - 2.4f, 4.8f, 4.8f);
                    g.setColour (accentSoft);
                    g.drawEllipse (cx - w * 0.34f, cy - h * 0.28f, w * 0.68f, h * 0.56f, 1.2f);
                    g.fillEllipse (cx - w * 0.28f - 1.6f, cy - 1.6f, 3.2f, 3.2f);
                    g.fillEllipse (cx + w * 0.28f - 1.6f, cy - 1.6f, 3.2f, 3.2f);
                    break;
                }
                case ModuleKind::masterAutoEq:
                {
                    // Vertical target bars crossed by a smooth matching EQ curve
                    g.setColour (accentSoft.withAlpha (0.55f));
                    for (int i = 0; i < 5; ++i)
                    {
                        const float x = cx - w * 0.30f + static_cast<float> (i) * (w * 0.15f);
                        const float bh = h * (0.16f + 0.11f * static_cast<float> ((i * 3) % 4));
                        g.drawLine (x, cy + h * 0.28f, x, cy + h * 0.28f - bh, 1.4f);
                    }
                    juce::Path matchCurve;
                    matchCurve.startNewSubPath (cx - w * 0.36f, cy + h * 0.08f);
                    matchCurve.cubicTo (cx - w * 0.16f, cy - h * 0.24f,
                                        cx + w * 0.12f, cy + h * 0.22f,
                                        cx + w * 0.36f, cy - h * 0.14f);
                    g.setColour (col);
                    g.strokePath (matchCurve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved,
                                                                    juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxChorus:
                {
                    // Dual offset sine waves representing quadrature chorus
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float amp = h * 0.30f;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float ph = ch == 0 ? 0.0f : 1.05f;
                        juce::Path p;
                        for (int i = 0; i <= 20; ++i)
                        {
                            const float u = static_cast<float> (i) / 20.0f;
                            const float px = x0 + u * span;
                            const float py = cy - std::sin (u * juce::MathConstants<float>::twoPi + ph) * amp;
                            if (i == 0) p.startNewSubPath (px, py);
                            else p.lineTo (px, py);
                        }
                        g.setColour (ch == 0 ? col : accentSoft.withAlpha (0.72f));
                        g.strokePath (p, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved,
                                                                   juce::PathStrokeType::rounded));
                    }
                    break;
                }
                case ModuleKind::fxFlanger:
                {
                    // Swept comb interference arcs
                    const float x0 = cx - w * 0.34f;
                    const float span = w * 0.68f;
                    juce::Path p;
                    for (int i = 0; i <= 24; ++i)
                    {
                        const float u = static_cast<float> (i) / 24.0f;
                        const float px = x0 + u * span;
                        const float py = cy + h * 0.25f - std::abs (std::sin (u * juce::MathConstants<float>::pi * 3.0f)) * h * 0.52f;
                        if (i == 0) p.startNewSubPath (px, py);
                        else p.lineTo (px, py);
                    }
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxPhaser:
                {
                    // Staggered phase-shift notch arcs
                    const float r = juce::jmin (w * 0.22f, h * 0.36f);
                    for (int k = 0; k < 2; ++k)
                    {
                        const float dx = (k == 0 ? -r * 0.55f : r * 0.55f);
                        g.setColour (k == 0 ? col : accentSoft.withAlpha (0.80f));
                        g.drawEllipse (cx + dx - r, cy - r, r * 2.0f, r * 2.0f, 1.35f);
                    }
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - 1.8f, cy - 1.8f, 3.6f, 3.6f);
                    break;
                }
                case ModuleKind::fxTremolo:
                {
                    // Amplitude-modulated envelope diamond wave
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    juce::Path p;
                    for (int i = 0; i <= 24; ++i)
                    {
                        const float u = static_cast<float> (i) / 24.0f;
                        const float env = 0.22f + 0.78f * (0.5f - 0.5f * std::cos (u * juce::MathConstants<float>::twoPi * 2.0f));
                        const float s = std::sin (u * juce::MathConstants<float>::twoPi * 6.0f) * env;
                        const float px = x0 + u * span;
                        const float py = cy - s * h * 0.36f;
                        if (i == 0) p.startNewSubPath (px, py);
                        else p.lineTo (px, py);
                    }
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxVibrato:
                {
                    // Frequency-chirp sine wave (varying pitch)
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    juce::Path p;
                    float ph = 0.0f;
                    for (int i = 0; i <= 28; ++i)
                    {
                        const float u = static_cast<float> (i) / 28.0f;
                        ph += 0.35f + 0.55f * (0.5f + 0.5f * std::sin (u * juce::MathConstants<float>::twoPi));
                        const float px = x0 + u * span;
                        const float py = cy - std::sin (ph) * h * 0.32f;
                        if (i == 0) p.startNewSubPath (px, py);
                        else p.lineTo (px, py);
                    }
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxRotary:
                {
                    // Spinning Doppler horn arcs around hub
                    const float r = juce::jmin (w * 0.24f, h * 0.38f);
                    for (int k = 0; k < 2; ++k)
                    {
                        const float start = k == 0 ? 0.3f : 3.44f;
                        juce::Path arc;
                        arc.addCentredArc (cx, cy, r, r, 0.0f, start, start + 1.85f, true);
                        g.setColour (k == 0 ? col : accentSoft);
                        g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                                   juce::PathStrokeType::rounded));
                    }
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - 2.3f, cy - 2.3f, 4.6f, 4.6f);
                    break;
                }
                case ModuleKind::fxWah:
                {
                    // Resonant bandpass peak
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    juce::Path p;
                    p.startNewSubPath (x0, cy + h * 0.26f);
                    p.cubicTo (x0 + span * 0.28f, cy + h * 0.24f, x0 + span * 0.36f, cy - h * 0.38f, cx, cy - h * 0.38f);
                    p.cubicTo (x0 + span * 0.64f, cy - h * 0.38f, x0 + span * 0.72f, cy + h * 0.24f, x0 + span, cy + h * 0.26f);
                    g.setColour (accentSoft.withAlpha (0.18f));
                    g.fillPath (p);
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxComb:
                {
                    // Vertical harmonic comb teeth
                    const int teeth = 5;
                    const float span = juce::jmin (w * 0.56f, 28.0f);
                    const float x0 = cx - span * 0.5f;
                    const float baseY = cy + h * 0.28f;
                    g.setColour (neutral.withAlpha (0.35f));
                    g.drawHorizontalLine (juce::roundToInt (baseY), x0 - 2.0f, x0 + span + 2.0f);
                    for (int i = 0; i < teeth; ++i)
                    {
                        const float tx = x0 + span * static_cast<float> (i) / static_cast<float> (teeth - 1);
                        const float th = h * (0.58f - 0.06f * static_cast<float> (i));
                        g.setColour (i % 2 == 0 ? col : accentSoft);
                        g.drawLine (tx, baseY, tx, baseY - th, 1.55f);
                    }
                    break;
                }
                case ModuleKind::fxFormant:
                {
                    // Triple vowel formant peaks
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float baseY = cy + h * 0.26f;
                    juce::Path p;
                    p.startNewSubPath (x0, baseY);
                    p.quadraticTo (x0 + span * 0.18f, baseY - h * 0.58f, x0 + span * 0.34f, baseY - h * 0.08f);
                    p.quadraticTo (x0 + span * 0.50f, baseY - h * 0.68f, x0 + span * 0.66f, baseY - h * 0.10f);
                    p.quadraticTo (x0 + span * 0.82f, baseY - h * 0.44f, x0 + span, baseY);
                    g.setColour (col);
                    g.strokePath (p, juce::PathStrokeType (1.55f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::fxSpectral:
                {
                    // 7-band spectral gate bar graph with threshold line
                    constexpr float heights[7] { 0.32f, 0.72f, 0.46f, 0.86f, 0.54f, 0.28f, 0.62f };
                    const float span = juce::jmin (w * 0.62f, 32.0f);
                    const float bw = span / 9.0f;
                    const float x0 = cx - span * 0.5f;
                    const float baseY = cy + h * 0.32f;
                    for (int i = 0; i < 7; ++i)
                    {
                        const float bh = h * 0.64f * heights[i];
                        const bool open = heights[i] > 0.40f;
                        g.setColour (open ? col : neutral.withAlpha (0.30f));
                        g.fillRoundedRectangle (x0 + static_cast<float> (i) * (span / 7.0f), baseY - bh, bw, bh, 1.0f);
                    }
                    g.setColour (accentSoft.withAlpha (0.8f));
                    g.drawHorizontalLine (juce::roundToInt (baseY - h * 0.64f * 0.40f), x0 - 2.0f, x0 + span + 2.0f);
                    break;
                }
                case ModuleKind::fxCrusher:
                {
                    // Quantized staircase waveform
                    const float x0 = cx - w * 0.34f;
                    const float span = w * 0.68f;
                    const float amp = h * 0.34f;
                    juce::Path step;
                    constexpr float levels[6] { 0.2f, 0.9f, 0.4f, -0.8f, -0.3f, 0.2f };
                    const float seg = span / 5.0f;
                    step.startNewSubPath (x0, cy - levels[0] * amp);
                    for (int i = 1; i < 6; ++i)
                    {
                        const float sx = x0 + static_cast<float> (i) * seg;
                        step.lineTo (sx, cy - levels[i - 1] * amp);
                        step.lineTo (sx, cy - levels[i] * amp);
                    }
                    g.setColour (col);
                    g.strokePath (step, juce::PathStrokeType (1.55f));
                    break;
                }
                case ModuleKind::fxRingMod:
                {
                    // Intersecting dual modulation rings
                    const float r = juce::jmin (w * 0.20f, h * 0.34f);
                    g.setColour (col);
                    g.drawEllipse (cx - r * 1.45f, cy - r, r * 2.0f, r * 2.0f, 1.45f);
                    g.setColour (accentSoft);
                    g.drawEllipse (cx - r * 0.55f, cy - r, r * 2.0f, r * 2.0f, 1.45f);
                    break;
                }
                case ModuleKind::fxPitch:
                {
                    // Up/down pitch shift arrows
                    const float hh = juce::jmin (h * 0.36f, 9.0f);
                    const float off = 6.5f;
                    juce::Path up, down;
                    up.startNewSubPath (cx - off - 4.0f, cy + 1.5f);
                    up.lineTo (cx - off, cy - hh);
                    up.lineTo (cx - off + 4.0f, cy + 1.5f);
                    down.startNewSubPath (cx + off - 4.0f, cy - 1.5f);
                    down.lineTo (cx + off, cy + hh);
                    down.lineTo (cx + off + 4.0f, cy - 1.5f);
                    g.setColour (col);
                    g.strokePath (up, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                                juce::PathStrokeType::rounded));
                    g.setColour (accentSoft);
                    g.strokePath (down, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                                  juce::PathStrokeType::rounded));
                    g.drawLine (cx - off, cy - hh, cx - off, cy + hh * 0.85f, 1.35f);
                    g.drawLine (cx + off, cy + hh, cx + off, cy - hh * 0.85f, 1.35f);
                    break;
                }
                case ModuleKind::fxVocoder:
                {
                    // Symmetric speech-band vocoder bars
                    constexpr float levels[7] { 0.25f, 0.55f, 0.90f, 0.65f, 0.82f, 0.45f, 0.22f };
                    const float span = juce::jmin (w * 0.62f, 32.0f);
                    const float bw = span / 10.5f;
                    const float x0 = cx - span * 0.5f;
                    for (int i = 0; i < 7; ++i)
                    {
                        const float bh = h * 0.72f * levels[i];
                        g.setColour (i % 2 == 0 ? col : accentSoft);
                        g.fillRoundedRectangle (x0 + static_cast<float> (i) * (span / 7.0f), cy - bh * 0.5f, bw, bh, 1.2f);
                    }
                    break;
                }
                case ModuleKind::fxGranular:
                {
                    // Floating grain cloud dots + soft halo
                    constexpr float gx[7] { -0.32f, -0.14f, 0.04f, 0.24f, -0.22f, 0.14f, 0.34f };
                    constexpr float gy[7] { -0.18f, 0.20f, -0.26f, 0.16f, 0.08f, -0.04f, -0.20f };
                    constexpr float gr[7] { 2.4f, 3.1f, 2.2f, 2.9f, 1.8f, 2.6f, 1.9f };
                    for (int i = 0; i < 7; ++i)
                    {
                        const float px = cx + gx[i] * w;
                        const float py = cy + gy[i] * h;
                        g.setColour ((i % 2 == 0 ? col : accentSoft).withAlpha (0.85f));
                        g.fillEllipse (px - gr[i], py - gr[i], gr[i] * 2.0f, gr[i] * 2.0f);
                    }
                    break;
                }
                case ModuleKind::autotune:
                {
                    // Stepped pitch-quantization guide + target note dot
                    const float sw = juce::jmin (w * 0.62f, 36.0f);
                    const float sh = juce::jmin (h * 0.65f, 16.0f);
                    juce::Path step;
                    step.startNewSubPath (cx - sw * 0.5f, cy + sh * 0.35f);
                    step.lineTo (cx - sw * 0.16f, cy + sh * 0.35f);
                    step.lineTo (cx - sw * 0.16f, cy - sh * 0.35f);
                    step.lineTo (cx + sw * 0.22f, cy - sh * 0.35f);
                    step.lineTo (cx + sw * 0.22f, cy + sh * 0.05f);
                    step.lineTo (cx + sw * 0.5f, cy + sh * 0.05f);
                    g.setColour (col);
                    g.strokePath (step, juce::PathStrokeType (1.5f));
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - sw * 0.16f - 2.3f, cy - sh * 0.35f - 2.3f, 4.6f, 4.6f);
                    break;
                }
                case ModuleKind::diBox:
                {
                    // Balanced DI transformer coils with core bars
                    const float r = juce::jmin (h * 0.22f, w * 0.09f);
                    g.setColour (col);
                    for (int i = 0; i < 3; ++i)
                    {
                        const float dy = (static_cast<float> (i) - 1.0f) * r * 1.45f;
                        g.drawEllipse (cx - r * 2.6f, cy + dy - r * 0.7f, r * 1.8f, r * 1.4f, 1.2f);
                        g.drawEllipse (cx + r * 0.8f, cy + dy - r * 0.7f, r * 1.8f, r * 1.4f, 1.2f);
                    }
                    g.setColour (accentSoft);
                    g.drawLine (cx - r * 0.25f, cy - r * 2.1f, cx - r * 0.25f, cy + r * 2.1f, 1.3f);
                    g.drawLine (cx + r * 0.25f, cy - r * 2.1f, cx + r * 0.25f, cy + r * 2.1f, 1.3f);
                    break;
                }
                case ModuleKind::insertEq:
                {
                    // Multi-band EQ curve with subtle under-fill
                    const float ew = juce::jmin (w * 0.74f, 76.0f);
                    const float x0 = cx - ew * 0.5f;
                    g.setColour (neutral.withAlpha (0.22f));
                    g.drawHorizontalLine (juce::roundToInt (cy + 2.0f), x0, x0 + ew);
                    juce::Path curve;
                    curve.startNewSubPath (x0, cy + 5.0f);
                    curve.cubicTo (x0 + ew * 0.18f, cy - 5.0f, x0 + ew * 0.34f, cy - 4.0f, x0 + ew * 0.48f, cy + 1.0f);
                    curve.cubicTo (x0 + ew * 0.64f, cy + 5.0f, x0 + ew * 0.76f, cy - 8.0f, x0 + ew, cy - 3.0f);
                    juce::Path fill (curve);
                    fill.lineTo (x0 + ew, cy + 9.0f);
                    fill.lineTo (x0, cy + 9.0f);
                    fill.closeSubPath();
                    g.setColour (accentSoft.withAlpha (0.16f));
                    g.fillPath (fill);
                    g.setColour (accentSoft);
                    g.strokePath (curve, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::insertFilter:
                {
                    // Resonant low-pass filter sweep
                    const float fw = juce::jmin (w * 0.68f, 44.0f);
                    const float x0 = cx - fw * 0.5f;
                    juce::Path fp;
                    fp.startNewSubPath (x0, cy);
                    fp.lineTo (x0 + fw * 0.48f, cy);
                    fp.cubicTo (x0 + fw * 0.58f, cy - 10.0f, x0 + fw * 0.68f, cy - 9.0f, x0 + fw * 0.76f, cy + 2.0f);
                    fp.lineTo (x0 + fw, cy + 9.0f);
                    g.setColour (accentSoft);
                    g.strokePath (fp, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                            juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::satPentode:
                case ModuleKind::satTriode:
                case ModuleKind::satTransistor:
                case ModuleKind::satTransformer:
                case ModuleKind::satFold:
                case ModuleKind::satGlass:
                case ModuleKind::satDigital:
                {
                    // Each saturation module draws its own transfer curve.
                    g.setColour (neutral.withAlpha (0.25f));
                    g.drawHorizontalLine (juce::roundToInt (cy), cx - w * 0.38f, cx + w * 0.38f);
                    const float x0 = cx - w * 0.36f;
                    const float span = w * 0.72f;
                    const float amp = h * 0.38f;
                    const auto curve = [kind] (float x) -> float
                    {
                        if (kind == ModuleKind::satPentode) return std::tanh (3.4f * x);
                        if (kind == ModuleKind::satTriode)  return std::tanh (1.3f * (x + 0.12f)) - std::tanh (0.156f);
                        if (kind == ModuleKind::satTransistor)
                        {
                            const float m = std::max (0.0f, std::abs (x) - 0.12f) * (x < 0.0f ? -1.0f : 1.0f);
                            return std::tanh (2.6f * m);
                        }
                        if (kind == ModuleKind::satTransformer) return std::tanh (1.7f * x) + 0.18f * x * x * x;
                        if (kind == ModuleKind::satFold)  return std::sin (x * 3.9f);
                        if (kind == ModuleKind::satGlass) return (x + 0.45f * x * std::abs (x)) / 1.45f;
                        return std::round (x * 4.0f) / 4.0f;
                    };
                    juce::Path wave;
                    for (int i = 0; i <= 40; ++i)
                    {
                        const float u = static_cast<float> (i) / 40.0f;
                        const float s = juce::jlimit (-1.0f, 1.0f, curve (u * 2.0f - 1.0f));
                        const float px = x0 + u * span;
                        const float py = cy - s * amp;
                        if (i == 0) wave.startNewSubPath (px, py);
                        else wave.lineTo (px, py);
                    }
                    g.setColour (col);
                    g.strokePath (wave, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                    break;
                }
                case ModuleKind::ampCab:
                {
                    // Speaker cabinet + neural core dot
                    const float bw = juce::jmin (w * 0.62f, h * 0.9f);
                    const auto cab = juce::Rectangle<float> (cx - bw * 0.5f, cy - bw * 0.5f, bw, bw);
                    g.setColour (col);
                    g.drawRoundedRectangle (cab, 2.5f, 1.35f);
                    g.drawEllipse (cx - bw * 0.30f, cy - bw * 0.30f, bw * 0.60f, bw * 0.60f, 1.25f);
                    g.setColour (accentSoft);
                    g.fillEllipse (cx - bw * 0.08f, cy - bw * 0.08f, bw * 0.16f, bw * 0.16f);
                    break;
                }
            }
        }
    }

    class RackStripComponent final : public juce::Component
    {
    public:
        struct Callbacks
        {
            std::function<void (int)> onSelectCard;
            std::function<void (int)> onToggleBypass;
            std::function<void (int)> onSoloCard;
            std::function<void (int)> onResetCard;
            std::function<void (int)> onCopyCardSettings;
            std::function<void (int)> onPasteCardSettings;
            std::function<bool (int)> canPasteCardSettings;
            std::function<void (int)> onDuplicateCard;
            std::function<bool (int)> canDuplicateCard;
            std::function<void()> onClickAdd;
            std::function<void()> onToggleAllDrawer;
            std::function<void (int, int)> onReorderCard;
            std::function<void (int)> onRemoveCard;
        };

        explicit RackStripComponent (Callbacks callbacksIn = {})
            : callbacks (std::move (callbacksIn))
        {
            viewport.setViewedComponent (&cardCanvas, false);
            viewport.setScrollBarsShown (false, true);
            viewport.setScrollBarThickness (5);
            addAndMakeVisible (viewport);

            addButton.isAdd = true;
            addButton.setButtonText ("+");
            addButton.setTitle ("Add module");
            addButton.setTooltip ("Add a module (inserts or removed core modules)");
            addButton.onClick = [this]
            {
                if (callbacks.onClickAdd)
                    callbacks.onClickAdd();
            };
            addAndMakeVisible (addButton);

            allButton.isAdd = false;
            allButton.setButtonText ("ALL");
            allButton.setTitle ("Expand full signal chain overview");
            allButton.setClickingTogglesState (true);
            allButton.setTooltip ("Expand full chain overview");
            allButton.onClick = [this]
            {
                if (callbacks.onToggleAllDrawer)
                    callbacks.onToggleAllDrawer();
            };
            addAndMakeVisible (allButton);
        }

        void setFormFactor (UiFormFactor ff)
        {
            if (formFactor != ff)
            {
                formFactor = ff;
                resized();
                repaint();
            }
        }

        bool isVerticalLayout() const noexcept
        {
            return formFactor == UiFormFactor::phonePortrait
                   || formFactor == UiFormFactor::phoneLandscape
                   || (getHeight() > getWidth() && getWidth() < 320);
        }

        bool isTouchLayout() const noexcept
        {
            return isTouchFormFactor (formFactor);
        }

        void updateCardMix (int index, float mixPercent)
        {
            if (index < 0 || index >= static_cast<int> (cards.size()))
                return;
            cards[static_cast<std::size_t> (index)].mixPercent = mixPercent;
            if (index < static_cast<int> (cardWidgets.size()))
                cardWidgets[static_cast<std::size_t> (index)]->setMixPercent (mixPercent);
        }

        void updateCardStatusNote (int index, const juce::String& note)
        {
            if (index < 0 || index >= static_cast<int> (cards.size()))
                return;
            if (cards[static_cast<std::size_t> (index)].statusNote == note)
                return;
            cards[static_cast<std::size_t> (index)].statusNote = note;
            if (index < static_cast<int> (cardWidgets.size()))
                cardWidgets[static_cast<std::size_t> (index)]->setStatusNote (note);
        }

        void updateCardActivity (int index, float activity01, bool isGr)
        {
            if (index < 0 || index >= static_cast<int> (cards.size()))
                return;
            auto& m = cards[static_cast<std::size_t> (index)];
            const float clamped = juce::jlimit (0.0f, 1.0f, activity01);
            if (std::abs (m.activity01 - clamped) <= 0.025f && m.isGainReduction == isGr)
                return;
            m.activity01 = clamped;
            m.isGainReduction = isGr;
            if (index < static_cast<int> (cardWidgets.size()))
                cardWidgets[static_cast<std::size_t> (index)]->setActivity (clamped, isGr);
        }

        juce::Rectangle<int> getAddButtonBounds() const noexcept { return addButton.getBounds(); }
        bool isAddButtonVisible() const noexcept { return addButton.isVisible(); }

        void setExpandedAll (bool expanded)
        {
            expandedAll = expanded;
            allButton.setToggleState (expanded, juce::dontSendNotification);
            resized();
            repaint();
        }

        bool isExpandedAll() const noexcept { return expandedAll; }

        void setPaletteColours (juce::Colour surfaceBgIn,
                                juce::Colour cardBgIn,
                                juce::Colour cardSelectedBgIn,
                                juce::Colour borderIn,
                                juce::Colour textPrimaryIn,
                                juce::Colour textMutedIn,
                                juce::Colour buttonBgIn,
                                juce::Colour accentIn = juce::Colour (0xff34d399))
        {
            surfaceBg = surfaceBgIn;
            cardBg = cardBgIn;
            cardSelectedBg = cardSelectedBgIn;
            borderCol = borderIn;
            textPrimary = textPrimaryIn;
            textMuted = textMutedIn;
            accentCol = accentIn;

            const bool isDark = surfaceBgIn.getPerceivedBrightness() < 0.5f;
            for (auto* btn : { static_cast<DockButton*> (&addButton),
                               static_cast<DockButton*> (&allButton) })
            {
                btn->bgCol = buttonBgIn;
                btn->borderCol = borderIn;
                btn->textCol = textPrimaryIn;
                btn->mutedCol = textMutedIn;
                btn->accentCol = accentIn;
                btn->darkTheme = isDark;
                btn->setColour (juce::TextButton::buttonColourId, buttonBgIn);
                btn->setColour (juce::TextButton::buttonOnColourId, borderIn);
                btn->setColour (juce::TextButton::textColourOffId, textPrimaryIn);
                btn->setColour (juce::TextButton::textColourOnId, textPrimaryIn);
                btn->repaint();
            }
            const auto thumbCol = isDark ? borderIn.brighter (0.35f).withAlpha (0.72f)
                                         : borderIn.darker (0.20f).withAlpha (0.75f);
            viewport.getHorizontalScrollBar().setColour (
                juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
            viewport.getHorizontalScrollBar().setColour (juce::ScrollBar::thumbColourId, thumbCol);
            viewport.getVerticalScrollBar().setColour (
                juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
            viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, thumbCol);
            for (auto& w : cardWidgets)
                w->repaint();
            repaint();
        }

        void setCards (std::vector<RackCardModel> nextCards, int selectedIndexIn = 0)
        {
            cards = std::move (nextCards);
            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (cards.size()) - 1), selectedIndexIn);
            dragSourceIndex = -1;
            dragTargetIndex = -1;
            rebuildCardWidgets();
            resized();
            ensureSelectedVisible();
        }

        void setSelectedIndex (int index)
        {
            if (index < 0 || index >= static_cast<int> (cards.size()))
                return;
            selectedIndex = index;
            for (int i = 0; i < static_cast<int> (cardWidgets.size()); ++i)
                cardWidgets[static_cast<std::size_t> (i)]->setSelected (i == selectedIndex);
            ensureSelectedVisible();
        }

        void ensureSelectedVisible()
        {
            if (selectedIndex < 0 || selectedIndex >= static_cast<int> (cardWidgets.size()))
                return;
            const auto vp = viewport.getBounds();
            if (vp.isEmpty())
                return;
            const auto b = cardWidgets[static_cast<std::size_t> (selectedIndex)]->getBounds();
            if (b.isEmpty())
                return;

            const bool vertical = isVerticalLayout();
            if (vertical || expandedAll)
            {
                const int viewY = viewport.getViewPositionY();
                const int viewH = viewport.getViewHeight();
                if (b.getY() < viewY)
                    viewport.setViewPosition (0, juce::jmax (0, b.getY() - 6));
                else if (b.getBottom() > viewY + viewH)
                    viewport.setViewPosition (0, juce::jmax (0, b.getBottom() - viewH + 6));
            }
            else
            {
                const int viewX = viewport.getViewPositionX();
                const int viewW = viewport.getViewWidth();
                if (b.getX() < viewX)
                    viewport.setViewPosition (juce::jmax (0, b.getX() - 6), 0);
                else if (b.getRight() > viewX + viewW)
                    viewport.setViewPosition (juce::jmax (0, b.getRight() - viewW + 6), 0);
            }
        }

        int getSelectedIndex() const noexcept { return selectedIndex; }
        std::size_t getCardCount() const noexcept { return cards.size(); }

        void focusAndSelectCard (int targetIndex)
        {
            const int count = static_cast<int> (cardWidgets.size());
            if (count <= 0)
                return;
            const int clamped = juce::jlimit (0, count - 1, targetIndex);
            setSelectedIndex (clamped);
            auto* card = cardWidgets[static_cast<std::size_t> (clamped)].get();
            if (card != nullptr)
            {
                card->grabKeyboardFocus();
                const auto b = card->getBounds();
                if (getHeight() > getWidth() || expandedAll)
                    viewport.setViewPosition (0, juce::jmax (0, b.getY() - 8));
                else
                    viewport.setViewPosition (juce::jmax (0, b.getX() - 8), 0);
            }
            if (callbacks.onSelectCard)
                callbacks.onSelectCard (clamped);
        }

        bool handleCardKeyPress (const juce::KeyPress& key)
        {
            if (selectedIndex >= 0 && selectedIndex < static_cast<int> (cardWidgets.size()))
                return cardWidgets[static_cast<std::size_t> (selectedIndex)]->keyPressed (key);
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            // Ultra-quiet recessed rack bay (no loud outer wireframe box around the module cards)
            const auto rf = getLocalBounds().toFloat();
            g.setColour (surfaceBg.withMultipliedAlpha (0.62f));
            g.fillRoundedRectangle (rf, 10.0f);
            g.setColour (borderCol.withAlpha (0.18f));
            g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.0f);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            const bool vertical = isVerticalLayout();
            const auto vp = viewport.getBounds();
            if (vp.isEmpty())
                return;

            if (vertical || expandedAll)
            {
                // Subtle bottom scroll-fade + chevron cue below cards (never overlapping card text)
                if (cardCanvas.getHeight() > vp.getHeight() + 2
                    && viewport.getViewPositionY() + vp.getHeight() < cardCanvas.getHeight() - 4)
                {
                    const int fadeH = 14;
                    juce::ColourGradient vFade (
                        surfaceBg.withAlpha (0.0f), 0.0f, static_cast<float> (vp.getBottom() - fadeH),
                        surfaceBg.withAlpha (0.94f), 0.0f, static_cast<float> (vp.getBottom()), false);
                    g.setGradientFill (vFade);
                    g.fillRect (vp.getX(), vp.getBottom() - fadeH, vp.getWidth(), fadeH);

                    const float cx = static_cast<float> (vp.getCentreX());
                    const float cy = static_cast<float> (vp.getBottom() + 4);
                    g.setColour (textMuted);
                    juce::Path chev;
                    chev.startNewSubPath (cx - 4.5f, cy - 2.0f);
                    chev.lineTo (cx, cy + 2.2f);
                    chev.lineTo (cx + 4.5f, cy - 2.0f);
                    g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                }
                return;
            }

            if (cardCanvas.getWidth() <= vp.getWidth())
                return;

            const int fadeH = juce::jmax (1, vp.getHeight() - 5);
            const int viewX = viewport.getViewPositionX();

            // Soft right-edge fade mask before the '+' / 'ALL' dock so scrolled cards dissolve smoothly
            if (viewX + vp.getWidth() < cardCanvas.getWidth() - 2)
            {
                const float fadeW = 28.0f;
                const float x0 = static_cast<float> (vp.getRight()) - fadeW;
                const float x1 = static_cast<float> (vp.getRight());
                juce::ColourGradient rightFade (
                    surfaceBg.withAlpha (0.0f), x0, 0.0f,
                    surfaceBg.withAlpha (0.96f), x1, 0.0f, false);
                g.setGradientFill (rightFade);
                g.fillRect (x0, static_cast<float> (vp.getY()), fadeW + 1.0f, static_cast<float> (fadeH));
            }

            // Subtle left-edge fade when scrolled right
            if (viewX > 2)
            {
                const float fadeW = 18.0f;
                const float x0 = static_cast<float> (vp.getX());
                const float x1 = x0 + fadeW;
                juce::ColourGradient leftFade (
                    surfaceBg.withAlpha (0.90f), x0, 0.0f,
                    surfaceBg.withAlpha (0.0f), x1, 0.0f, false);
                g.setGradientFill (leftFade);
                g.fillRect (x0, static_cast<float> (vp.getY()), fadeW, static_cast<float> (fadeH));
            }
        }

        void resized() override
        {
            const bool vertical = isVerticalLayout();
            viewport.setScrollOnDragMode (vertical ? juce::Viewport::ScrollOnDragMode::nonHover
                                                   : juce::Viewport::ScrollOnDragMode::never);

            auto area = getLocalBounds().reduced (6);

            if (vertical)
            {
                viewport.setScrollBarsShown (true, false);
                viewport.setScrollBarThickness (isTouchLayout() ? 8 : 5);
                auto footer = area.removeFromBottom (48);
                addButton.setButtonText ("+ ADD MODULE");
                allButton.setVisible (false);
                addButton.setBounds (footer);
                area.removeFromBottom (10); // Clean lip for scroll-more chevron
                viewport.setBounds (area);

                const int rowH = 64;
                const int gap = 6;
                const int contentH = juce::jmax (
                    area.getHeight(),
                    static_cast<int> (cards.size()) * (rowH + gap));
                cardCanvas.setSize (juce::jmax (1, area.getWidth()), contentH);
                int y = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (0, y, juce::jmax (1, area.getWidth()), rowH);
                    y += rowH + gap;
                }
            }
            else if (expandedAll)
            {
                viewport.setScrollBarsShown (true, false);
                addButton.setButtonText ("+");
                allButton.setVisible (true);

                auto dock = area.removeFromRight (52);
                area.removeFromRight (6);
                const int btnH = juce::jmin (38, (dock.getHeight() - 6) / 2);
                addButton.setBounds (dock.removeFromTop (btnH));
                dock.removeFromTop (6);
                allButton.setBounds (dock.removeFromTop (btnH));

                viewport.setBounds (area);

                const int gap = 8;
                const int minCardW = 124;
                const int cols = juce::jmax (1, (area.getWidth() + gap) / (minCardW + gap));
                const int cardW = juce::jmax (96, (area.getWidth() - (cols - 1) * gap) / cols);
                const int cardH = 76;
                const int count = static_cast<int> (cardWidgets.size());
                const int rows = (count + cols - 1) / cols;
                const int contentH = juce::jmax (area.getHeight(), rows * (cardH + gap));
                cardCanvas.setSize (juce::jmax (1, area.getWidth()), contentH);

                for (int i = 0; i < count; ++i)
                {
                    const int r = i / cols;
                    const int c = i % cols;
                    cardWidgets[static_cast<std::size_t> (i)]->setBounds (
                        c * (cardW + gap), r * (cardH + gap), cardW, cardH);
                }
            }
            else
            {
                viewport.setScrollBarsShown (false, true);
                addButton.setButtonText ("+");
                allButton.setVisible (true);

                // Permanently pinned right dock: '+' stacked above 'ALL'
                auto dock = area.removeFromRight (52);
                area.removeFromRight (6);
                const int halfH = (dock.getHeight() - 6) / 2;
                addButton.setBounds (dock.removeFromTop (halfH));
                dock.removeFromTop (6);
                allButton.setBounds (dock);

                viewport.setBounds (area);

                const int cardW = 128;
                const int gap = 8;
                const int contentW = juce::jmax (
                    area.getWidth(),
                    static_cast<int> (cards.size()) * (cardW + gap));
                const int scrollReserve = contentW > area.getWidth() ? 6 : 0;
                const int cardH = juce::jmax (54, area.getHeight() - scrollReserve);
                cardCanvas.setSize (contentW, cardH);
                int x = 0;
                for (auto& w : cardWidgets)
                {
                    w->setBounds (x, 0, cardW, cardH);
                    x += cardW + gap;
                }
            }
        }

    private:
        int findDropIndexForPoint (juce::Point<int> ptInCanvas) const noexcept
        {
            if (cardWidgets.empty())
                return -1;

            int closest = 0;
            int bestDistSq = std::numeric_limits<int>::max();
            for (int i = 0; i < static_cast<int> (cardWidgets.size()); ++i)
            {
                const auto c = cardWidgets[static_cast<std::size_t> (i)]->getBounds().getCentre();
                const int dx = ptInCanvas.x - c.x;
                const int dy = ptInCanvas.y - c.y;
                const int dSq = dx * dx + dy * dy;
                if (dSq < bestDistSq)
                {
                    bestDistSq = dSq;
                    closest = i;
                }
            }
            return closest;
        }

        class CardCanvas final : public juce::Component
        {
        public:
            explicit CardCanvas (RackStripComponent& ownerIn) : owner (ownerIn) {}

            void paintOverChildren (juce::Graphics& g) override
            {
                if (owner.dragSourceIndex < 0
                    || owner.dragSourceIndex >= static_cast<int> (owner.cardWidgets.size()))
                    return;

                // 1:1 pointer-tracked translucent ghost card while dragging
                if (owner.dragGhostValid)
                {
                    const auto srcBounds
                        = owner.cardWidgets[static_cast<std::size_t> (owner.dragSourceIndex)]->getBounds().toFloat();
                    const auto ghostR = srcBounds.withCentre (owner.dragPointerInCanvas.toFloat());
                    g.setColour (owner.cardSelectedBg.withAlpha (0.82f));
                    g.fillRoundedRectangle (ghostR, 8.0f);
                    g.setColour (owner.accentCol.withAlpha (0.88f));
                    g.drawRoundedRectangle (ghostR, 8.0f, 1.5f);
                }

                if (owner.dragTargetIndex < 0
                    || owner.dragTargetIndex == owner.dragSourceIndex
                    || owner.dragTargetIndex >= static_cast<int> (owner.cardWidgets.size()))
                    return;

                const auto targetBounds
                    = owner.cardWidgets[static_cast<std::size_t> (owner.dragTargetIndex)]->getBounds();
                g.setColour (owner.accentCol);
                if (owner.isVerticalLayout())
                {
                    const int y = owner.dragTargetIndex < owner.dragSourceIndex
                                      ? targetBounds.getY() - 2
                                      : targetBounds.getBottom() + 1;
                    g.fillRoundedRectangle (static_cast<float> (targetBounds.getX()),
                                            static_cast<float> (y),
                                            static_cast<float> (targetBounds.getWidth()),
                                            3.0f, 1.5f);
                }
                else
                {
                    const int x = owner.dragTargetIndex < owner.dragSourceIndex
                                      ? targetBounds.getX() - 4
                                      : targetBounds.getRight() + 1;
                    g.fillRoundedRectangle (static_cast<float> (x),
                                            static_cast<float> (targetBounds.getY() + 4),
                                            3.0f,
                                            static_cast<float> (targetBounds.getHeight() - 8),
                                            1.5f);
                }
            }

        private:
            RackStripComponent& owner;
        };

        class CardButton final : public juce::Component,
                                   private juce::Timer
        {
        public:
            CardButton (int indexIn, RackCardModel modelIn, RackStripComponent& ownerIn)
                : index (indexIn), model (std::move (modelIn)), owner (ownerIn)
            {
                setWantsKeyboardFocus (true);
                setTitle (model.title + (model.bypassed ? " (bypassed)" : ""));
            }

            ~CardButton() override
            {
                stopTimer();
            }

            void setSelected (bool s)
            {
                selected = s;
                repaint();
            }

            void setMixPercent (float mixPct)
            {
                if (std::abs (model.mixPercent - mixPct) > 0.05f)
                {
                    model.mixPercent = mixPct;
                    repaint();
                }
            }

            void setStatusNote (const juce::String& note)
            {
                if (model.statusNote == note)
                    return;
                model.statusNote = note;
                repaint();
            }

            void mouseEnter (const juce::MouseEvent& e) override
            {
                if (! e.source.isTouch())
                {
                    hovered = true;
                    repaint();
                }
            }

            void mouseExit (const juce::MouseEvent&) override
            {
                hovered = false;
                pressed = false;
                repaint();
            }

            void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
            {
                if (! owner.isVerticalLayout() && ! owner.expandedAll
                    && std::abs (wheel.deltaX) < std::abs (wheel.deltaY))
                {
                    const int delta = juce::roundToInt (-wheel.deltaY * 180.0f);
                    owner.viewport.setViewPosition (
                        juce::jmax (0, owner.viewport.getViewPositionX() + delta), 0);
                    return;
                }
                juce::Component::mouseWheelMove (e, wheel);
            }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (pressed ? 1.8f : 1.0f);
                const bool isDragged = owner.dragSourceIndex == index;
                const bool isCompactRow = getHeight() < 72 || owner.isVerticalLayout();
                const bool isDark = owner.surfaceBg.getPerceivedBrightness() < 0.5f;
                const bool isTouch = owner.isTouchLayout();

                // Card surface fill with subtle top-to-bottom depth & active accent wash
                const auto baseBg = selected ? owner.cardSelectedBg : owner.cardBg;
                if (isDragged)
                    g.setOpacity (0.45f);
                if (selected && ! model.bypassed)
                {
                    juce::ColourGradient grad (
                        baseBg.interpolatedWith (model.accent, isDark ? 0.16f : 0.12f), r.getX(), r.getY(),
                        baseBg.interpolatedWith (model.accent, 0.05f), r.getX(), r.getBottom(), false);
                    g.setGradientFill (grad);
                }
                else
                {
                    const auto topCol = pressed
                                            ? baseBg.darker (0.08f)
                                            : (hovered ? (isDark ? baseBg.brighter (0.06f) : baseBg.darker (0.04f))
                                                       : baseBg);
                    juce::ColourGradient grad (
                        isDark ? topCol.brighter (0.03f) : topCol, r.getX(), r.getY(),
                        topCol.darker (0.05f), r.getX(), r.getBottom(), false);
                    g.setGradientFill (grad);
                }
                g.fillRoundedRectangle (r, 8.0f);

                // Subtle top specular hairline on dark surfaces
                if (isDark)
                {
                    g.setColour (juce::Colours::white.withAlpha (selected ? 0.09f : 0.04f));
                    g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f),
                                          r.getX() + 7.0f, r.getRight() - 7.0f);
                }

                // Card border: quiet hairline on inactive cards, crisp accent on selected
                const auto border = selected
                                        ? model.accent.withAlpha (0.88f)
                                        : (model.isInsert ? model.accent.withAlpha (0.55f)
                                                          : owner.borderCol.withAlpha (hovered ? 0.58f : (isDark ? 0.24f : 0.42f)));
                g.setColour (border);
                if (model.isInsert)
                {
                    const float dashes[2] { 4.5f, 3.0f };
                    juce::Path p;
                    p.addRoundedRectangle (r, 8.0f);
                    juce::PathStrokeType stroke (selected ? 1.45f : 1.0f);
                    stroke.createDashedStroke (p, p, dashes, 2);
                    g.fillPath (p);
                }
                else
                {
                    g.drawRoundedRectangle (r, 8.0f, selected ? 1.5f : 1.0f);
                }

                // 2 px high-visibility keyboard focus ring (WCAG 2.2 AA)
                if (hasKeyboardFocus (false))
                {
                    g.setColour (model.accent);
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 2.0f);
                }

                // Dedicated touch drag-grip pill on vertical phone rows (immediate reorder, blocks scroll)
                if (isTouch && isCompactRow)
                {
                    const auto gripR = juce::Rectangle<float> (
                        r.getX() + 4.0f, r.getY() + 6.0f, 28.0f, r.getHeight() - 12.0f);
                    g.setColour (isDark ? juce::Colours::white.withAlpha (selected ? 0.10f : 0.055f)
                                        : owner.borderCol.withAlpha (selected ? 0.22f : 0.14f));
                    g.fillRoundedRectangle (gripR, 6.0f);
                    g.setColour (selected ? j37panel::readableAccentInk (model.accent, isDark).withAlpha (0.88f)
                                          : owner.textMuted.withAlpha (0.85f));
                    const float gx = gripR.getCentreX() - 2.6f;
                    const float gy = gripR.getCentreY() - 5.2f;
                    for (int row = 0; row < 3; ++row)
                    {
                        for (int col = 0; col < 2; ++col)
                        {
                            g.fillEllipse (gx + static_cast<float> (col) * 4.8f,
                                           gy + static_cast<float> (row) * 4.8f, 2.2f, 2.2f);
                        }
                    }
                }

                // Curated jewel-tone status LED on desktop; clear ON/OFF bypass pill on touch
                if (isTouch)
                {
                    const auto pillR = juce::Rectangle<float> (
                        r.getRight() - 42.0f, r.getCentreY() - 11.0f, 36.0f, 22.0f);
                    if (model.bypassed)
                    {
                        g.setColour (isDark ? juce::Colours::white.withAlpha (0.06f)
                                            : owner.borderCol.withAlpha (0.14f));
                        g.fillRoundedRectangle (pillR, 6.0f);
                        g.setColour (owner.textMuted.withAlpha (0.70f));
                        g.drawRoundedRectangle (pillR, 6.0f, 1.0f);
                        g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
                        g.drawText ("OFF", pillR.toNearestInt(), juce::Justification::centred, false);
                    }
                    else
                    {
                        g.setColour (model.accent.withAlpha (isDark ? 0.24f : 0.18f));
                        g.fillRoundedRectangle (pillR, 6.0f);
                        g.setColour (model.accent.withAlpha (0.72f));
                        g.drawRoundedRectangle (pillR, 6.0f, 1.0f);
                        g.setColour (j37panel::readableAccentInk (model.accent, isDark));
                        g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
                        g.drawText ("ON", pillR.toNearestInt(), juce::Justification::centred, false);
                    }
                }
                else
                {
                    const float dotCx = r.getRight() - 12.0f;
                    const float dotCy = r.getY() + 12.0f;
                    if (model.bypassed)
                    {
                        g.setColour (owner.textMuted.withAlpha (0.75f));
                        g.drawEllipse (dotCx - 3.0f, dotCy - 3.0f, 6.0f, 6.0f, 1.25f);
                    }
                    else
                    {
                        g.setColour (model.accent.withAlpha (selected ? 0.28f : 0.16f));
                        g.fillEllipse (dotCx - 5.2f, dotCy - 5.2f, 10.4f, 10.4f);
                        g.setColour (selected ? j37panel::readableAccentInk (model.accent, isDark)
                                              : model.accent.withAlpha (0.94f));
                        g.fillEllipse (dotCx - 3.0f, dotCy - 3.0f, 6.0f, 6.0f);
                    }
                }

                // Desktop 'x' remove icon separated cleanly from bypass dot (WCAG 2.5.8);
                // hidden on touch cards where REMOVE lives safely in the module header.
                if (! isTouch && (hovered || selected))
                {
                    const float xCx = r.getRight() - 36.0f;
                    const float xCy = r.getY() + 12.0f;
                    g.setColour (hovered ? owner.textPrimary.withAlpha (0.90f)
                                         : owner.textMuted.withAlpha (0.85f));
                    g.drawLine (xCx - 2.6f, xCy - 2.6f, xCx + 2.6f, xCy + 2.6f, 1.35f);
                    g.drawLine (xCx + 2.6f, xCy - 2.6f, xCx - 2.6f, xCy + 2.6f, 1.35f);
                }

                const int textLeft = (isTouch && isCompactRow) ? 38 : 9;
                const int rightClear = isTouch ? 50 : 24;

                // Top-left slot number (01..10 or PRE/MID/POST) + tracked bold module title
                auto badgeFont = j37panel::panelFont (10.0f, juce::Font::plain);
                badgeFont.setExtraKerningFactor (0.06f);
                g.setColour (owner.textMuted);
                g.setFont (badgeFont);
                g.drawText (model.badge, textLeft, 5, getWidth() - textLeft - rightClear, 12,
                            juce::Justification::centredLeft, true);

                auto titleFont = j37panel::panelFont (11.5f, juce::Font::bold);
                titleFont.setExtraKerningFactor (0.05f);
                g.setColour (model.bypassed ? owner.textMuted : owner.textPrimary);
                g.setFont (titleFont);
                g.drawText (model.title, textLeft, 17, getWidth() - textLeft - rightClear, 15,
                            juce::Justification::centredLeft, true);

                // Hero centered vector module glyph (on standard/expanded cards)
                if (! isCompactRow)
                {
                    const auto glyphBox = juce::Rectangle<float> (
                        r.getX() + 12.0f,
                        r.getY() + 31.0f,
                        r.getWidth() - 24.0f,
                        juce::jmax (14.0f, r.getHeight() - 52.0f));
                    detail::drawModuleGlyph (g, model.kind, glyphBox, model.accent,
                                             owner.textMuted, selected, model.bypassed);
                }

                // Bottom row: calm studio status indicator + Tabular Mix %
                const int footY = getHeight() - 19;
                auto footFont = j37panel::panelFont (10.0f, juce::Font::bold);
                footFont.setExtraKerningFactor (0.05f);
                const auto accentInk = j37panel::readableAccentInk (model.accent, isDark);
                if (model.bypassed)
                {
                    g.setColour (owner.textMuted);
                    g.setFont (footFont);
                    g.drawText ("OFF", textLeft, footY, 44, 14,
                                juce::Justification::centredLeft, true);
                }
                else if (model.soloed)
                {
                    const auto soloCol = juce::Colour (0xfff59e0b);
                    const auto pillRect = juce::Rectangle<float> (
                        static_cast<float> (textLeft), static_cast<float> (footY), 44.0f, 14.0f);
                    g.setColour (soloCol.withAlpha (isDark ? 0.24f : 0.20f));
                    g.fillRoundedRectangle (pillRect, 3.5f);
                    g.setColour (isDark ? soloCol.brighter (0.20f) : soloCol.darker (0.35f));
                    g.setFont (footFont);
                    g.drawText ("SOLO", pillRect.toNearestInt(), juce::Justification::centred, true);
                }
                else if (selected)
                {
                    const auto pillRect = juce::Rectangle<float> (
                        static_cast<float> (textLeft), static_cast<float> (footY), 50.0f, 14.0f);
                    g.setColour (model.accent.withAlpha (isDark ? 0.18f : 0.15f));
                    g.fillRoundedRectangle (pillRect, 3.5f);
                    g.setColour (accentInk);
                    g.setFont (footFont);
                    g.drawText ("ACTIVE", pillRect.toNearestInt(), juce::Justification::centred, true);
                }
                else if (model.statusNote.isNotEmpty())
                {
                    const auto pillRect = juce::Rectangle<float> (
                        static_cast<float> (textLeft), static_cast<float> (footY), 40.0f, 14.0f);
                    g.setColour (model.accent.withAlpha (isDark ? 0.16f : 0.14f));
                    g.fillRoundedRectangle (pillRect, 3.5f);
                    g.setColour (accentInk);
                    g.setFont (footFont);
                    g.drawText (model.statusNote, pillRect.toNearestInt(), juce::Justification::centred, true);
                }
                else
                {
                    g.setColour (owner.textMuted);
                    g.setFont (j37panel::panelFont (10.0f, juce::Font::plain));
                    g.drawText ("MIX", textLeft, footY, 36, 14,
                                juce::Justification::centredLeft, true);
                }

                g.setColour (model.bypassed ? owner.textMuted : owner.textPrimary.withAlpha (0.92f));
                g.setFont (j37panel::numericFont (10.5f, juce::Font::plain));
                g.drawText (juce::String (juce::roundToInt (model.mixPercent)) + "%",
                            getWidth() / 2, footY, getWidth() / 2 - (isTouch ? 50 : 8), 14,
                            juce::Justification::centredRight, true);

                // Live compact GR / activity strip along bottom card edge
                const auto track = juce::Rectangle<float> (
                    r.getX() + 8.0f, r.getBottom() - 4.0f,
                    juce::jmax (10.0f, r.getWidth() - 16.0f), 2.2f);
                g.setColour (isDark ? juce::Colours::white.withAlpha (0.06f)
                                    : owner.borderCol.withAlpha (0.16f));
                g.fillRoundedRectangle (track, 1.1f);
                if (! model.bypassed && model.activity01 > 0.015f)
                {
                    const float fillW = track.getWidth() * juce::jlimit (0.0f, 1.0f, model.activity01);
                    if (model.isGainReduction)
                    {
                        const auto grCol = model.activity01 > 0.60f
                                               ? juce::Colour (0xfff59e0b).interpolatedWith (
                                                     juce::Colour (0xffef4444), (model.activity01 - 0.60f) / 0.40f)
                                               : juce::Colour (0xfff59e0b);
                        g.setColour (grCol.withAlpha (0.92f));
                        g.fillRoundedRectangle (track.getRight() - fillW, track.getY(), fillW, track.getHeight(), 1.1f);
                    }
                    else
                    {
                        g.setColour (model.accent.withAlpha (0.82f));
                        g.fillRoundedRectangle (track.getX(), track.getY(), fillW, track.getHeight(), 1.1f);
                    }
                }
            }

            void setActivity (float nextAct, bool nextIsGr)
            {
                model.activity01 = nextAct;
                model.isGainReduction = nextIsGr;
                repaint();
            }

            void mouseDoubleClick (const juce::MouseEvent& e) override
            {
                const bool isTouch = owner.isTouchLayout();
                if ((! isTouch && e.x >= getWidth() - 50 && e.y <= 24)
                    || (isTouch && e.x >= getWidth() - 52))
                    return;
                if (owner.callbacks.onToggleBypass)
                    owner.callbacks.onToggleBypass (index);
            }

            void timerCallback() override
            {
                stopTimer();
                if (! pressed || dragStarted || owner.viewport.isCurrentlyScrollingOnDrag())
                    return;

                canDragReorder = true;
                setViewportIgnoreDragFlag (true);
                dragStarted = true;
                pressed = false;
                owner.dragSourceIndex = index;
                owner.dragTargetIndex = index;
                owner.dragGhostValid = true;
                owner.dragPointerInCanvas = longPressPointerInCanvas;
                owner.cardCanvas.repaint();
                repaint();
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                stopTimer();
                pressed = true;
                dragStarted = false;
                if (owner.isTouchLayout())
                {
                    if (e.x <= 44)
                    {
                        // Direct grab on left grip pill: immediately lock out Viewport scroll
                        canDragReorder = true;
                        setViewportIgnoreDragFlag (true);
                    }
                    else if (e.x < getWidth() - 52)
                    {
                        // Fast swipe scrolls smoothly; holding 320 ms lifts card for reorder
                        canDragReorder = false;
                        setViewportIgnoreDragFlag (false);
                        longPressPointerInCanvas = e.getEventRelativeTo (&owner.cardCanvas).getPosition();
                        startTimer (320);
                    }
                    else
                    {
                        canDragReorder = false;
                        setViewportIgnoreDragFlag (false);
                    }
                }
                else
                {
                    canDragReorder = true;
                    setViewportIgnoreDragFlag (false);
                }
                repaint();
            }

            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (e.mods.isRightButtonDown())
                    return;

                if (! canDragReorder)
                {
                    if (e.getDistanceFromDragStart() >= 8)
                        stopTimer();
                    return;
                }

                const int startDist = owner.isTouchLayout() ? 4 : 8;
                if (! dragStarted && e.getDistanceFromDragStart() >= startDist)
                {
                    dragStarted = true;
                    pressed = false;
                    owner.dragSourceIndex = index;
                    owner.dragGhostValid = true;
                    repaint();
                }

                if (dragStarted)
                {
                    const auto pt = e.getEventRelativeTo (&owner.cardCanvas).getPosition();
                    owner.dragPointerInCanvas = pt;
                    const int nextTarget = owner.findDropIndexForPoint (pt);
                    owner.dragTargetIndex = nextTarget;

                    // Gentle edge auto-scroll when dragging near viewport edges
                    const auto ptInVp = e.getEventRelativeTo (&owner.viewport).getPosition();
                    if (owner.isVerticalLayout())
                    {
                        if (ptInVp.y > owner.viewport.getHeight() - 36)
                            owner.viewport.setViewPosition (0, owner.viewport.getViewPositionY() + 12);
                        else if (ptInVp.y < 36)
                            owner.viewport.setViewPosition (0, juce::jmax (0, owner.viewport.getViewPositionY() - 12));
                    }
                    else if (! owner.expandedAll)
                    {
                        if (ptInVp.x > owner.viewport.getWidth() - 32)
                            owner.viewport.setViewPosition (owner.viewport.getViewPositionX() + 12, 0);
                        else if (ptInVp.x < 32)
                            owner.viewport.setViewPosition (juce::jmax (0, owner.viewport.getViewPositionX() - 12), 0);
                    }
                    owner.cardCanvas.repaint();
                }
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                stopTimer();
                setViewportIgnoreDragFlag (false);
                pressed = false;
                if (e.source.isTouch())
                    hovered = false;
                repaint();

                if (dragStarted)
                {
                    const int from = owner.dragSourceIndex;
                    const int to = owner.dragTargetIndex;
                    owner.dragSourceIndex = -1;
                    owner.dragTargetIndex = -1;
                    owner.dragGhostValid = false;
                    dragStarted = false;
                    owner.cardCanvas.repaint();

                    if (from >= 0 && to >= 0 && from != to && owner.callbacks.onReorderCard)
                        owner.callbacks.onReorderCard (from, to);
                    return;
                }

                if (owner.viewport.isCurrentlyScrollingOnDrag() || e.getDistanceFromDragStart() >= 10)
                    return;

                if (e.mods.isRightButtonDown())
                {
                    juce::PopupMenu menu;
                    const auto cardIdx = index;
                    const int cardCount = static_cast<int> (owner.cardWidgets.size());
                    menu.addItem (1, model.bypassed ? "Enable (Alt+B)" : "Bypass (Alt+B)");
                    menu.addItem (2, model.soloed ? "Un-Solo Module (Alt+S)" : "Solo Module (Alt+S)");
                    menu.addSeparator();
                    menu.addItem (3, "Reset Module (Alt+R)", owner.callbacks.onResetCard != nullptr);
                    menu.addItem (4, "Copy Settings", owner.callbacks.onCopyCardSettings != nullptr);
                    const bool canPaste = owner.callbacks.canPasteCardSettings != nullptr
                                          && owner.callbacks.canPasteCardSettings (cardIdx);
                    menu.addItem (5, "Paste Settings", canPaste);
                    if (model.isInsert)
                    {
                        const bool canDup = owner.callbacks.canDuplicateCard != nullptr
                                            && owner.callbacks.canDuplicateCard (cardIdx);
                        menu.addItem (6, "Duplicate Insert", canDup);
                    }
                    menu.addSeparator();
                    menu.addItem (7, "Move Left", cardIdx > 0 && owner.callbacks.onReorderCard != nullptr);
                    menu.addItem (8, "Move Right", cardIdx + 1 < cardCount && owner.callbacks.onReorderCard != nullptr);
                    menu.addItem (9, "Remove Module", owner.callbacks.onRemoveCard != nullptr);

                    auto& cb = owner.callbacks;
                    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                                        [&cb, cardIdx] (int result)
                                        {
                                            if (result == 1 && cb.onToggleBypass) cb.onToggleBypass (cardIdx);
                                            else if (result == 2 && cb.onSoloCard) cb.onSoloCard (cardIdx);
                                            else if (result == 3 && cb.onResetCard) cb.onResetCard (cardIdx);
                                            else if (result == 4 && cb.onCopyCardSettings) cb.onCopyCardSettings (cardIdx);
                                            else if (result == 5 && cb.onPasteCardSettings) cb.onPasteCardSettings (cardIdx);
                                            else if (result == 6 && cb.onDuplicateCard) cb.onDuplicateCard (cardIdx);
                                            else if (result == 7 && cb.onReorderCard) cb.onReorderCard (cardIdx, cardIdx - 1);
                                            else if (result == 8 && cb.onReorderCard) cb.onReorderCard (cardIdx, cardIdx + 1);
                                            else if (result == 9 && cb.onRemoveCard) cb.onRemoveCard (cardIdx);
                                        });
                    return;
                }

                // Inline status dot click (top-right): >= 24x24 desktop, >= 52xcardH touch
                const bool isTouch = owner.isTouchLayout();
                if ((isTouch && e.x >= getWidth() - 52)
                    || (! isTouch && e.x >= getWidth() - 24 && e.y <= 24))
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return;
                }

                // Desktop inline 'x' click (>= 24x24, cleanly separated from bypass dot)
                if (! isTouch && (hovered || selected)
                    && e.x >= getWidth() - 50 && e.x < getWidth() - 26 && e.y <= 24)
                {
                    if (owner.callbacks.onRemoveCard)
                        owner.callbacks.onRemoveCard (index);
                    return;
                }

                owner.setSelectedIndex (index);
                grabKeyboardFocus();
                if (owner.callbacks.onSelectCard)
                    owner.callbacks.onSelectCard (index);
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                if (key == juce::KeyPress::escapeKey && owner.dragSourceIndex >= 0)
                {
                    owner.dragSourceIndex = -1;
                    owner.dragTargetIndex = -1;
                    owner.dragGhostValid = false;
                    dragStarted = false;
                    owner.cardCanvas.repaint();
                    return true;
                }
                const int count = static_cast<int> (owner.cardWidgets.size());
                if (key.getModifiers().isShiftDown()
                    && (key.getKeyCode() == juce::KeyPress::leftKey || key.getKeyCode() == juce::KeyPress::upKey))
                {
                    if (index > 0 && owner.callbacks.onReorderCard)
                        owner.callbacks.onReorderCard (index, index - 1);
                    return true;
                }
                if (key.getModifiers().isShiftDown()
                    && (key.getKeyCode() == juce::KeyPress::rightKey || key.getKeyCode() == juce::KeyPress::downKey))
                {
                    if (index + 1 < count && owner.callbacks.onReorderCard)
                        owner.callbacks.onReorderCard (index, index + 1);
                    return true;
                }
                if (key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey)
                {
                    if (index > 0)
                        owner.focusAndSelectCard (index - 1);
                    return true;
                }
                if (key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey)
                {
                    if (index + 1 < count)
                        owner.focusAndSelectCard (index + 1);
                    return true;
                }
                if (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey)
                {
                    owner.focusAndSelectCard (index);
                    return true;
                }
                if (key.isKeyCode ('B') || key.isKeyCode ('b'))
                {
                    if (owner.callbacks.onToggleBypass)
                        owner.callbacks.onToggleBypass (index);
                    return true;
                }
                if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
                {
                    if (owner.callbacks.onRemoveCard)
                        owner.callbacks.onRemoveCard (index);
                    return true;
                }
                return false;
            }

        private:
            int index = 0;
            RackCardModel model;
            RackStripComponent& owner;
            bool selected = false;
            bool hovered = false;
            bool pressed = false;
            bool dragStarted = false;
            bool canDragReorder = true;
            juce::Point<int> longPressPointerInCanvas {};
        };

        void rebuildCardWidgets()
        {
            cardWidgets.clear();
            cardCanvas.removeAllChildren();
            for (int i = 0; i < static_cast<int> (cards.size()); ++i)
            {
                auto w = std::make_unique<CardButton> (
                    i, cards[static_cast<std::size_t> (i)], *this);
                w->setSelected (i == selectedIndex);
                cardCanvas.addAndMakeVisible (*w);
                cardWidgets.push_back (std::move (w));
            }
        }

        class DockButton final : public juce::TextButton
        {
        public:
            bool isAdd = false;
            bool darkTheme = true;
            juce::Colour bgCol { 0xff161c24 };
            juce::Colour borderCol { 0xff27313f };
            juce::Colour textCol { 0xffe8eef6 };
            juce::Colour mutedCol { 0xff8c99ad };
            juce::Colour accentCol { 0xff34d399 };

            void paintButton (juce::Graphics& g,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
            {
                auto r = getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 1.2f : 0.5f);
                const bool on = getToggleState();
                auto base = on ? bgCol.interpolatedWith (accentCol, 0.18f) : bgCol;
                if (shouldDrawButtonAsDown)
                    base = base.darker (0.10f);
                else if (shouldDrawButtonAsHighlighted)
                    base = darkTheme ? base.brighter (0.08f) : base.darker (0.04f);

                juce::ColourGradient grad (darkTheme ? base.brighter (0.05f) : base, r.getX(), r.getY(),
                                           base.darker (0.06f), r.getX(), r.getBottom(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (r, 7.0f);

                if (darkTheme)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.05f));
                    g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f),
                                          r.getX() + 6.0f, r.getRight() - 6.0f);
                }

                const bool focused = hasKeyboardFocus (false);
                g.setColour (focused ? accentCol
                                     : (on ? accentCol.withAlpha (0.82f)
                                           : borderCol.withAlpha (shouldDrawButtonAsHighlighted ? 0.65f : 0.42f)));
                g.drawRoundedRectangle (r, 7.0f, focused ? 2.0f : (on ? 1.3f : 1.0f));

                const auto ink = on ? textCol : (shouldDrawButtonAsHighlighted ? textCol : textCol.withAlpha (0.90f));
                g.setColour (ink);

                if (isAdd && getButtonText() == "+")
                {
                    const float cx = r.getCentreX();
                    const float cy = r.getCentreY();
                    const float arm = 5.5f;
                    g.drawLine (cx - arm, cy, cx + arm, cy, 1.75f);
                    g.drawLine (cx, cy - arm, cx, cy + arm, 1.75f);
                }
                else if (! isAdd)
                {
                    // Clean studio 3-bar stack icon + "ALL"
                    const float ix = r.getX() + 9.0f;
                    const float cy = r.getCentreY();
                    g.setColour (on ? accentCol : (darkTheme ? mutedCol.brighter (0.2f) : mutedCol));
                    for (int k = -1; k <= 1; ++k)
                    {
                        const float ly = cy + static_cast<float> (k) * 3.4f;
                        g.drawLine (ix, ly, ix + 8.0f, ly, 1.3f);
                    }
                    g.setColour (ink);
                    auto allFont = j37panel::panelFont (10.5f, juce::Font::bold);
                    allFont.setExtraKerningFactor (0.06f);
                    g.setFont (allFont);
                    g.drawText (getButtonText(),
                                r.withTrimmedLeft (19.0f).withTrimmedRight (4.0f).toNearestInt(),
                                juce::Justification::centredLeft, false);
                }
                else
                {
                    g.setFont (j37panel::panelFont (11.5f, juce::Font::bold));
                    g.drawText (getButtonText(), r.toNearestInt(), juce::Justification::centred, true);
                }
            }
        };

        Callbacks callbacks;
        UiFormFactor formFactor = UiFormFactor::desktopStandard;
        std::vector<RackCardModel> cards;
        int selectedIndex = 0;
        bool expandedAll = false;
        int dragSourceIndex = -1;
        int dragTargetIndex = -1;
        bool dragGhostValid = false;
        juce::Point<int> dragPointerInCanvas {};
        juce::Viewport viewport;
        CardCanvas cardCanvas { *this };
        std::vector<std::unique_ptr<CardButton>> cardWidgets;
        DockButton addButton;
        DockButton allButton;
        juce::Colour surfaceBg { 0xff0f1318 };
        juce::Colour cardBg { 0xff161c24 };
        juce::Colour cardSelectedBg { 0xff1a242b };
        juce::Colour borderCol { 0xff27313f };
        juce::Colour textPrimary { 0xffe8eef6 };
        juce::Colour textMuted { 0xff8c99ad };
        juce::Colour accentCol { 0xff34d399 };
    };
}
