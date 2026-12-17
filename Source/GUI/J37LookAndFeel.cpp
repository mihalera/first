// =============================================================================
//  The two look-and-feels, and the shared arithmetic they place text with.
//
//  Moved out of PluginEditor.cpp whole, prose and all, by matching its exact
//  text: every drawing routine, every comment that says why a gradient is
//  where it is, and the combo-box inset the two classes solve together. The
//  class declarations and their inline bodies stayed in PluginEditor.h, where
//  they were - this file is the half that draws.
// =============================================================================

#include "GUI/ChipCaption.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelTabs.h"
#include "PluginEditor.h"
#include <cmath>
#include <cstring>

// The knob's radial budget, which drawRotarySlider solves the cap, the groove and
// the marks inside. It is Source/GUI/KnobMetrics.h: called from here and from the
// editor's own strip solver, so it could not stay file-local to PluginEditor.cpp.
#include "GUI/KnobMetrics.h"

using j37panel::KnobMetrics;
using j37panel::computeKnobMetrics;

// The panel's own tables and palette names, said unqualified below as they
// were said in PluginEditor.cpp:
using j37panel::fillCylinderBarrel;
using j37panel::fillLitDome;
using j37panel::paletteForTheme;
using j37panel::principleColour;
using j37panel::principleOf;
using j37panel::shrinkingFont;

