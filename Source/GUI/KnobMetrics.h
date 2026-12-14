// =============================================================================
//  The knob's radial budget: how much of a cell a knob's rings may take.
//
//  Moved out of PluginEditor.cpp - the prose below and the arithmetic with it -
//  because it is called from two files that no longer share one: the editor's own
//  strip solver in resized(), and J37LookAndFeel::drawRotarySlider, which is
//  Source/GUI/J37LookAndFeel.cpp. A file-local function could not be called from
//  both, and a copy of this one in each would be the drift the layout harness
//  exists to catch - tests/layout now compiles THIS header rather than the text it
//  used to cut out of the editor.
//
//  It does not include JUCE, deliberately, and that is what makes the harness
//  possible: what it uses is juce::jmin, juce::jmax and juce::jlimit, which the
//  plugin's own module headers declare (PluginProcessor.h is the includer in the plugin) and the harness's stub declares in its own
//  words. It is the same arrangement Source/DSP/J37Math.h states for the DSP
//  headers - a header that pulls JUCE in could not be compiled there at all, and a
//  header that can only be compiled by the plugin cannot be measured by a harness.
// =============================================================================
#pragma once

#include <cmath>

namespace j37panel
{
    struct KnobPerspective
    {
        float squashX = 1.0f;
        float squashY = 1.0f;
        float tilt = 0.0f;
        float wall = 0.0f;
        float lean = 0.0f;
    };

    inline KnobPerspective computeKnobPerspective (float dx, float dy) noexcept
    {
        KnobPerspective view;
        dx = juce::jlimit (-1.0f, 1.0f, dx);
        dy = juce::jlimit (-1.0f, 1.0f, dy);

        view.tilt = juce::jlimit (0.0f, 1.0f,
                                  std::sqrt (dx * dx + dy * dy) * 0.70710678f);

        // Foreshortening is the ANGLE a knob is seen at, and on a panel looked at
        // from in front that angle is how far the knob stands from the centre - not
        // how far down it stands. Measured down the panel alone, the bottom row of
        // a tall page came out 1.45 times as wide as it was tall with a cap a fifth
        // smaller than the row above it, which is the shape that reads as "the
        // lower knobs are wider": a strip of beads pressed flat rather than the
        // same hardware further away. Tilt carries both axes, and the two squashes
        // are kept within a fifth of each other, so a knob further from the eye is
        // a SMALLER knob - foreshortened, still round enough to be a knob - and two
        // knobs the same distance from the centre are seen at the same angle
        // whichever side of it they are on.
        view.squashY = juce::jlimit (0.74f, 1.0f, 0.92f - 0.20f * view.tilt);
        view.squashX = juce::jlimit (0.80f, 1.0f, 0.95f - 0.10f * view.tilt);
        view.wall = juce::jlimit (0.0f, 1.0f, 0.08f + 0.28f * view.tilt);
        view.lean = dx;
        return view;
    }

    struct KnobMetrics
    {
        float paintCeiling = 0.0f;    // half the paint area's short side
        float faceCeiling = 0.0f;     // the largest the cap's face may be
        float radius = 0.0f;          // the cap's face
        float collar = 0.0f;          // the knurled collar around it
        float ring = 0.0f;            // the scale groove's centre line
        float tickGap = 0.0f;         // groove -> a major mark's inner end
        float tickLength = 0.0f;
        float tickClearance = 0.0f;   // what a mark keeps clear of the ceiling
        float minorGap = 0.0f;
        float minorLength = 0.0f;
        float minorClearance = 0.0f;
        int   tickIntervals = 12;
    };

    inline KnobMetrics computeKnobMetrics (float width, float height, float wall) noexcept
    {
        KnobMetrics m;

        const auto shortSide = juce::jmin (width, height);
        const auto halfWidth  = width  * 0.5f - 2.0f;
        const auto halfHeight = height * 0.5f - 2.0f;

        m.paintCeiling = shortSide * 0.5f;
        m.faceCeiling  = shortSide * 0.34f;

        // The marks' own weights, and the clearance each keeps from the ceiling.
        m.tickLength = 5.0f;
        m.tickClearance = 4.0f;
        m.minorLength = 2.5f;
        m.minorClearance = 2.0f;

        // The side wall comes out of the SAME budget as the face: a knob nearer
        // the viewer shows more of its own side and a SMALLER top face, so the cap
        // is what gives way and no knob row marches out of its cells.
        const auto wallFraction = 0.12f + 0.40f * wall;
        const auto collarAllowance = juce::jmax (2.2f, m.faceCeiling * 0.10f);

        //  The groove's ceiling is the cell's FREE WIDTH as well as its height, not
        //  the face's own size plus a collar's worth of air.
        //
        //  Measured against the face alone, a cell that is wider than it is tall
        //  capped its knob by the height and threw the width away: the MODELS page's
        //  two knobs sat in 345 x 320 cells and drew a 190 px knob, with as much
        //  empty metal round the disc as there was disc - which reads as a knob
        //  floating in a hole, and is the vertical gap between the caption, the knob
        //  and its readout the page was reported for. The groove may now reach into
        //  that free width, so a wide cell draws a knob that fills it and the strip
        //  has nothing left to leave empty.
        //
        //  The marks are the one thing the groove may not take: the gap to the first
        //  mark, the mark itself and its clearance all have to stay inside the cell,
        //  and that reserve is taken off the groove's ceiling BEFORE the groove is
        //  solved from it - otherwise the groove grows into the only space the scale
        //  has and the marks come out as stubs against it. It is a fixed 12 px at
        //  every size because it is a 2.5 px gap, a 5 px mark and 4 px of clearance,
        //  none of which scales with the knob. A square cell is unaffected - its own height ceiling is already
        //  below the face's, so the `jmax` keeps the old groove - which is why the
        //  dense pages (BASIC, RECORD, COMP) draw exactly what they drew before.
        const auto markReserve = 12.0f;
        const auto freeCeiling = juce::jmin (halfWidth, halfHeight - markReserve);
        const auto ringCeiling =
            juce::jmin (juce::jmax (freeCeiling, m.faceCeiling + 8.0f), halfHeight);

        m.radius = juce::jmin (m.faceCeiling,
            juce::jmax (2.0f, (ringCeiling - 1.5f - collarAllowance) / (1.0f + 1.15f * wallFraction)));
        m.collar = m.radius + juce::jmax (2.2f, m.radius * 0.10f);
        m.ring = juce::jmin (m.collar + juce::jmax (3.2f, m.collar * 0.064f), halfWidth, halfHeight);

        // The marks hang off the groove by a share of the groove's own radius, so
        // the scale keeps its shape at every size.
        m.tickGap  = juce::jmax (2.5f, m.ring * 0.08f);
        m.minorGap = m.tickGap + juce::jmax (1.0f, m.ring * 0.02f);

        m.tickIntervals = m.radius > 26.0f ? 24 : 12;

        return m;
    }
}
