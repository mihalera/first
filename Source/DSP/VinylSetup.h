// =============================================================================
//  The vinyl stage's per-block setup: the type voices, the platter, the five
//  record faults and the three selectors that re-voice the playback chain.
//
//  This is a stage taken out of processTapeEngine(). It was a lambda capturing
//  the engine's block, which
//  made it readable only from inside a 1,000-line function and measurable by
//  nothing; as a pure function of the two stages, the engine rate, the block's
//  switch values and the noise department's one gain, a harness can configure two
//  VinylStage instances and read every field it set.
//
//  Nothing here touches audio: every line writes a COEFFICIENT or a voicing into
//  the stage, and the stage does the per-sample work.
//
//  The conventions of the directory apply, and they are stated in J37Math.h: one
//  concern per header, the header includes what it needs, and it does not pull JUCE
//  in. It names `juce::jlimit`, which its includer has already declared.
// =============================================================================
#pragma once

#include "HotPathMath.h"
#include "TapeVoicing.h"
#include "VinylStage.h"

namespace j37vinyl
{

/** The switch values and fault amounts one block hands the vinyl stages.

    The five amounts are the RECORD page's own controls; the four indexes are the
    choice parameters, already clamped to their lists by the caller. */
struct Setup
{
    int type = 0;
    int speed = 0;
    int generation = 0;
    int turntable = 0;
    int cartridge = 0;
    float dust = 0.0f;
    float scratch = 0.0f;
    float warp = 0.0f;
    float electrical = 0.0f;
    float clicks = 0.0f;
};

/** Configures both vinyl stages for one block.

    `recordNoiseLevel` is the noise department's single gain - NOISE (the mix,
    whose own parameter is 0..1 and whose 0.5 is unity) times NOISE LVL (the level
    of the sources). Both are smoothed members of the engine, and both are READ by
    the caller rather than passed as two numbers because the five faults below are
    set on the stage as plain amounts, not as call arguments like the crackle and
    the rumble are. */
inline void configureStages (VinylStage& left, VinylStage& right, float rate,
                             const Setup& values, float recordNoiseLevel) noexcept
{
    const int vinylSpeedIndex = juce::jlimit (0, 3, values.speed);

    //  OFF is the fourth entry: the platter's ROTATION is not modelled,
    //  so what is left is the disc itself - no wander, and the fault
    //  rates at their neutral 33 rpm reference instead of a choice's own.
    const bool platterOff = vinylSpeedIndex >= 3;
    const int platterIndex = platterOff ? 0 : vinylSpeedIndex;
    VinylStage* vinylStages[2] = { &left, &right };

    // riaa, rumble, crackle, decay, surface
    static constexpr float vinylVoices[6][5] =
    {
        // Standard LP: the reference pressing. Full RIAA, quiet surface.
        { 0.45f, 1.00f, 0.60f, 0.99850f, 0.00f },
        // Single: less play per side, wider grooves, a little more top. The
        // rumble is lower - a single spins faster and the bearing sees less
        // time under the stylus.
        { 0.42f, 0.80f, 0.70f, 0.99820f, 0.00f },
        // Shellac 78: pre-vinyl. Shellac is abrasive, so the surface is
        // LOUD between every note, the groove hiss is continuous, the
        // rumble is a wind-up motor's, and there is no RIAA to undo - 78s
        // predate the curve, so the tilt here is the rougher blunt one.
        { 0.18f, 1.60f, 1.35f, 0.99700f, 1.00f },
        // Worn Classic: a well-loved record. The ticks multiply and ring,
        // the surface hiss rises, the top end has been played off.
        { 0.40f, 1.15f, 1.60f, 0.99880f, 0.35f },
        // Dubplate: soft lacquer, loud cut, played minutes after the cut.
        // Crackle is nearly absent and the RIAA is hot - the lathe was
        // pushed for a sound system.
        { 0.55f, 0.90f, 0.25f, 0.99900f, 0.05f },
        // Half-Speed Master: the cleanest pressing. The lathe tracked at
        // half speed, so the RIAA is deep and the surface is almost silent.
        { 0.55f, 0.70f, 0.30f, 0.99920f, 0.02f },
    };

    // VINYL TYPE = OFF: no DISC at all.
    //
    // The record is removed from the turntable, so what is left is the
    // PLAYBACK CHAIN with nothing in the groove: no RIAA, no crackle, no
    // rumble, no groove hiss, no surface character. The stage's own controls
    // (DUST, SCRATCH, WARP, CLICKS, ELECTRICAL) still work, because they
    // describe the record and the deck modelling rather than the pressing -
    // but with the disc off they act on a silent groove, so the faults that
    // need programme (dust, which follows the level) fall silent with it.
    //
    // It is the reference state for hearing what the DISC contributes.
    static constexpr int vinylModelOffIndex = 6; // matches vinylTypeCount - 1 ("Off")
    const bool vinylTypeOff = (values.type >= vinylModelOffIndex);
    const auto& v = vinylVoices[juce::jlimit (0, 5, values.type)];
    const float rateScale = 48000.0f / juce::jmax (8000.0f, rate);
    const float crackleDecayScaled = std::pow (v[3], rateScale);
    const float surfaceScaled = vinylTypeOff ? 0.0f : v[4] * recordNoiseLevel;
    left.riaaAmount = vinylTypeOff ? 0.0f : v[0];
    left.rumbleAmount = vinylTypeOff ? 0.0f : v[1];
    left.crackleAmount = vinylTypeOff ? 0.0f : v[2];
    left.crackleDecay = crackleDecayScaled;
    left.surfaceNoise = surfaceScaled;
    left.rateScale = rateScale;
    left.clickDecay = std::pow (0.62f, rateScale);
    right.riaaAmount = vinylTypeOff ? 0.0f : v[0];
    right.rumbleAmount = vinylTypeOff ? 0.0f : v[1];
    right.crackleAmount = vinylTypeOff ? 0.0f : v[2];
    right.crackleDecay = crackleDecayScaled;
    right.surfaceNoise = surfaceScaled;
    right.rateScale = rateScale;
    right.clickDecay = std::pow (0.62f, rateScale);

    // VINYL SPEED selects one of the three platter-rate setups.
    static constexpr float wanderRate[3] = { 0.62f, 1.10f, 3.30f };   // Hz
    static constexpr float wanderDepth[3] = { 0.010f, 0.016f, 0.028f };

    for (auto* stage : vinylStages)
    {
        stage->vinylWowIncrement = wanderRate[platterIndex] / rate;
        // The turntable scales the depth (see the voicing below, which runs
        // after this and overwrites it with the scale applied) - the deck's
        // stability is what decides how much of the disc's wander you hear.
        // With the platter's speed OFF there is no wander to scale.
        stage->speedModulation = platterOff ? 0.0f : wanderDepth[platterIndex];

        // Every one of the four faults' rates is derived from the SAME platter
        // speed the wander uses, because they are all consequences of how fast
        // the disc turns: a scratch closes on the stylus once per revolution,
        // a warp lifts it once per revolution, and a 78's motor hums over a
        // winding that is not synchronised to a 33's at all. Deriving them from
        // one number is what makes the faults belong to the SAME record instead
        // of being four unrelated generators.
        const float revolutionHz = wanderRate[platterIndex];

        stage->scratchIncrement = revolutionHz / rate;
        stage->warpIncrement = revolutionHz / rate;

        // The dust's bandwidth is a real corner frequency - the grit sits above
        // the programme's own top end - converted the same way every other
        // coefficient here is. It also opens slightly with the platter speed,
        // because a faster stylus excites finer grit.
        stage->dustCoefficient = onePoleCoefficientHz (
            6000.0f + 2000.0f * static_cast<float> (platterIndex), rate);

        // Mains hum is the one rate that is NOT the disc's: it is the supply's.
        // 50 Hz is the standard outside North America and 60 Hz inside it; the
        // engine uses the host's declared sample rate to place it and defaults
        // to 50 Hz, which is the more common supply and the lower, more audible
        // hum. The second harmonic is set from the same base so the two can
        // never lose their 2:1 relationship.
        constexpr float humHz = 50.0f;
        stage->humIncrement = humHz / rate;
        stage->humIncrement2 = humHz * 2.0f / rate;

        // The four amounts, read once per block like every other control. They
        // are squared inside the stage, so the control's travel is gentle at the
        // bottom (a little dust is a little dust) and the top end is where the
        // damage actually sounds like damage.
        //
        // NOISE and NOISE LVL scale them too. The pointer used to stop at the
        // crackle and the rumble (those arrive at process() already multiplied),
        // which left the five RECORD-page faults audible with NOISE at zero - a
        // record that ticks, hisses and hums while the panel says there is no
        // noise. The noise department is one department: the mix sets how much
        // of it reaches the output and the level sets how loud its sources are,
        // and every source it owns - the tape floor, the disc's surface and the
        // record's five faults - answers to both.
        stage->dustAmount = values.dust * recordNoiseLevel;
        stage->scratchAmount = values.scratch * recordNoiseLevel;
        stage->warpAmount = values.warp * recordNoiseLevel;
        stage->electricalAmount = values.electrical * recordNoiseLevel;

        // CLICKS rides the same platter-locked rate as the scratch and the
        // warp, because the periodic half of it IS a once-per-revolution
        // event: a pressing fault crossed by the stylus every turn. It answers
        // to NOISE and NOISE LVL for the same reason the four above do.
        stage->clickAmount = values.clicks * recordNoiseLevel;
        stage->clickIncrement = revolutionHz / rate;

        // The split the GENERATION and CARTRIDGE tilts both act around: a
        // real playback-band boundary at 1.2 kHz, converted the same way
        // every other coefficient here is. One coefficient, two users, so
        // the two controls cannot disagree about where the boundary is.
        stage->cartridgeCoefficient = onePoleCoefficientHz (1200.0f, rate);
    }

    // ------------------------------------------------------------------
    //  GENERATION, TURNTABLE and CARTRIDGE - the voicing of the three
    //  selectors. They are read once per block here, and the stage applies
    //  them per sample, exactly like the type voices above.
    // ------------------------------------------------------------------
    const auto generationIndex = values.generation;
    const auto turntableIndex = values.turntable;
    const auto cartridgeIndex = values.cartridge;

    struct GenerationVoice { float topLoss; float bottomLift; float noise; };
    //  The fourth entry is OFF: a flat pair and no extra noise, so the cut
    //  contributes nothing to a record that is still being played.
    static constexpr GenerationVoice generationVoices[4]
    {
        { 0.94f, 1.02f, 1.00f },
        { 1.03f, 1.00f, 0.90f },
        { 0.80f, 1.08f, 1.35f },
        { 1.00f, 1.00f, 1.00f },
    };
    struct TurntableVoice { float wowScale; float stability; };
    //  OFF: the platter does not rescale the wander at all, so the disc's
    //  own speed error is heard exactly as the type set it.
    static constexpr TurntableVoice turntableVoices[4]
    {
        { 1.10f, 1.15f }, { 0.55f, 0.70f }, { 1.35f, 1.55f },
        { 1.00f, 1.00f },
    };
    struct CartridgeVoice { float top; float bottom; float noise; float hiss; };
    //  OFF: a flat pair and no added noise - nothing is reading the groove
    //  differently from the reference.
    static constexpr CartridgeVoice cartridgeVoices[4]
    {
        { 0.94f, 1.04f, 1.00f, 1.00f },
        { 1.12f, 0.96f, 1.05f, 1.30f },
        { 1.05f, 1.12f, 1.30f, 1.10f },
        { 1.00f, 1.00f, 1.00f, 1.00f },
    };

    const auto& generation = generationVoices[generationIndex];
    const auto& turntable = turntableVoices[turntableIndex];
    const auto& cartridge = cartridgeVoices[cartridgeIndex];
    for (auto* stage : vinylStages)
    {
        stage->generationTopLoss = generation.topLoss;
        stage->generationBottomLift = generation.bottomLift;
        stage->generationNoiseScale = generation.noise;
        stage->turntableWowScale = turntable.wowScale;
        stage->turntableStability = turntable.stability;
        stage->cartridgeTopGain = cartridge.top;
        stage->cartridgeBottomGain = cartridge.bottom;
        stage->cartridgeNoiseGain = cartridge.noise * generation.noise;
        stage->cartridgeHissGain = cartridge.hiss * generation.noise;
        stage->speedModulation *= turntable.stability;
        stage->vinylWowIncrement *= turntable.wowScale;
    }
}

} // namespace j37vinyl