//==============================================================================
void J37LookAndFeel::drawRotarySlider (juce::Graphics& g,
                                       int x, int y, int width, int height,
                                       float sliderPos,
                                       const float rotaryStartAngle,
                                       const float rotaryEndAngle,
                                       juce::Slider& slider)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                 static_cast<float> (y),
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (4.0f);

    if (flatGaugeMode)
    {
        // P4 (§9.1 & §15.8): Modern flat 270-degree Gauge with zero perspective squash,
        // clean flat inner disc, rounded track & accent arc, radial pointer, and 2 px focus ring.
        const auto centre = bounds.getCentre();
        const float outerR = juce::jmax (8.0f, juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f);
        const float strokeW = juce::jlimit (2.6f, 4.4f, outerR * 0.16f);
        const float innerR = juce::jmax (4.0f, outerR - strokeW - 2.0f);
        const float angle = juce::jmap (sliderPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);
        const float screenAngle = angle - juce::MathConstants<float>::halfPi;

        auto accent = palette.accent;
        if (const int principle = principleOf (slider); principle >= 0)
            accent = principleColour (principle, isDarkTheme());

        const bool hovered = slider.isMouseOverOrDragging();
        const bool enabled = slider.isEnabled();
        if (! enabled)
            accent = palette.secondary.withAlpha (0.45f);

        // Background track arc (270 degrees)
        juce::Path trackArc;
        trackArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                                rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (palette.border.withAlpha (enabled ? 0.55f : 0.25f));
        g.strokePath (trackArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

        // Live value arc
        if (sliderPos > 0.001f)
        {
            juce::Path valueArc;
            valueArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                                    rotaryStartAngle, angle, true);
            g.setColour (hovered ? accent.brighter (0.18f) : accent);
            g.strokePath (valueArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }

        // Clean flat inner disc
        const auto disc = juce::Rectangle<float> (centre.x - innerR, centre.y - innerR,
                                                  innerR * 2.0f, innerR * 2.0f);
        g.setColour (hovered ? palette.raised.brighter (0.08f) : palette.raised);
        g.fillEllipse (disc);
        g.setColour (palette.border.withAlpha (hovered ? 0.85f : 0.5f));
        g.drawEllipse (disc, 1.0f);

        // Crisp radial pointer
        const float ptrStart = innerR * 0.25f;
        const float ptrEnd = innerR * 0.86f;
        const float cosA = std::cos (screenAngle);
        const float sinA = std::sin (screenAngle);
        g.setColour (enabled ? palette.text : palette.secondary);
        g.drawLine (centre.x + cosA * ptrStart, centre.y + sinA * ptrStart,
                    centre.x + cosA * ptrEnd, centre.y + sinA * ptrEnd,
                    juce::jlimit (1.6f, 2.4f, strokeW * 0.55f));

        // 2 px focus-visible ring at 2 px offset (§9.1 & §9.5)
        if (slider.hasKeyboardFocus (false))
        {
            g.setColour (accent);
            g.drawEllipse (bounds.expanded (1.0f), 2.0f);
        }
        return;
    }

    // Everything a knob is made of lives inside the rectangle the layout gave
    // it, six pixels in. The radius solve below is what keeps the SOLID parts
    // (cap, collar, skirt, wall) inside that rectangle - it takes the side wall
    // out of the same budget as the face for exactly this reason - and this
    // ceiling is what keeps the two parts that are NOT hardware inside it too:
    // the tick marks, which are the furthest thing the scale draws, and the soft
    // halos, which are light and were the one thing allowed to spill. At the
    // minimum panel size a knob's ticks reached seven pixels past its own
    // rectangle and its halo twenty - far enough to land on the value readout
    // under it and on the member band under that, which is where a knob's arc
    // was seen standing on the switch beside it. The number itself, and every
    // ceiling measured from it, is solved below by computeKnobMetrics - this
    // comment describes one budget rather than five local constants.

    // The camera. A knob's top face is a disc, and a disc seen from anywhere
    // other than directly overhead is an ELLIPSE - flatter the nearer the near
    // edge of the panel it sits. Every term below is drawn as a circle about
    // the knob's own centre and the whole assembly is then squashed by one
    // transform, so the cap, its collar, its grooves, its rings and its ticks
    // all foreshorten TOGETHER, at this knob's angle, instead of the cap alone
    // being scaled while the ring around it stayed round. That single fact is
    // the difference between a row of hardware and a row of discs.
    // The knob's bounds place its ring and its cap, but only its POSITION on the
    // panel decides the angle they are seen from - so the slider comes with them.
    const auto view = perspectiveFor (bounds, slider);
    const auto centre = view.centre;
    g.saveState();
    // Clipped to the knob's own rectangle, so the ceiling above is a guarantee
    // rather than a hope: whatever the halo, the tracer's glow or a later
    // addition does, nothing this routine paints can reach the next cell. The
    // clip is opened before the camera transform, so it is the control's
    // rectangle in the panel - not a rectangle that foreshortens with it.
    g.reduceClipRegion (bounds.toNearestInt());
    g.addTransform (juce::AffineTransform (
                        view.squashX, 0.0f,
                        centre.x * (1.0f - view.squashX),
                        0.0f, view.squashY,
                        centre.y * (1.0f - view.squashY)));
    // The track ring and the tick marks live OUTSIDE the knob face, and DRIVE's
    // cells are WIDER than they are tall: an unconstrained ring was taller than
    // the cell, so the rasteriser clipped its top and bottom and the surviving
    // left/right fragments read as broken crescents - the "crooked toggles" on the
    // DRIVE page. Every ring in the assembly is therefore solved against the
    // half-extent the cell can actually show (see computeKnobMetrics), and the cap
    // takes what is left, so the whole thing stays concentric and fully visible at
    // every cell shape.
    // Every ceiling, and the cap, the collar, the groove and the marks that are
    // measured from it, in one call: see computeKnobMetrics above for what the
    // numbers are and why the groove is measured from the collar.
    const auto metrics = computeKnobMetrics (bounds.getWidth(), bounds.getHeight(), view.wall);
    const auto paintCeiling = metrics.paintCeiling;
    const auto radius = metrics.radius;
    const auto outerRadius = metrics.ring;

    // The side wall, as a fraction of the cap: what the skirt below is drawn
    // from, and the same term the metrics solved the cap against.
    const auto wallFraction = 0.12f + 0.40f * view.wall;
    const auto angle = juce::jmap (sliderPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);
    // JUCE's Path::addCentredArc measures clockwise from 12 o'clock and places a
    // point at (sin(angle), -cos(angle)). Convert that same angle to ordinary screen
    // coordinates for the tracer, ticks and pointer; using cos(angle), sin(angle)
    // directly rotates every indicator by 90 degrees and makes the arc look crooked.
    const auto screenAngle = angle - juce::MathConstants<float>::halfPi;

    // Hover feedback, NAM-style: a knob under the pointer lights its halo and
    // its face rim BEFORE the compressor breathes - the panel answers the
    // mouse first and the audio second, which is what makes hardware feel
    // awake. The boost is small enough that the activity glow still dominates
    // when the machine is working.
    const auto hovered = slider.isMouseOver() || slider.isMouseButtonDown();

    // Which principle this knob IS, if it is one of the nine SOURCE controls.
    // The editor registers each SOURCE slider against its machine where the
    // knobs are built (see J37LookAndFeel::registerPrincipleKnob), so the knob
    // carries its own identity rather than this paint routine holding a second
    // table of which control is which: one place to change when a knob moves,
    // and none to change when a paint routine does.
    const auto principle = principleOf (slider);
    const auto accent = principle >= 0 ? principleColour (principle, isDarkTheme())
                                       : palette.accent;

    //------------------------------------------------------------------
    //  Animation layer 1: a soft halo that breathes with the compressor
    //  activity, plus a slow pulse so the panel never looks frozen.
    //------------------------------------------------------------------
    // The phase is this knob's OWN, derived from where it stands on the panel.
    // Every halo used to ride the one shared phase, so a page of twelve knobs
    // brightened and dimmed in lockstep - which the eye reads as a global
    // flicker, because it IS one. Offset by position, the same nine lines of
    // drawing read as a panel with current running through it.
    const auto knobPosition = offsetToTopLevel (slider);
    const auto breathPhase = animationPhase
                             + knobPosition.x * 0.031f + knobPosition.y * 0.017f;
    const auto breath = 0.5f + 0.5f * std::sin (breathPhase);
    const auto haloAlpha = 0.05f + (hovered ? 0.06f : 0.0f)
                               + activity * 0.20f * (0.6f + 0.4f * breath);
    if (haloAlpha > 0.01f)
    {
#if J37_HAS_MELATONIN_BLUR
        // melatonin_blur draws the halo as one real blurred shadow rather than a
        // stack of stroked rings. The API renders a Path, and the shadow is cached
        // against that path, so the glow costs one blur the first time the radius
        // changes and is reused on every frame after that.
        melatonin::DropShadow glow;
        glow.setColor (accent.withAlpha (haloAlpha));
        // The blur radius is what decides how far this light reaches past the
        // cap, so it is solved from the room left to the ceiling rather than
        // fixed: the halo is as big as its cell allows and no bigger.
        const auto glowRadius = 6.0f + (hovered ? 3.0f : 0.0f) + activity * 6.0f * breath;
        glow.setRadius (juce::jmax (2.0f, juce::jmin (glowRadius, paintCeiling - radius)));

        juce::Path haloPath;
        haloPath.addEllipse (centre.x - radius, centre.y - radius,
                             radius * 2.0f, radius * 2.0f);
        glow.render (g, haloPath);
#else
        for (int ring = 3; ring >= 1; --ring)
        {
            const auto haloRadius = juce::jmin (outerRadius + static_cast<float> (ring) * 5.0f
                                                    + activity * 4.0f * breath,
                                                paintCeiling);
            g.setColour (accent.withAlpha (haloAlpha / static_cast<float> (ring)));
            g.drawEllipse (centre.x - haloRadius, centre.y - haloRadius,
                           haloRadius * 2.0f, haloRadius * 2.0f, 1.6f);
        }
#endif
    }

    // The knob is let INTO the panel rather than sitting on it, so the plate
    // around it is milled down a step. A dark seat ring with a lit upper-left
    // lip is what says "recessed"; before this the cap stood on a flat disc and
    // looked stuck there rather than fitted into anything.
    const auto seatRadius = outerRadius + 2.5f;
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (centre.x - seatRadius, centre.y - seatRadius,
                   seatRadius * 2.0f, seatRadius * 2.0f);
    juce::Path seatLip;
    seatLip.addCentredArc (centre.x, centre.y, seatRadius - 0.7f, seatRadius - 0.7f, 0.0f,
                           5.30f, 2.05f, true);
    g.setColour (palette.panel.brighter (0.22f).withAlpha (0.30f));
    g.strokePath (seatLip, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    // The scale is a GROOVE cut into that seat, not a line printed on it: a
    // dark channel with a lit floor along its upper lip, so the arc sits down
    // inside the metal instead of floating over it.
    juce::Path scaleTrack, scaleFloor;
    scaleTrack.addCentredArc (centre.x, centre.y, outerRadius, outerRadius, 0.0f,
                              rotaryStartAngle, rotaryEndAngle, true);
    scaleFloor.addCentredArc (centre.x, centre.y, outerRadius - 0.9f, outerRadius - 0.9f, 0.0f,
                              rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.34f));
    g.strokePath (scaleTrack, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
    g.setColour (palette.knobEdge.withAlpha (0.85f));
    g.strokePath (scaleFloor, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

    // The live arc is a lit bar IN that groove, so it takes the same two terms
    // plus a bright core: a wide saturated shoulder for the bar's own shadowed
    // side, a narrower saturated core, and a near-white filament riding it -
    // three lines rather than one because one line is a highlighter and three
    // is an indicator lamp behind a diffuser.
    juce::Path activeTrack, activeCore;
    activeTrack.addCentredArc (centre.x, centre.y, outerRadius, outerRadius, 0.0f,
                               rotaryStartAngle, angle, true);
    activeCore.addCentredArc (centre.x, centre.y - 0.6f, outerRadius, outerRadius, 0.0f,
                              rotaryStartAngle, angle, true);
    g.setColour (accent.darker (0.50f).withAlpha (0.90f));
    g.strokePath (activeTrack, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (activeTrack, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    g.setColour (accent.brighter (0.45f).withAlpha (0.80f));
    g.strokePath (activeCore, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

    // The tracer dot - the lit bead riding the end of the active arc - is the
    // LAST thing the knob draws, over its own cap: see below, after the hub. It
    // used to be painted here, and the collar is drawn after this point, so the
    // bead's inner half was under the collar at every size - a light that is
    // three-quarters of a circle is a light that reads as clipped metal. It is
    // still drawn inside the camera transform (with the hub), so it squashes
    // with the groove it rides rather than staying round on a foreshortened
    // scale.

    //------------------------------------------------------------------
    //  Animation layer 2: the scale ticks tremble with the transport
    //  drift, so wow and flutter are visible as well as audible.
    //------------------------------------------------------------------
    const auto driftWobble = (drift - 0.5f) * 2.0f;
    const auto tickIntervals = metrics.tickIntervals;
    const auto majorEvery = tickIntervals / 12;

    for (int tick = 0; tick <= tickIntervals; ++tick)
    {
        const auto tickAngle = juce::jmap (static_cast<float> (tick), 0.0f,
                                           static_cast<float> (tickIntervals),
                                           rotaryStartAngle, rotaryEndAngle);
        const auto tickScreenAngle = tickAngle - juce::MathConstants<float>::halfPi;
        const auto major = tick % majorEvery == 0;
        const auto tremble = std::sin (tickScreenAngle * 3.0f + animationPhase * 1.7f)
                             * driftWobble * 1.3f;
        // The marks hang off the groove by the groove's own proportions and stop
        // at the ceiling, so the scale keeps its shape at every knob size instead
        // of being a comb on a big one and a stub on a small one (see
        // computeKnobMetrics). The two weights are also readable at last: the
        // minor weight used to be 0.42 alpha at 0.8 px, which measures 1.8:1
        // against the ivory panel - below the 3:1 a graphic needs, and the reason
        // a thirteen-mark scale read as five marks.
        const auto innerRadius = juce::jmin (outerRadius + (major ? metrics.tickGap : metrics.minorGap) + tremble,
                                             paintCeiling - (major ? metrics.tickClearance
                                                                   : metrics.minorClearance));
        const auto outerTickRadius = juce::jmin (innerRadius + (major ? metrics.tickLength
                                                                       : metrics.minorLength),
                                                 paintCeiling);
        const auto inner = centre + juce::Point<float> (std::cos (tickScreenAngle) * innerRadius,
                                                        std::sin (tickScreenAngle) * innerRadius);
        const auto outer = centre + juce::Point<float> (std::cos (tickScreenAngle) * outerTickRadius,
                                                        std::sin (tickScreenAngle) * outerTickRadius);
        g.setColour (palette.knobEdge.withAlpha (major ? 0.78f : 0.58f));
        g.drawLine (inner.x, inner.y, outer.x, outer.y, major ? 1.2f : 1.0f);
    }

    // The neutral mark. On a control whose range straddles zero - every trim,
    // every EQ band, the polarity of a side channel - the scale has no reference
    // point without it: every mark on it says "a division", and not one of them
    // says "this is zero". It sits at the range's mid angle (which on this rotary
    // convention is 9 o'clock, the same place the pointer stands at half travel)
    // and it is drawn in the knob's own accent, because it is the one mark that
    // means something other than a graduation.
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
    {
        const auto neutralAngle = juce::jmap (0.5f, 0.0f, 1.0f,
                                              rotaryStartAngle, rotaryEndAngle)
                                  - juce::MathConstants<float>::halfPi;
        const auto neutralCos = std::cos (neutralAngle), neutralSin = std::sin (neutralAngle);
        const auto neutralInner = juce::jmin (outerRadius + metrics.tickGap,
                                              paintCeiling - metrics.tickClearance);
        const auto neutralOuter = juce::jmin (neutralInner + metrics.tickLength, paintCeiling);

        // A dark line under it first, so the mark reads as cut into the plate on
        // the themes where the accent is close to the panel's own value.
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (centre.x + neutralCos * neutralInner, centre.y + neutralSin * neutralInner,
                    centre.x + neutralCos * neutralOuter, centre.y + neutralSin * neutralOuter, 2.6f);
        g.setColour (accent.withAlpha (0.90f));
        g.drawLine (centre.x + neutralCos * neutralInner, centre.y + neutralSin * neutralInner,
                    centre.x + neutralCos * neutralOuter, centre.y + neutralSin * neutralOuter, 1.4f);
    }

    //----------------------------------------------------------------------
    //  The cap. This is the piece the panel is judged on, so it is built as a
    //  piece of hardware rather than as a shaded disc: a shadow it casts on the
    //  panel, a KNURLED collar - the fine teeth a machined knob is gripped by -
    //  a domed top lit from the same up-and-left source as the panels and the
    //  screws, a bright bevel arc where that dome turns into the light and a
    //  dark one where it turns away, and a tapered indicator that casts its own
    //  one-pixel shadow onto the dome.
    //
    //  Every term is drawn from the palette, so metal reads as steel, charcoal
    //  as bakelite and ivory as brass without a second drawing path - the only
    //  thing that is not palette-driven is the accent, and that is the one thing
    //  that is SUPPOSED to differ between knobs (the nine principles).
    //----------------------------------------------------------------------
    const auto collarRadius = metrics.collar;

    // The shadow first, so everything else sits on top of it. The light is up
    // and left (as everywhere else on this panel), so the shadow falls down and
    // to the right - a shadow that fell the other way read as a glow.
#if J37_HAS_MELATONIN_BLUR
    {
        melatonin::DropShadow capShadow;
        capShadow.setColor (juce::Colours::black.withAlpha (0.34f));
        capShadow.setRadius (radius * 0.5f + 2.0f);

        juce::Path capPath;
        capPath.addEllipse (centre.x - collarRadius + 1.5f, centre.y - collarRadius + 2.0f,
                            collarRadius * 2.0f, collarRadius * 2.0f);
        capShadow.render (g, capPath);
    }
#else
    for (int layer = 3; layer >= 1; --layer)
    {
        const auto spread = static_cast<float> (layer) * 1.1f;
        g.setColour (juce::Colours::black.withAlpha (0.040f));
        g.fillEllipse (centre.x - collarRadius + spread * 0.5f,
                       centre.y - collarRadius + spread,
                       collarRadius * 2.0f, collarRadius * 2.0f);
    }
#endif

    // The knob's own THICKNESS. Seen from above and a little to the front, a
    // real cap shows a sliver of its side wall below the top face, and that
    // sliver is most of what tells the eye the part has depth - without it the
    // cap and its shadow describe a disc floating over the panel. One ellipse
    // pushed down and shaded top-to-bottom, drawn BEFORE the collar so the
    // collar's rim overlaps its upper edge and only the lower crescent shows.
    const auto skirt = radius * wallFraction * 1.15f;
    juce::ColourGradient skirtShade (palette.knobEdge.darker (0.16f), centre.x,
                                     centre.y + collarRadius - skirt,
                                     palette.knobEdge.darker (0.62f), centre.x,
                                     centre.y + collarRadius + skirt * 2.4f, false);
    skirtShade.addColour (0.50f, palette.knobEdge.darker (0.38f));
    g.setGradientFill (skirtShade);
    g.fillEllipse (centre.x - collarRadius, centre.y - collarRadius + skirt,
                   collarRadius * 2.0f, collarRadius * 2.0f);

    // The collar: a ring of metal, shaded top-to-bottom like the switch barrels
    // (fillCylinderBarrel's profile) so the two families of hardware on this
    // panel are lit by the same lamp.
    juce::ColourGradient collar (palette.knobEdge.brighter (0.12f), centre.x,
                                 centre.y - collarRadius,
                                 palette.knobEdge.darker (0.38f), centre.x,
                                 centre.y + collarRadius, false);
    collar.addColour (0.40f, palette.knobEdge);
    g.setGradientFill (collar);
    g.fillEllipse (centre.x - collarRadius, centre.y - collarRadius,
                   collarRadius * 2.0f, collarRadius * 2.0f);

    // The knurl. Each tooth is one short radial line whose brightness comes from
    // the cosine between its own surface normal and the panel's light, so the
    // teeth catch the light on one side and fall into shadow on the other - the
    // same arithmetic the barrel shading uses, applied per tooth. Teeth scale
    // with the knob, because a fixed count on a 14 px knob is a solid ring and
    // on a 40 px knob is a comb.
    const auto teeth = juce::jlimit (16, 44, juce::roundToInt (collarRadius * 1.15f));
    for (int tooth = 0; tooth < teeth; ++tooth)
    {
        const auto a = static_cast<float> (tooth) / static_cast<float> (teeth)
                       * juce::MathConstants<float>::twoPi;
        const auto ca = std::cos (a), sa = std::sin (a);
        const auto facing = -0.55f * ca - 0.83f * sa;   // light from up and left
        const auto shade = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * facing);

        g.setColour (palette.knobEdge.darker (0.55f)
                         .interpolatedWith (palette.knobHighlight.brighter (0.08f), shade)
                         .withAlpha (0.5f));
        g.drawLine (centre.x + ca * (radius + 0.5f), centre.y + sa * (radius + 0.5f),
                    centre.x + ca * (collarRadius + 0.5f), centre.y + sa * (collarRadius + 0.5f),
                    0.9f);
    }

    // The dome: body, terminator, specular and bounce in one call - see
    // fillLitDome for why all four, and why a radial gradient alone leaves the
    // cap looking like a sticker.
    fillLitDome (g, centre, radius, palette.knobFace, palette.knobHighlight,
                 palette.knobEdge.darker (0.26f), hovered ? 1.15f : 1.0f);

    // The turning grooves. A real cap is faced off on a lathe and the tool
    // leaves concentric ridges on it; they catch the lamp on the side facing
    // it and vanish on the other, which is most of the difference between
    // "metal" and "grey disc". Six rings, alternating light and dark, thinning
    // toward the rim where the face has turned away from the tool - a ring that
    // keeps its full strength all the way out flattens the dome again.
    for (int ring = 1; ring <= 6; ++ring)
    {
        const auto t = static_cast<float> (ring) / 7.0f;
        const auto ringRadius = radius * (0.22f + t * 0.76f);
        const auto fade = 1.0f - t * 0.55f;
        g.setColour ((ring % 2 == 0 ? palette.knobHighlight : palette.knobEdge)
                         .withAlpha ((ring % 2 == 0 ? 0.10f : 0.17f) * fade));
        g.drawEllipse (centre.x - ringRadius, centre.y - ringRadius,
                       ringRadius * 2.0f, ringRadius * 2.0f, 0.7f);
    }

    // The bevel: the dome's own rim, one pixel in, bright where it turns up into
    // the light and dark where it turns away. Two arcs rather than an outline,
    // because an outline would say "circle" where this says "turned edge".
    juce::Path bevelLit, bevelShade;
    bevelLit.addCentredArc (centre.x, centre.y, radius - 0.8f, radius - 0.8f, 0.0f,
                            5.25f, 1.05f, true);
    bevelShade.addCentredArc (centre.x, centre.y, radius - 0.8f, radius - 0.8f, 0.0f,
                              2.10f, 4.19f, true);
    g.setColour (palette.knobHighlight.withAlpha (hovered ? 0.80f : 0.58f));
    g.strokePath (bevelLit, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    g.setColour (palette.readout.withAlpha (0.42f));
    g.strokePath (bevelShade, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

    // The bounce along the shadow-side rim. The shade the bevel draws is not the
    // last word on that arc: without a faint lit line at the very edge under it,
    // the rim dies to black and the cap loses the thickness the skirt gave it.
    juce::Path rimBounce;
    rimBounce.addCentredArc (centre.x, centre.y, radius - 0.9f, radius - 0.9f, 0.0f,
                             2.05f, 4.30f, true);
    g.setColour (palette.knobHighlight.withAlpha (0.18f));
    g.strokePath (rimBounce, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

    // The inner step: a second, smaller dome standing proud of the first. It is
    // what makes the cap read as turned from a blank with a step in it rather
    // than as one disc with a gradient on it - and it gets the same four
    // lighting terms as the face, because a step is a step, not a flat disc
    // pasted inside a flat one. The dark ring under it is the occlusion where
    // it rises out of the face, which is where its height comes from.
    const auto innerRadius = radius * 0.56f;
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.drawEllipse (centre.x - innerRadius - 0.7f, centre.y - innerRadius - 0.5f,
                   (innerRadius + 0.7f) * 2.0f, (innerRadius + 0.7f) * 2.0f, 1.1f);
    fillLitDome (g, centre, innerRadius, palette.knobFace.brighter (0.05f),
                 palette.knobHighlight.brighter (0.06f),
                 palette.knobFace.darker (0.32f), hovered ? 1.15f : 1.0f);
    g.setColour (palette.knobEdge.withAlpha (0.55f));
    g.drawEllipse (centre.x - innerRadius, centre.y - innerRadius,
                   innerRadius * 2.0f, innerRadius * 2.0f, 0.9f);

    // The glint: a small bright lozenge on the dome's lit shoulder, and the slow
    // specular sweep that keeps the cap alive under the pointer. Both are low
    // alpha - a real highlight is a FEW percent of the surface, and the old 10-16
    // percent sweep was the panel's only thing that ever looked wet.
    g.setColour (palette.knobHighlight.withAlpha (0.26f + (hovered ? 0.10f : 0.0f)));
    g.fillEllipse (centre.x - radius * 0.62f, centre.y - radius * 0.70f,
                   radius * 0.42f, radius * 0.26f);

    const auto sweepAngle = animationPhase * 0.6f;
    const auto sweepCentre = centre + juce::Point<float> (std::cos (sweepAngle) * radius * 0.40f,
                                                          std::sin (sweepAngle) * radius * 0.40f);
    g.setColour (palette.knobHighlight.withAlpha (0.05f + 0.04f * breath));
    g.fillEllipse (sweepCentre.x - radius * 0.36f, sweepCentre.y - radius * 0.36f,
                   radius * 0.72f, radius * 0.72f);

    // Static cap material is an optional face layer. The skirt, camera, tick ring
    // and animated pointer above/below it stay vector drawn; if the PNG is absent,
    // the complete procedural face already painted here remains visible.
    int capIndex = -1;
    if (juce::isPositiveAndBelow(currentTab, static_cast<int>(j37panel::tabSpecs.size()))) {
        const auto &page = j37panel::tabSpecs[static_cast<std::size_t>(currentTab)];
        if (page.family == 2) {
            if (std::strcmp(page.name, "DRIVE") == 0)
                capIndex = 5;
            else if (std::strcmp(page.name, "SHAPE") == 0)
                capIndex = 3;
            else if (std::strcmp(page.name, "MOTION") == 0)
                capIndex = 1;
            else if (std::strcmp(page.name, "PITCH") == 0)
                capIndex = 7;
        }
    }
    if (capIndex < 0) {
        switch (theme) {
        case j37panel::ThemeChoice::ivory:
            capIndex = 2;
            break;
        case j37panel::ThemeChoice::charcoal:
            capIndex = 0;
            break;
        case j37panel::ThemeChoice::metal:
            capIndex = 1;
            break;
        case j37panel::ThemeChoice::darkMetal:
            capIndex = 6;
            break;
        case j37panel::ThemeChoice::whiteMonster:
            capIndex = 4;
            break;
        case j37panel::ThemeChoice::user:
            capIndex = 7;
            break;
        }
    }

    const auto &capAtlas = j37panel::assets::cachedImage("knob_caps_png");
    if (capAtlas.isValid() && capAtlas.getWidth() >= 512 && capAtlas.getHeight() >= 256) {
        g.drawImage(capAtlas, juce::roundToInt(centre.x - radius),
                    juce::roundToInt(centre.y - radius), juce::roundToInt(radius * 2.0f),
                    juce::roundToInt(radius * 2.0f), (capIndex % 4) * 128, (capIndex / 4) * 128,
                    128, 128, true);
    }

    // The valve source knobs get a small heater mark. Its brightness comes only
    // from the visible source-mix control; the editor never reaches into DSP state.
    int tubeIndex = -1;
    const auto controlId = slider.getComponentID();
    if (controlId == "valve_source")
        tubeIndex = 0;
    else if (controlId == "pentode_source")
        tubeIndex = 1;
    else if (controlId == "triode_source")
        tubeIndex = 2;
    else if (controlId == "drive")
        tubeIndex = 3;
    const auto &tubeAtlas = j37panel::assets::cachedImage("tube_glow_maps_png");
    if (tubeIndex >= 0 && tubeAtlas.isValid() && tubeAtlas.getWidth() >= 512 &&
        tubeAtlas.getHeight() >= 256) {
        const auto glow = juce::jlimit(0.0f, 0.34f, sliderPos * 0.34f);
        if (glow > 0.01f) {
            g.saveState();
            g.setOpacity(glow);
            g.drawImage(tubeAtlas, juce::roundToInt(centre.x - radius * 0.19f),
                        juce::roundToInt(centre.y - radius * 0.57f),
                        juce::roundToInt(radius * 0.38f), juce::roundToInt(radius * 0.76f),
                        tubeIndex * 128, 0, 128, 256, true);
            g.restoreState();
        }
    }

    // The indicator: a tapered rib from the hub out across the face, in the
    // knob's own accent, with a dark copy of itself one pixel down and right.
    // The offset copy is what turns a line into something that stands up off the
    // dome - it is the same trick the panel's drop shadows use, at 3 px.
    // Its length stops WELL short of the rim, and the number is not taste: the
    // six turning grooves above sit at radius * (0.22 + t * 0.76) for t = 1/7
    // .. 6/7, so the outermost one - the last division the face is cut with - is
    // at 0.871 of the face. At 0.86 the rib's tip landed on that ring, which is
    // what put the pointer on the dial's divisions rather than in the face: on
    // the small caps the strip draws there was nothing but the tip and the
    // outermost ring in the same few pixels, and at every size the rib ran out
    // to the bevel. Between the fourth ring (0.654) and the fifth (0.763) it is
    // clear of both at every cell, and it still reads as a pointer because it
    // starts at the hub and is drawn from the same accent as the arc.
    const auto pointerLength = radius * 0.72f;
    const auto pointerHalfWidth = juce::jmax (1.5f, radius * 0.085f);
    const auto cosA = std::cos (screenAngle), sinA = std::sin (screenAngle);
    const auto tipX = centre.x + cosA * pointerLength;
    const auto tipY = centre.y + sinA * pointerLength;

    juce::Path pointer, pointerShadow;
    pointer.addTriangle (centre.x - sinA * pointerHalfWidth,
                         centre.y + cosA * pointerHalfWidth,
                         centre.x + sinA * pointerHalfWidth,
                         centre.y - cosA * pointerHalfWidth,
                         tipX, tipY);
    pointerShadow.addTriangle (centre.x - sinA * pointerHalfWidth + 1.0f,
                               centre.y + cosA * pointerHalfWidth + 1.2f,
                               centre.x + sinA * pointerHalfWidth + 1.0f,
                               centre.y - cosA * pointerHalfWidth + 1.2f,
                               tipX + 1.0f, tipY + 1.2f);
    // ...and it is a SHADOW, which is what this colour now says. The copy used to
    // be the near-white readout colour at 40 percent - a light source where the
    // lamp cannot reach, which made every pointer read as a groove cut into the
    // dome instead of a rib standing on it, on every theme.
    g.setColour (juce::Colours::black.withAlpha (0.34f));
    g.fillPath (pointerShadow);
    g.setColour (accent.darker (0.12f));
    g.fillPath (pointer);

    // The rib's own two edges: a bright one along the side the lamp reaches and
    // a dark one along the side it does not. Without them the pointer is a
    // flat triangle of colour lying ON the dome, and with them it is a raised
    // moulding standing OFF it - the same trick as the drop shadow above, run
    // along its length instead of under it.
    const auto edgeAlpha = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * (-cosA * 0.55f - sinA * 0.83f));
    g.setColour (accent.brighter (0.42f).withAlpha (0.30f + 0.45f * edgeAlpha));
    g.drawLine (centre.x - sinA * pointerHalfWidth, centre.y + cosA * pointerHalfWidth,
                tipX, tipY, 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.30f * (1.0f - edgeAlpha) + 0.10f));
    g.drawLine (centre.x + sinA * pointerHalfWidth, centre.y - cosA * pointerHalfWidth,
                tipX, tipY, 0.8f);

    g.setColour (accent.brighter (0.30f).withAlpha (0.75f));
    g.drawLine (centre.x, centre.y, centre.x + cosA * pointerLength * 0.86f,
                centre.y + sinA * pointerLength * 0.86f, 0.9f);

    // The hub: the screw the rib is set into - the same lit dome as the face,
    // small enough that only its specular and its terminator survive, which is
    // exactly what a real screw head is: a bright crescent and a dark one.
    const auto hubRadius = juce::jmax (2.2f, radius * 0.15f);
    fillLitDome (g, centre, hubRadius, palette.knobEdge.darker (0.08f),
                 palette.knobHighlight, palette.knobEdge.darker (0.55f));
    g.setColour (juce::Colours::black.withAlpha (0.32f));
    g.drawEllipse (centre.x - hubRadius, centre.y - hubRadius,
                   hubRadius * 2.0f, hubRadius * 2.0f, 0.8f);
    g.setColour (palette.knobHighlight.withAlpha (0.45f));
    g.drawEllipse (centre.x - hubRadius, centre.y - hubRadius,
                   hubRadius * 2.0f, hubRadius * 2.0f, 0.7f);

    // The tracer bead, last so nothing on the knob can cover it. It rides the
    // scale groove's centre line at the live angle, and its own glow is a wider,
    // fainter copy of the same disc. Both are drawn AFTER the collar, the knurl
    // and the cap: the collar stands a few pixels inside the groove, where a
    // bead of this size always overlapped it, and a lit indicator is the one
    // piece of this widget that is meant to sit on top of the hardware rather
    // than inside it. Still inside the camera transform, so it foreshortens with
    // the groove it belongs to.
    const auto tracer = centre + juce::Point<float> (std::cos (screenAngle) * outerRadius,
                                                     std::sin (screenAngle) * outerRadius);
    const auto tracerPulse = 2.6f + 1.4f * breath + activity * 2.0f;
    g.setColour (accent.withAlpha (0.35f));
    g.fillEllipse (tracer.x - tracerPulse * 1.9f, tracer.y - tracerPulse * 1.9f,
                   tracerPulse * 3.8f, tracerPulse * 3.8f);
    g.setColour (palette.readout);
    g.fillEllipse (tracer.x - tracerPulse, tracer.y - tracerPulse,
                   tracerPulse * 2.0f, tracerPulse * 2.0f);

    // Out of the camera transform before the focus ring: a focus ring is the one
    // thing on the panel that belongs to the SCREEN rather than to the object,
    // so it must not foreshorten with the knob it is around.
    g.restoreState();

    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent.withAlpha (0.85f));
        g.drawEllipse (bounds.reduced (1.5f), 1.1f);
    }
}

//==============================================================================
//  THE CAMERA. See J37LookAndFeel::Perspective for why the panel has one.
//
//  The viewer stands above the panel's CENTRE and a little way BACK from its
//  near edge - which is where a person sitting at a desk is, and the only place
//  from which a control's top face and its side wall are visible at the same
//  time. Three numbers fall out of that position for any control on the panel:
//
//    tilt     how far off the viewer's own axis it sits, 0 at the centre of
//             the panel and 1 at the corners. This is what makes two knobs on
//             the SAME row read as two objects rather than one repeated symbol.
//
//    squashY  how much its top face is foreshortened down the panel. Everything
//             is seen from in front, so every top face is an ellipse rather
//             than a circle - but a control near the near edge is much closer
//             to the viewer than one near the far edge and is seen far more
//             edge-on, so ITS ellipse is far flatter. Flattening them all by
//             the same amount is what a faked perspective does, and the eye
//             reads the repetition as a graphic instead of as a surface.
//
//    wall     how much of the side wall that angle exposes. Seen straight down
//             there is none at all; seen edge-on the whole height of the part
//             shows below its top face. This is the term that makes a switch a
//             solid object standing on the panel rather than a shape painted on
//             it.
//==============================================================================
juce::Point<float> J37LookAndFeel::offsetToTopLevel (const juce::Component& component) noexcept
{
    juce::Point<int> offset;
    for (auto* c = &component; c != nullptr; c = c->getParentComponent())
        offset += c->getPosition();
    return offset.toFloat();
}

void J37LookAndFeel::setPanelCamera (const juce::Component& panel) noexcept
{
    // The camera is stored in TOP-LEVEL space, because that is the one space
    // every control can be measured in: a control's own bounds start at (0, 0),
    // so without this a knob in the tab grid and a switch in the header would
    // both be told they sit in the same corner of the world.
    const auto origin = offsetToTopLevel (panel);
    cameraPanel = panel.getLocalBounds().toFloat().translated (origin.x, origin.y);
    cameraRoot = panel.getTopLevelComponent();
}

J37LookAndFeel::Perspective J37LookAndFeel::perspectiveFor (juce::Rectangle<float> bounds,
                                                            const juce::Component& control) const noexcept
{
    Perspective view;
    view.centre = bounds.getCentre();

    if (cameraPanel.isEmpty() || bounds.isEmpty()
        || cameraRoot == nullptr || control.getTopLevelComponent() != cameraRoot)
        return view;

    // This is the one thing the first camera got wrong, and it is why the whole
    // update read as no update at all. A control's bounds say where its own
    // corner is, never where it stands on the panel: measured from the top left
    // of a 30 px switch, EVERY control sits at the same far corner of the room,
    // so every dx and dy clamps to the same value and the panel comes out as
    // flat as it went in. The control's own centre is added to its place in the
    // component tree, and the panel's centre is in that same space, so the
    // subtraction below means what it says.
    const auto controlCentre = view.centre + offsetToTopLevel (control);
    const auto panelCentre = cameraPanel.getCentre();
    const auto halfWidth  = juce::jmax (1.0f, cameraPanel.getWidth()  * 0.5f);
    const auto halfHeight = juce::jmax (1.0f, cameraPanel.getHeight() * 0.5f);

    const auto dx = juce::jlimit (-1.0f, 1.0f, (controlCentre.x - panelCentre.x) / halfWidth);
    const auto dy = juce::jlimit (-1.0f, 1.0f, (controlCentre.y - panelCentre.y) / halfHeight);

    // 0.88 rather than 1.0: the whole panel is seen from in front, so no top
    // face anywhere on it is ever a true circle. The near half of the panel
    // falls away much faster than the far half - a control by the near edge is
    // seen nearly edge-on - and the floors are what stop the largest window's
    // front corners from collapsing into slits. The coefficients are the
    // difference between a camera and a decoration: at 0.24 the spread between a
    // knob's top row and its bottom row was under a tenth of the knob, which the
    // eye reads as no depth at all.
    const auto camera = j37panel::computeKnobPerspective (dx, dy);
    view.squashX = camera.squashX;
    view.squashY = camera.squashY;
    view.tilt = camera.tilt;
    view.wall = camera.wall;
    view.lean = camera.lean;

    return view;
}

//==============================================================================
//  Toggle switches are drawn as small hardware rockers instead of the default
//  text-button look: a cylindrical metal body shaded by the cosine of its own
//  cross-section angle (see fillCylinderBarrel - the same profile the 3D scene
//  uses), engraved captions, a thumb that physically slides between the two
//  positions, and a status LED that lights when the switch is engaged. This is
//  what the panel's BYPASS / POLARITY / AUTO GAIN controls were missing - they
//  used to look like plain buttons that happened to hold state.
//==============================================================================
void J37LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                       bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto view = perspectiveFor (button.getLocalBounds().toFloat(), button);
    // The body is inset four pixels at each side rather than two. The wall, the
    // caption, the groove and the thumb all live inside this rectangle, so the
    // inset is the only place a rocker's overall size is decided - and at two
    // pixels the body ran right up against the cell the layout gave it, which is
    // what made a row of them read as one strip of metal rather than as separate
    // switches.
    const auto bounds = button.getLocalBounds().toFloat().reduced (4.0f, 3.0f);
    const auto isOn = button.getToggleState();

    // The FRONT WALL: the part of the switch's side that the camera's angle
    // exposes below its top face. A switch drawn as one flat capsule lying on
    // the panel has no wall, and a row of those is what made the panel look
    // printed rather than built - and worse, every one of them was showing the
    // SAME absence, which is the eye's cue that they were all drawn at once
    // from straight above.
    const auto wallHeight = juce::jmin (3.0f, bounds.getHeight() * 0.34f * view.wall);

    // The body is a cylinder lying along the switch - fillCylinderBarrel
    // shades it by the cosine of its cross-section angle - not a flat slab, and
    // its specular slides along its own length by however far this switch sits
    // from the camera's axis. Engaging the switch darkens the barrel too, so the
    // state reads through the shading itself and not only through the thumb.
    fillCylinderBarrel (g, bounds,
                        palette.readout.darker (isOn ? 0.22f : 0.02f),
                        palette.readout.darker (0.42f),
                        view.lean * view.tilt);

    // The wall is drawn INSIDE the capsule rather than under it, so a switch is
    // never any taller than the rectangle the layout gave it. The first pass put
    // it BELOW the body, and every rocker in the panel stood two or three pixels
    // taller than the switch it had been - which is exactly what the user
    // reported as "the toggles got even bigger". A nearer rocker still shows
    // more of its side: that side is the bottom of its own body now, and the
    // clip keeps it inside the capsule's curve where the body narrows.
    if (wallHeight > 0.75f)
    {
        juce::Path capsule;
        capsule.addRoundedRectangle (bounds.getX(), bounds.getY(),
                                     bounds.getWidth(), bounds.getHeight(),
                                     bounds.getHeight() * 0.5f);

        g.saveState();
        g.reduceClipRegion (capsule, juce::AffineTransform());
        const auto wall = juce::Rectangle<float> (bounds.getX(), bounds.getBottom() - wallHeight,
                                                  bounds.getWidth(), wallHeight);
        juce::ColourGradient wallShade (palette.readout.darker (0.58f), wall.getX(), wall.getY(),
                                        palette.readout.darker (0.26f), wall.getX(), wall.getBottom(), false);
        wallShade.addColour (0.42f, palette.readout.darker (0.46f));
        g.setGradientFill (wallShade);
        g.fillRect (wall);
        g.setColour (palette.readout.darker (0.66f).withAlpha (0.75f));
        g.drawLine (wall.getX() + wall.getWidth() * 0.18f, wall.getBottom() - 0.5f,
                    wall.getRight() - wall.getWidth() * 0.18f, wall.getBottom() - 0.5f, 0.8f);
        g.restoreState();
    }

    g.setColour (palette.border.withAlpha (0.9f));
    g.drawRoundedRectangle (bounds, bounds.getHeight() * 0.5f, 1.0f);

    // Two bands sized from the switch itself, so nothing ever fights for width:
    //   top band    - the function name, engraved across the full switch width
    //   bottom band - a short recessed track with a sliding thumb that carries the
    //                 state text; the state is always readable and the label never
    //                 truncates. The band height is a proportion of the control
    //                 (was a hardcoded 11 px, which on a 32 px switch left a crowded
    //                 15 px track carrying THREE overlapping text pieces: OFF, ON and
    //                 the thumb caption).
    //
    //  The proportion itself was the remaining crookedness at the header's 22 px
    //  switch: 0.44 asked a 9.7 px caption to sit over a 3 px groove whose thumb
    //  (band minus 2 px, floored at 8 px) stood 10 px tall in a 16 px capsule and
    //  shot past the rounded ends. Height that three stacked pieces must share is
    //  given out as three shares - caption 45 % of the body, the groove whatever
    //  is left under a rim of 14 % of the body - so the bands always SUM to the
    //  control: the header's 22 px switch reads a 10 px caption over a 6 px
    //  groove, the deck's 30 px switch a 12 px caption over an 11 px groove, and
    //  no band is ever asked to draw taller than the body holds.
    const auto labelHeight = juce::jlimit (9.0f, 12.0f, bounds.getHeight() * 0.45f);
    const auto labelBand = bounds.withHeight (labelHeight);
    // The groove is inset deeper than before because the body is now a full
    // capsule: at its rounded bottom the silhouette pulls in fast, and a
    // groove that ran to the old 4 px inset would paint past the arc. Its own
    // inset is deeper than the wall's, so the front wall drawn along the bottom
    // of the body can never cover it.
    // The groove is inset by the body's own end radius, so the groove, the thumb
    // that travels its full length and the state word on that thumb all stay on
    // the body's STRAIGHT section. At a flat 7 px the groove began inside the
    // capsule's rounded end, which is the half circle a rocker is drawn as at
    // each side - and the thumb could be seen riding onto it.
    const auto endInset = juce::jmax (7.0f, bounds.getHeight() * 0.5f + 1.0f);
    const auto track = bounds.withTrimmedTop (labelHeight)
                            .withTrimmedLeft (endInset).withTrimmedRight (endInset)
                            .withTrimmedBottom (juce::jmax (2.0f, bounds.getHeight() * 0.14f));

    // Status lamp: one explicit circular footprint, concentric at every scale. The
    // previous square slot made the lamp's visual centre depend on the band height,
    // which read as a curved/crooked LED at the smaller toggle sizes. All three layers
    // below use the same centre and only change diameter, so there is no offset bezel,
    // crescent, or elliptical edge to line up.
    const auto ledDiameter = juce::jlimit (6.0f, 8.0f, labelBand.getHeight() * 0.55f);
    const auto ledCentre = juce::Point<float> (
        labelBand.getRight() - 4.0f - ledDiameter * 0.5f,
        labelBand.getCentreY());
    const auto ledBounds = juce::Rectangle<float> (ledCentre.x - ledDiameter * 0.5f,
                                                     ledCentre.y - ledDiameter * 0.5f,
                                                     ledDiameter, ledDiameter);
    g.setColour (palette.readout.darker (0.40f));
    g.fillEllipse (ledBounds.getX(), ledBounds.getY(),
                   ledBounds.getWidth(), ledBounds.getHeight());
    if (isOn)
    {
        g.setColour (palette.status.withAlpha (0.24f));
        const auto glowBounds = ledBounds.expanded (1.5f);
        g.fillEllipse (glowBounds.getX(), glowBounds.getY(),
                       glowBounds.getWidth(), glowBounds.getHeight());
    }
    g.setColour (isOn ? palette.status : palette.knobEdge.withAlpha (0.45f));
    const auto coreBounds = ledBounds.reduced (ledDiameter * 0.28f);
    g.fillEllipse (coreBounds.getX(), coreBounds.getY(),
                   coreBounds.getWidth(), coreBounds.getHeight());

    // The function name is centred in its band (the full label band less the
    // capsule-end inset below), not in a band with the lamp's footprint sliced
    // off one side. Trimming the right edge left the caption sitting about 6 px
    // left of the switch's true centre, which is what made the label and the
    // lamp look crookedly placed. At the three real captions (BYPASS, POLARITY,
    // AUTO GAIN) the centred text clears the lamp by at least 15 px, so centring
    // the caption cannot make them collide.
    //
    //  OSCRING and GLUE COMP broke that guarantee: they are the two captions long
    //  enough for their last glyph to reach the lamp's own left edge, and the LED
    //  printed inside it. The band is therefore narrowed ONLY when the measured
    //  caption would cross that edge, and only by the overlap - short captions keep
    //  the full band exactly as before, so nothing that used to clear moved.
    //  The band is ALSO inset from the capsule's ends. The body is a stadium, so
    //  in the top band its silhouette has already pulled in from the straight
    //  middle: at an 8 px caption's cap height the arc has taken about four
    //  pixels off each end. A caption band spanning the full body width let long
    //  captions (POLARITY, AUTO GAIN, OSCRING, GLUE COMP) cross that outline,
    //  which is what read as the captions falling out of their pills. Trim by
    //  the arc's reach plus the stroke, capped so the deck's taller switches
    //  keep a useful caption width.
    const auto captionText = button.getButtonText().toUpperCase();
    const auto captionEdgeInset = juce::jmin (8.0f, bounds.getHeight() * 0.24f);
    auto captionBand = labelBand.withTrimmedLeft (captionEdgeInset)
                                  .withTrimmedRight (captionEdgeInset);
    {
        const auto probeFont =
            shrinkingFont (captionText, 8.0f, juce::Font::bold, captionBand.getWidth());
        const auto measured = juce::GlyphArrangement::getStringWidth (probeFont, captionText);
        const auto centredRight = captionBand.getCentreX() + measured * 0.5f;
        const auto lampLeft = ledBounds.getX() - 2.0f;

        if (centredRight > lampLeft)
            captionBand = captionBand.withTrimmedRight (
                juce::jmax (0.0f, captionBand.getRight() - lampLeft));
    }

    g.setColour (palette.text.withAlpha (0.92f));
    g.setFont (shrinkingFont (captionText, 8.0f, juce::Font::bold, captionBand.getWidth()));
    g.drawText (captionText, captionBand, juce::Justification::centred, true);

    // Track bed: a recessed groove with the thumb sliding between its two ends. The
    // OFF/ON stop captions were removed - the thumb's own caption is the single
    // authoritative state readout, so there is only ever one state word on screen.
    g.setColour (palette.readout.darker (0.55f));
    g.fillRoundedRectangle (track, 3.0f);

    // Thumb sized to fully cover its half of the track (was a fixed 23 px on a track
    // whose half-width changed with the control, so it could overhang the right edge).
    // The thumb GLIDES between its stops: noteToggle() recorded this switch's
    // target and updateToggleAnimations() eases the position every timer
    // frame, so a click sends the thumb sliding instead of teleporting - the
    // one mechanical motion a real rocker has, and the animation the page was
    // missing. A switch the L&F was never told about draws at its true state.
    noteToggle (&button, isOn);
    const auto glide = toggleGlide (&button, isOn);
    const auto thumbWidth = juce::jmax (9.0f, (track.getWidth() - 2.0f) * 0.5f);
    const auto thumbHeight = juce::jmax (5.0f, track.getHeight() - 2.0f);
    const auto travel = track.getWidth() - thumbWidth - 2.0f;
    const auto thumbX = track.getX() + 1.0f + glide * travel;
    const auto thumbY = track.getY() + 1.0f + (shouldDrawButtonAsDown ? 1.0f : 0.0f);
    const auto thumb = juce::Rectangle<float> (thumbX, thumbY, thumbWidth, thumbHeight);
    // The thumb is a small cylinder of its own riding the groove, pressed one
    // pixel into the body while the mouse is down (thumbY above already
    // shifts it): shading, not colour, carries the mechanics. The floors used
    // to be 12/8 px - taller than the header switch's whole groove, which is
    // how the thumb escaped the track there - and now scale down with it.
    fillCylinderBarrel (g, thumb, palette.knobFace, palette.knobEdge);
    g.setColour (palette.knobEdge.withAlpha (0.85f));
    g.drawRoundedRectangle (thumb, thumb.getHeight() * 0.5f, 1.0f);

    // State text. It rides the THUMB while the thumb can hold it, and the track's
    // free half when it cannot - which is the header's 22 px switch on a phone,
    // where the thumb is 9 px wide and "OFF" at the face's floor of 7 px is
    // thirteen: the word spilled out of the thumb and onto the groove, and that
    // was the text over the pill's outline in the phone report. A state word that
    // does not fit anywhere is dropped rather than printed through the edge -
    // the lamp still shows the state.
    const auto stateWord = isOn ? "ON" : "OFF";
    const auto thumbFont = shrinkingFont (stateWord, 7.0f, juce::Font::bold, thumb.getWidth());
    const auto freeHalf = juce::Rectangle<float> (glide < 0.5f ? track.getCentreX() : track.getX(),
                                                  track.getY(), track.getWidth() * 0.5f,
                                                  track.getHeight()).reduced (1.5f, 0.0f);
    const auto trackFont = shrinkingFont (stateWord, 6.0f, juce::Font::bold, freeHalf.getWidth());

    const auto wordFitsThumb = juce::GlyphArrangement::getStringWidth (thumbFont, stateWord)
                               <= thumb.getWidth() - 1.0f;
    const auto wordFitsTrack = juce::GlyphArrangement::getStringWidth (trackFont, stateWord)
                               <= freeHalf.getWidth() - 1.0f;

    if (wordFitsThumb)
    {
        g.setColour (isOn ? palette.gaugeInk.withAlpha (0.95f) : palette.secondary);
        g.setFont (thumbFont);
        g.drawText (stateWord, thumb, juce::Justification::centred, true);
    }
    else if (wordFitsTrack)
    {
        g.setColour (isOn ? palette.gaugeInk.withAlpha (0.95f) : palette.secondary);
        g.setFont (trackFont);
        g.drawText (stateWord, freeHalf, juce::Justification::centred, true);
    }

    // Hover ring for mouse/keyboard focus feedback.
    if (shouldDrawButtonAsHighlighted || button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent.withAlpha (0.5f));
        g.drawRoundedRectangle (bounds.expanded (1.5f), 5.0f, 1.0f);
    }
}

//==============================================================================
//  Where a list's value text starts inside its own field.
//
//  It used to start one pixel from the field's left wall - the value sat against
//  the border, which is the "text touching the wall" these lists were reported
//  for, and one pixel is also what LookAndFeel_V2 (and so V4) hard-codes, which
//  is where the number came from. Two shares decide it now, added together:
//
//   * a share of the FIELD's own height, so the padding keeps its proportion on
//     a twenty-eight-pixel member-row box and on a thirty-pixel deck field alike,
//     instead of being one number that is right for neither;
//   * a share of the PANEL's height, which is the part that ties it to the
//     window: a bigger panel gives its lists the same extra air it gives
//     everything else on it, so the inset grows with the window the way the
//     knobs' own geometry does.
//
//  The three-pixel floor is the one number that is a REQUIREMENT rather than a
//  proportion - below it a digit's stem is back against the wall whatever the
//  shares say - and it is what keeps a small field readable at the panel's
//  minimum size.
//
//  Both list styles place their text through this one function (see the two
//  positionComboBoxText overrides below), because a panel that pads one kind of
//  list and walls the other reads as two panels. The deck's fields are a fixed
//  30 px tall at every window size, so on this panel the two shares land at seven
//  pixels at the smallest window and nine at the largest - measured, not asserted:
//  the layout harness at tests/layout prints that pair at every panel size.
//==============================================================================
namespace
{
    constexpr int comboTextMinimumInset = 3;

    int comboTextInset (int fieldHeight, int panelHeight) noexcept
    {
        const auto fieldShare = juce::roundToInt (static_cast<float> (fieldHeight) * 0.12f);
        const auto panelShare = juce::roundToInt (static_cast<float> (panelHeight) * 0.004f);

        return juce::jmax (comboTextMinimumInset, fieldShare + panelShare);
    }
}

//==============================================================================
//  The deck's combo boxes (MODEL, SPEED, the workflow lists) are painted by
//  LookAndFeel_V4::drawComboBox, which reserves a 30 px arrow zone on the right -
//  but V4's positionComboBoxText was never overridden, so the value Label sat in
//  geometry inherited from wherever the last Look and Feel left it. Any list whose
//  Label geometry drifted ended up printing its text twice, a few pixels apart -
//  text on text, unreadable. Pinning the Label here gives every deck list one
//  authoritative placement: inside the arrow zone, at the combo font V4 chooses.
//==============================================================================
juce::Font J37LookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    const auto height = juce::jlimit (10.0f, 15.0f, static_cast<float> (box.getHeight()) * 0.52f);
    return j37panel::panelFont (height);
}

juce::Font J37LookAndFeel::getPopupMenuFont()
{
    return j37panel::panelFont (12.0f);
}

namespace {
int modelGlyphTileFor(const juce::ComboBox &box)
{
    const auto id = box.getComponentID();
    const auto selected = box.getSelectedId() - 1;
    if (selected < 0)
        return -1;
    if (id == "mibox.valve")
        return selected < 6 ? 13 + selected : 19;
    if (id == "mibox.pentode")
        return selected < 4 ? 41 : 12;
    if (id == "mibox.triode")
        return selected < 4 ? 42 : 12;
    if (id == "mibox.transistor")
        return selected < 4 ? 43 : 12;
    if (id == "mibox.transformer")
        return selected < 5 ? 20 + selected : 25;
    if (id == "mibox.digital")
        return selected < 5 ? 26 + selected : 31;
    if (id == "mibox.vinyl")
        return selected < 6 ? 32 + selected : 38;
    return -1;
}
} // namespace

void J37LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    // The panel's own height comes in through the camera (setPanelCamera, which
    // the editor sets from paint()); until it has been set the two shares add up
    // from zero, which is why they are added rather than multiplied - an unset
    // panel costs this list a few pixels of air, not its whole inset.
    const auto panelHeight = juce::roundToInt (cameraPanel.getHeight());
    const auto inset = comboTextInset (box.getHeight(), panelHeight);

    const auto swatchInset = box.getComponentID() == "mibox.tape_stock" ? 23 : 0;
    const auto glyphInset = modelGlyphTileFor(box) >= 0 ? 22 : 0;
    const auto textWidth = juce::jmax(0, box.getWidth() - 30 - swatchInset - glyphInset);
    label.setBounds(inset + swatchInset + glyphInset, 1, textWidth, box.getHeight() - 2);

    //  The face is fitted to the entry in drawLabel(), not here: a ComboBox writes its
    //  label text with dontSendNotification and never re-runs this layout, so a font
    //  fitted at layout time is fitted to whatever the last layout saw.
    label.setFont (getComboBoxFont (box));
}

void J37LookAndFeel::drawComboBox(juce::Graphics &g,
                                  int width,
                                  int height,
                                  bool isButtonDown,
                                  int buttonX,
                                  int buttonY,
                                  int buttonW,
                                  int buttonH,
                                  juce::ComboBox &box) {
    juce::LookAndFeel_V4::drawComboBox(g, width, height, isButtonDown, buttonX, buttonY, buttonW,
                                       buttonH, box);

    if (box.getComponentID() == "mibox.tape_stock")
    {
        const auto tile = box.getSelectedId() - 1;
        const auto &atlas = j37panel::assets::cachedImage("tape_stock_swatches_png");
        if (juce::isPositiveAndBelow(tile, 13) && atlas.isValid() && atlas.getWidth() >= 1014 &&
            atlas.getHeight() >= 128)
        {
            const auto left = juce::jlimit(2, 8, height / 6);
            const auto top = juce::jmax(2, height / 8);
            const auto swatchWidth = juce::jmin(18, juce::jmax(10, height / 2));
            const auto swatchHeight = juce::jmax(1, height - top * 2);
            g.drawImage(atlas, left, top, swatchWidth, swatchHeight, tile * 78, 0, 78, 128, true);
        }
    }

    // A model selector carries its own machine glyph from the machine_models
    // atlas: the tile index is a function of the box id and the selected entry,
    // so the glyph follows the value the way the tape swatch does.
    const auto modelTile = modelGlyphTileFor(box);
    if (modelTile < 0)
        return;

    const auto &modelAtlas = j37panel::assets::cachedImage("machine_models_png");
    if (!modelAtlas.isValid() || modelAtlas.getWidth() < 512 || modelAtlas.getHeight() < 512)
        return;

    const auto glyphSize = juce::jmin(18, juce::jmax(12, height / 2));
    const auto left = juce::jlimit(2, 8, height / 6);
    const auto top = juce::jmax(2, (height - glyphSize) / 2);

    //  The glyph is an alpha mask, so its colour is the brush: white made it
    //  invisible on every light theme (a valve icon on cream). It is an icon of the
    //  selected model, so it takes the panel's ink like the label beside it.
    g.setColour (paletteForTheme (theme).text.withAlpha (0.85f));
    g.drawImage(modelAtlas, left, top, glyphSize, glyphSize,
                (modelTile % 8) * 64, (modelTile / 8) * 64, 64, 64, true);
}

//==============================================================================
//  The combo value Label: juce::ComboBox paints its text with an internal
//  juce::Label through THIS virtual, so the Label's own paint must not add
//  anything the field does not want - an opaque fill would sit on top of the
//  drawn background (a flat white card over the deck's colours, exactly the
//  band the workflow lists arrived with), and a proportional face would make
//  the same entry change width between the box and the open menu.
//==============================================================================
void J37LookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    const auto& palette = paletteForTheme (theme);
    const auto ink = label.findColour (juce::Label::textColourId);

    // A knob's value is the one piece of type on this panel that is read WHILE it
    // changes, so it is the one piece allowed its own face: tabular figures - the
    // panel's numeric face, already used by the meters' ladders and the compressor
    // reduction readout - and a size taken from the band it sits in rather than
    // the toolkit's fixed fifteen pixels. Proportional digits shift the number
    // sideways by a pixel or two every time the value crosses a digit boundary
    // ("1" is narrower than "8"), which on a knob being dragged is the readout
    // equivalent of a wobbling needle; and a fixed 15 px in a 16 px band leaves
    // the fit to luck. Only a Label that IS a Slider's value box gets this:
    // captions, combo fields and the deck's own readouts are untouched.
    const auto isSliderValue = dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr;

    //  A model selector carries names as wide as its own field ("Jensen JT-11P",
    //  "Standard LP") and a Label clips rather than fit. The face is fitted HERE,
    //  against the text that is about to be drawn, because the field's text is set by
    //  the ComboBox itself: setSelectedId() assigns it with dontSendNotification and
    //  does not re-lay the field out, so a font fitted when "Off" was selected stayed
    //  fitted to "Off" after the user picked a longer model.
    auto face = label.getFont();
    if (auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent()))
        face = j37panel::shrinkingFont (label.getText(), getComboBoxFont (*box).getHeight(),
                                        juce::Font::plain,
                                        static_cast<float> (label.getWidth()));

    g.setFont (isSliderValue
                   ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                    juce::jlimit (11.0f, 13.5f,
                                                                  static_cast<float> (label.getHeight()) * 0.85f),
                                                    juce::Font::plain))
                   : face);

    auto area = label.getLocalBounds().toFloat();

    // Each control's caption carries its own glyph from the parameter atlas. The
    // label's id is the control's parameter id (set in EditorSetup), which is the
    // atlas's fixed key, so the tile index is the controlSpecs position - the
    // same order asset_catalog.json and check_assets.py agree on.
    const auto controlID = label.getComponentID();
    int controlIndex = -1;
    if (controlID.isNotEmpty())
    {
        for (int i = 0; i < static_cast<int> (controlCount); ++i)
            if (controlID == j37panel::controlSpecs[static_cast<std::size_t>(i)].id)
            {
                controlIndex = i;
                break;
            }
    }
    if (controlIndex >= 0)
    {
        const auto &glyphs = j37panel::assets::cachedImage("parameter_glyphs_png");
        constexpr int atlasColumns = 8;
        constexpr int tileSize = 64;
        const auto tileCount = glyphs.isValid() && glyphs.getWidth() % tileSize == 0
                                  && glyphs.getHeight() % tileSize == 0
                                      ? (glyphs.getWidth() / tileSize)
                                            * (glyphs.getHeight() / tileSize)
                                      : 0;
        if (controlIndex < tileCount)
        {
            const auto glyphSide = juce::jlimit(11.0f, 14.0f, area.getHeight() - 2.0f);
            if (area.getWidth() >= glyphSide + 14.0f)
            {
                //  The glyph belongs BESIDE its caption, not at the label's left
                //  edge. A knob caption is centred in a cell that is often three
                //  times the width of its word, so a glyph pinned to the cell's
                //  left margin sat a hundred pixels from the name it belonged to
                //  and read as a speck of dirt on the plate. The glyph and the
                //  word are centred together as one block.
                const auto& font = g.getCurrentFont();
                const auto textWidth = juce::GlyphArrangement::getStringWidth (font, label.getText());
                const auto blockWidth = glyphSide + 3.0f + textWidth;
                const auto centred = label.getJustificationType()
                                         .testFlags (juce::Justification::horizontallyCentred);
                const auto blockLeft = centred
                                           ? juce::jmax (static_cast<float> (area.getX()),
                                                         area.getCentreX() - blockWidth * 0.5f)
                                           : static_cast<float> (area.getX()) + 1.0f;

                g.setColour(ink.withAlpha(ink.getAlpha()
                                           * (label.isEnabled() ? 0.8f : 0.35f)));
                g.drawImage(glyphs,
                            juce::roundToInt(blockLeft),
                            juce::roundToInt(static_cast<float> (area.getY())
                                             + (static_cast<float> (area.getHeight()) - glyphSide) * 0.5f),
                            juce::roundToInt(glyphSide), juce::roundToInt(glyphSide),
                            (controlIndex % atlasColumns) * tileSize,
                            (controlIndex / atlasColumns) * tileSize,
                            tileSize, tileSize, true);
                //  `area` is a float rectangle, so the shifted edges stay float too.
                //  The trimmed box never grows past the label's own right edge: a
                //  long caption in a compressed layout ("TRANSFORMER") has to be
                //  fitted and ellipsised by the draw that follows, not handed a
                //  box wider than the component it lives in.
                const auto labelRight = area.getRight();
                area.setLeft (static_cast<float> (juce::roundToInt (blockLeft))
                              + glyphSide + 3.0f);
                if (centred)
                    area.setWidth (juce::jmin (textWidth + 1.0f, labelRight - area.getX()));
            }
        }
    }

    // A list's value is a FIELD, not a paragraph. The deck's boxes are 30-36 px tall,
    // and once the landscape rows grew past one line's worth of height "Master Bus"
    // in the instrument field wrapped onto a second line, which is a value the box
    // clips rather than shows. Fitted text that ellipsises is what a field wants;
    // a wrapped value is what a caption wants, and a caption never shares this
    // parent.
    const auto isComboValue =
        dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr;
    const auto maxLines =
        isComboValue ? 1
                     : juce::jmax (1, static_cast<int> (area.getHeight()
                                                       / g.getCurrentFont().getHeight()));

    // ENGRAVED, not printed. A caption milled into a plate has its upper-left
    // wall in shadow and its lower-right wall catching the lamp, so the text
    // carries a lit copy of itself one pixel down and right and the ink sits on
    // top of it. Printed text is a flat silhouette on a flat ground and is one
    // of the reasons a drawn panel still reads as a picture of a panel: nothing
    // on a real front plate is printed flat except the silkscreen on the parts
    // nobody looks at. The lit copy is a fraction of the palette's own face
    // rather than white, so it stays metal on all three themes.
    if (area.getHeight() >= 8.0f && area.getWidth() >= 8.0f)
    {
        g.setColour (palette.panel.brighter (0.55f).withAlpha (ink.getAlpha() * 0.45f));
        g.drawFittedText (label.getText(), (area.translated (0.9f, 0.9f)).toNearestInt(),
                          label.getJustificationType(), maxLines,
                          label.getMinimumHorizontalScale());
    }

    g.setColour (ink);
    if (! label.isEnabled())
        g.setOpacity (0.45f);

    g.drawFittedText (label.getText(), area.toNearestInt(),
                      label.getJustificationType(), maxLines,
                      label.getMinimumHorizontalScale());
}

//==============================================================================
//  Text-button captions are measured against each button's own width rather than
//  drawn at whatever size the default Look and Feel happens to choose. The
//  preset / A/B row is width-constrained at the minimum panel size, so a caption
//  that grows ("A (LIVE) *", "A/B: B") used to be ellipsised; scaling the font to
//  the button keeps the whole caption readable at any editor size.
//==============================================================================
void J37LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                     bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);

    auto colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                             : juce::TextButton::textColourOffId);
    if (! button.isEnabled())
        colour = colour.withMultipliedAlpha (0.45f);
    if (shouldDrawButtonAsHighlighted)
        colour = colour.brighter (0.12f);
    if (shouldDrawButtonAsDown)
        colour = colour.darker (0.3f);

    // Side bearing so the fitted caption is never clipped by the rounded corners. 3 px
    // rather than 5: the workflow buttons are only 38-44 px wide, so every pixel here is
    // the difference between a full "SAVE" and an ellipsised "SA...".
    auto bounds = button.getLocalBounds().toFloat().reduced (3.0f, 1.0f);
    const auto text = button.getButtonText();

    g.setColour (colour);

    // The three broad family keys have room for one small monochrome atlas glyph.
    // Their IDs select cells 18-20: the same TAPE / FX / SETUP order checked
    // against the generated asset_catalog.json by tests/assets/check_assets.py.
    const auto componentID = button.getComponentID();
    if (componentID.startsWith ("mibox.family."))
    {
        const auto family = componentID.substring (13).getIntValue();
        const auto iconIndex = 18 + family;
        const auto& icons = j37panel::assets::cachedImage ("ui_icons_png");
        constexpr int atlasColumns = 8;
        constexpr int tileSize = 64;
        const auto tileCount = icons.isValid() && icons.getHeight() % tileSize == 0
                                 ? (icons.getWidth() / tileSize) * (icons.getHeight() / tileSize)
                                 : 0;
        if (family >= 0 && family < 3 && iconIndex < tileCount)
        {
            auto iconBounds = bounds.removeFromLeft (18.0f);
            iconBounds.setY (static_cast<float> (button.getHeight() - 16) * 0.5f);
            iconBounds.setHeight (16.0f);
            g.drawImage (icons, juce::roundToInt (iconBounds.getX()),
                         juce::roundToInt (iconBounds.getY()),
                         juce::roundToInt (iconBounds.getWidth()),
                         juce::roundToInt (iconBounds.getHeight()),
                         (iconIndex % atlasColumns) * tileSize,
                         (iconIndex / atlasColumns) * tileSize,
                         tileSize, tileSize, true);
            bounds.removeFromLeft (3.0f);
        }
    }

    // A page chip is fitted to its own button before it is drawn (see
    // Source/GUI/ChipCaption.h); every other key keeps the deck's own size. The
    // ellipsis stays ON either way: a caption that cannot fit is shortened
    // visibly, never clipped at the button's edge - which is what the clamped
    // shrink used to do to the nine-page bar's longer names.
    const auto isChip = button.getComponentID() == j37panel::chipCaptionComponentId;
    const auto asked = isChip
                           ? j37panel::fittedChipCaptionHeight (text.toRawUTF8(), 12.0f,
                                                                j37panel::chipCaptionMinHeight,
                                                                bounds.getWidth())
                           : 12.0f;

    //  A chip's height is ALREADY the largest that fits its width, and it is never
    //  below the legibility floor. Handing that number to shrinkingFont let the fit
    //  override the floor: a 44 px chip at the minimum window printed its name at
    //  5 px, and `drawText` then clipped it into a band of letter middles ("MACHINE"
    //  read as a row of dashes). The chip draws at the fitted size and lets the
    //  ellipsis - the policy ChipCaption.h documents - handle a name that still does
    //  not fit at the floor.
    g.setFont (isChip ? j37panel::panelFont (asked, juce::Font::bold)
                      : shrinkingFont (text, asked, juce::Font::bold, bounds.getWidth()));
    g.drawText (text, bounds, juce::Justification::centred, true);

    if (button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent.withAlpha (0.7f));
        g.drawRoundedRectangle (button.getLocalBounds().toFloat().reduced (1.0f), 4.0f, 1.0f);
    }
}

//==============================================================================
//  The IN-TAB look and feel.
//
//  See the class comment in PluginEditor.h for WHY this exists as a second
//  design rather than a smaller copy of the deck's. This is the drawing.
//==============================================================================
void J37InlineLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height,
                                         bool isButtonDown,
                                         int, int, int, int,
                                         juce::ComboBox& box)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f,
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (0.5f);

    // A flat, recessed field rather than the deck's heavy bezel. The only depth
    // is a single-pixel inset at the top edge, which is what makes it read as
    // "a field you type or choose in" rather than as "a button".
    g.setColour (isButtonDown ? palette.readout.brighter (0.06f) : palette.readout);
    g.fillRoundedRectangle (bounds, 3.0f);

    g.setColour (palette.border.withAlpha (0.85f));
    g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

    // The inner top shadow: one hairline, which is the whole of the recess.
    g.setColour (palette.panel.darker (0.35f).withAlpha (0.5f));
    g.drawLine (bounds.getX() + 3.0f, bounds.getY() + 1.0f,
                bounds.getRight() - 3.0f, bounds.getY() + 1.0f, 0.8f);

    // The value is drawn LEFT-aligned, like a settings row, rather than centred
    // like a button caption - that is the single biggest thing that makes this
    // read as a list rather than as a switch. The text itself is NOT drawn here:
    // juce::ComboBox paints its own internal Label over this call, so printing
    // the value here as well drew every list twice, a few pixels apart - text on
    // text, which is the self-overlap the lists arrived with. positionComboBoxText
    // below places that Label; this override only paints the field around it.

    // A slim caret, drawn as two short strokes rather than a filled triangle:
    // at this size a filled triangle reads as a decoration, a chevron reads as
    // "there is a list here".
    const auto caretCentre = juce::Point<float> (bounds.getRight() - 9.0f, bounds.getCentreY());
    g.setColour (palette.accent);
    g.drawLine (caretCentre.x - 3.5f, caretCentre.y - 1.8f,
                caretCentre.x, caretCentre.y + 1.8f, 1.4f);
    g.drawLine (caretCentre.x, caretCentre.y + 1.8f,
                caretCentre.x + 3.5f, caretCentre.y - 1.8f, 1.4f);

    if (box.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent.withAlpha (0.75f));
        g.drawRoundedRectangle (bounds.expanded (0.5f), 3.5f, 1.0f);
    }
}

juce::Font J37InlineLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    // Sized from the box's own height so the same style works in a tab cell and
    // on a larger panel without a second constant to keep in step.
    const auto height = juce::jlimit (9.0f, 14.0f, static_cast<float> (box.getHeight()) * 0.50f);
    return j37panel::panelFont (height);
}

void J37InlineLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    // The value Label, placed for the in-tab style: left-aligned like a settings
    // row, and trimmed on the right so a long entry ellipsises before it reaches
    // the caret. Print-the-value lives ONLY here (see drawComboBox above): the base
    // class never runs for these lists, so without this override the Label kept
    // V4's geometry - centred, 30 px reserved for an arrow zone the flat field
    // does not draw.
    //
    // The inset is the SAME solved one the deck's lists use (comboTextInset): the
    // in-tab style used to carry its own hard-coded six pixels, which meant one
    // list could be padded for a small window and the list beside it for a large
    // one - two rules for one panel's padding, and neither of them moved when the
    // window did.
    const auto inset = comboTextInset (box.getHeight(), panelHeight);
    label.setBounds (inset, 1, juce::jmax (0, box.getWidth() - 26), box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

void J37InlineLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    // Same argument as the deck style's drawLabel: the internal Label paints
    // itself over the field, so its own paint must be ink only - no opaque
    // background card, and the same face the field's own drawing used.
    g.setColour (label.findColour (juce::Label::textColourId));
    g.setFont (label.getFont());

    auto area = label.getLocalBounds().toFloat();
    if (! label.isEnabled())
        g.setOpacity (0.45f);

    // A list's value stays on one line here for the same reason as in the deck's own
    // drawLabel: a field shows its value, it does not wrap it.
    const auto isComboValue =
        dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr;
    const auto maxLines =
        isComboValue ? 1
                     : juce::jmax (1, static_cast<int> (area.getHeight()
                                                       / g.getCurrentFont().getHeight()));

    g.drawFittedText (label.getText(), area.toNearestInt(),
                      label.getJustificationType(),
                      maxLines,
                      label.getMinimumHorizontalScale());
}

juce::Font J37InlineLookAndFeel::getPopupMenuFont()
{
    // The popup is the one place the in-tab style cannot size itself from a
    // control, so it uses a fixed compact size - the same 12 px the shrinking
    // font settles on for the tab captions, so the menu matches the panel.
    return j37panel::panelFont (12.0f);
}

//==============================================================================
//  The in-tab plate.
//
//  A list, a key and an on/off switch in a tab are all ONE control: a 30 px (or
//  taller, on a page with room) recessed plate in a cell, with the same 0.5 px
//  inset and the same three-pixel corners as the field beside it. What differs is
//  only the content - a value and a caret, a centred caption, a caption and a lamp.
//
//  Before this, the three were drawn by three different routines: the list by the
//  flat field below, the key by LookAndFeel_V4's default slab (a different inset
//  and a blue-grey face), and the switch by a small pill that floated in the
//  middle of a cell otherwise full of 30 px controls. On SETTINGS - the one page
//  with all three in two rows - that read as three sizes and three materials on
//  one page, which is exactly what the user reported as "the toggles are different
//  sizes" and as the panel looking cheap.
//==============================================================================
void J37InlineLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                 const juce::Colour&, bool shouldDrawButtonAsHighlighted,
                                                 bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    // The same half-pixel inset the lists use, so a key and a list in the same
    // row are the same size down to the pixel.
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);

    // A greyed key (CLEAR with nothing loaded, LOAD MODEL while a file is already
    // being read) has to LOOK greyed: the plate below is one material, so the only
    // thing that can say "not now" is the colour, and the old default draw - which
    // this override replaced - did say it.
    const auto enabled = button.isEnabled();

    auto face = button.getToggleState()
                    ? palette.readout.interpolatedWith (palette.accent, 0.22f)
                    : palette.readout;

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        face = face.brighter (0.06f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 3.0f);

    const auto borderInk = palette.border.withAlpha (button.hasKeyboardFocus (false) ? 0.95f : 0.85f);
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.55f));
    g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

    // The same one-hairline recess the lists draw along their top edge: the keys
    // and the lists are the same material, or the page reads as two kits.
    g.setColour (palette.panel.darker (0.35f).withAlpha (0.5f));
    g.drawLine (bounds.getX() + 3.0f, bounds.getY() + 1.0f,
                bounds.getRight() - 3.0f, bounds.getY() + 1.0f, 0.8f);
}

void J37InlineLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                           bool shouldDrawButtonAsHighlighted,
                                           bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    // 5 px a side rather than 8: the BOX family carries ten pages now, and at the
    // narrowest panel the old inset was what pushed SATURATION below the half-name
    // rule in tests/layout - the chip still fits its caption, it just has three more
    // pixels a side to do it in.
    const auto bounds = button.getLocalBounds().toFloat().reduced (5.0f, 1.0f);
    const auto text = button.getButtonText();

    auto ink = button.getToggleState() ? palette.text : palette.secondary;
    if (! button.isEnabled())
        ink = ink.withMultipliedAlpha (0.45f);
    if (shouldDrawButtonAsDown)
        ink = ink.brighter (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        ink = ink.brighter (0.10f);

    g.setColour (ink);
    // Same rule as the deck's keys above: a tagged page chip is fitted to its
    // own button, everything else keeps this look and feel's size, and a caption
    // that still does not fit is ellipsised rather than silently clipped.
    const auto asked = button.getComponentID() == j37panel::chipCaptionComponentId
                           ? j37panel::fittedChipCaptionHeight (text.toRawUTF8(), 11.0f,
                                                                j37panel::chipCaptionMinHeight,
                                                                bounds.getWidth())
                           : 11.0f;
    g.setFont (shrinkingFont (text, asked, juce::Font::bold, bounds.getWidth()));
    g.drawText (text, bounds, juce::Justification::centred, true);
}

void J37InlineLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                             bool shouldDrawButtonAsHighlighted,
                                             bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    // The SAME rectangle a list or a key in the neighbouring cell uses.
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto isOn = button.getToggleState();
    const auto enabled = button.isEnabled();

    auto face = isOn ? palette.readout.interpolatedWith (palette.accent, 0.22f)
                     : palette.readout;

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        face = face.brighter (0.06f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 3.0f);

    const auto borderInk = palette.border.withAlpha (button.hasKeyboardFocus (false) ? 0.95f : 0.85f);
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.55f));
    g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

    g.setColour (palette.panel.darker (0.35f).withAlpha (0.5f));
    g.drawLine (bounds.getX() + 3.0f, bounds.getY() + 1.0f,
                bounds.getRight() - 3.0f, bounds.getY() + 1.0f, 0.8f);

    // The lamp: one explicit circular footprint at the plate's right end, lit by
    // the accent when the switch is on and sunk into the recess when it is off.
    // It is the only thing that changes size with the plate, so a tall SETTINGS
    // key and a compact EQ corner switch still show the same lamp-to-plate ratio.
    const auto lampDiameter = juce::jlimit (7.0f, 11.0f, bounds.getHeight() * 0.30f);
    const auto lampCentre = juce::Point<float> (bounds.getRight() - 12.0f - lampDiameter * 0.5f,
                                                bounds.getCentreY());

    if (isOn)
    {
        g.setColour (palette.accent.withAlpha (0.16f));
        g.fillEllipse (lampCentre.x - lampDiameter * 1.25f,
                       lampCentre.y - lampDiameter * 1.25f,
                       lampDiameter * 2.5f, lampDiameter * 2.5f);
    }

    g.setColour (isOn ? palette.accent : palette.readout.darker (0.45f));
    g.fillEllipse (lampCentre.x - lampDiameter * 0.5f, lampCentre.y - lampDiameter * 0.5f,
                   lampDiameter, lampDiameter);
    g.setColour (palette.knobEdge.withAlpha (isOn ? 0.9f : 0.55f));
    g.drawEllipse (lampCentre.x - lampDiameter * 0.5f, lampCentre.y - lampDiameter * 0.5f,
                   lampDiameter, lampDiameter, 0.8f);

    // The caption takes the plate's left side, up to the lamp's halo. Fitted to
    // the space that is actually left, so GUARD and UI SOUNDS read at the same
    // size on the same row.
    const auto captionArea = bounds.withTrimmedLeft (10.0f)
                                   .withRight (lampCentre.x - lampDiameter * 1.3f);

    if (captionArea.getWidth() > 6.0f)
    {
        // A switch with no caption of its own (the SETTINGS pairs, whose names
        // are the labels above their cells) says its STATE here instead, so the
        // plate is never a lamp in an empty box. A switch that carries a name -
        // the EQ corners' HP / LP, AUTOTUNE's, SPACE's SYNC - keeps it, because
        // there is no label above those to carry it for them.
        const auto named = button.getButtonText().toUpperCase();
        const auto caption = named.isNotEmpty() ? named : juce::String (isOn ? "ON" : "OFF");

        g.setColour (isOn ? palette.text : palette.secondary);
        g.setFont (shrinkingFont (caption,
                                   juce::jlimit (8.0f, 11.5f, bounds.getHeight() * 0.40f),
                                   juce::Font::bold, captionArea.getWidth()));
        g.drawText (caption, captionArea, juce::Justification::centredLeft, false);
    }
}
