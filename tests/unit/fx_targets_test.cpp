// =============================================================================
//  Unit tests for creative effects rack targets - Source/DSP/FxTargets.h.
// =============================================================================
#include "DSP/FxTargets.h"

#include <catch_amalgamated.hpp>

#include <atomic>

TEST_CASE("FxTargets: missing parameters default all stages off except neutral speed") {
    const auto targets = j37dsp::readFxTargets({});

    CHECK(targets.wah == 0.0f);
    CHECK(targets.antiSpike == 0.0f);
    CHECK(targets.gate == 0.0f);
    CHECK(targets.overdrive == 0.0f);
    CHECK(targets.fuzz == 0.0f);
    CHECK(targets.wavefolder == 0.0f);
    CHECK(targets.bitcrusher == 0.0f);
    CHECK(targets.rateCrusher == 0.0f);
    CHECK(targets.ringMod == 0.0f);
    CHECK(targets.octaver == 0.0f);
    CHECK(targets.pitch == 0.0f);
    CHECK(targets.comb == 0.0f);
    CHECK(targets.formant == 0.0f);
    CHECK(targets.dynamicEq == 0.0f);
    CHECK(targets.deEsser == 0.0f);
    CHECK(targets.chorus == 0.0f);
    CHECK(targets.flanger == 0.0f);
    CHECK(targets.phaser == 0.0f);
    CHECK(targets.tremolo == 0.0f);
    CHECK(targets.vibrato == 0.0f);
    CHECK(targets.rotary == 0.0f);
    CHECK(targets.vocoder == 0.0f);
    CHECK(targets.granular == 0.0f);
    CHECK(targets.spectral == 0.0f);
    CHECK(targets.stutter == 0.0f);
    CHECK(targets.speed == 0.5f);
}

TEST_CASE("FxTargets: all rack handles map independently and without scaling") {
    std::atomic<float> wah{0.10f};
    std::atomic<float> antiSpike{0.20f};
    std::atomic<float> gate{0.30f};
    std::atomic<float> overdrive{0.40f};
    std::atomic<float> fuzz{0.50f};
    std::atomic<float> wavefolder{0.60f};
    std::atomic<float> bitcrusher{0.70f};
    std::atomic<float> rateCrusher{0.80f};
    std::atomic<float> ringMod{0.90f};
    std::atomic<float> octaver{0.15f};
    std::atomic<float> pitch{0.25f};
    std::atomic<float> comb{0.35f};
    std::atomic<float> formant{0.45f};
    std::atomic<float> dynamicEq{0.55f};
    std::atomic<float> deEsser{0.65f};
    std::atomic<float> chorus{0.75f};
    std::atomic<float> flanger{0.85f};
    std::atomic<float> phaser{0.95f};
    std::atomic<float> tremolo{0.12f};
    std::atomic<float> vibrato{0.22f};
    std::atomic<float> rotary{0.32f};
    std::atomic<float> vocoder{0.42f};
    std::atomic<float> granular{0.52f};
    std::atomic<float> spectral{0.62f};
    std::atomic<float> stutter{0.72f};
    std::atomic<float> speed{0.88f};

    j37dsp::FxHandles handles;
    handles.wah = &wah;
    handles.antiSpike = &antiSpike;
    handles.gate = &gate;
    handles.overdrive = &overdrive;
    handles.fuzz = &fuzz;
    handles.wavefolder = &wavefolder;
    handles.bitcrusher = &bitcrusher;
    handles.rateCrusher = &rateCrusher;
    handles.ringMod = &ringMod;
    handles.octaver = &octaver;
    handles.pitch = &pitch;
    handles.comb = &comb;
    handles.formant = &formant;
    handles.dynamicEq = &dynamicEq;
    handles.deEsser = &deEsser;
    handles.chorus = &chorus;
    handles.flanger = &flanger;
    handles.phaser = &phaser;
    handles.tremolo = &tremolo;
    handles.vibrato = &vibrato;
    handles.rotary = &rotary;
    handles.vocoder = &vocoder;
    handles.granular = &granular;
    handles.spectral = &spectral;
    handles.stutter = &stutter;
    handles.speed = &speed;

    const auto targets = j37dsp::readFxTargets(handles);
    CHECK(targets.wah == 0.10f);
    CHECK(targets.antiSpike == 0.20f);
    CHECK(targets.gate == 0.30f);
    CHECK(targets.overdrive == 0.40f);
    CHECK(targets.fuzz == 0.50f);
    CHECK(targets.wavefolder == 0.60f);
    CHECK(targets.bitcrusher == 0.70f);
    CHECK(targets.rateCrusher == 0.80f);
    CHECK(targets.ringMod == 0.90f);
    CHECK(targets.octaver == 0.15f);
    CHECK(targets.pitch == 0.25f);
    CHECK(targets.comb == 0.35f);
    CHECK(targets.formant == 0.45f);
    CHECK(targets.dynamicEq == 0.55f);
    CHECK(targets.deEsser == 0.65f);
    CHECK(targets.chorus == 0.75f);
    CHECK(targets.flanger == 0.85f);
    CHECK(targets.phaser == 0.95f);
    CHECK(targets.tremolo == 0.12f);
    CHECK(targets.vibrato == 0.22f);
    CHECK(targets.rotary == 0.32f);
    CHECK(targets.vocoder == 0.42f);
    CHECK(targets.granular == 0.52f);
    CHECK(targets.spectral == 0.62f);
    CHECK(targets.stutter == 0.72f);
    CHECK(targets.speed == 0.88f);
}

TEST_CASE("FxTargets: each read reflects the atomic value present at the block boundary") {
    std::atomic<float> fuzz{0.2f};
    j37dsp::FxHandles handles;
    handles.fuzz = &fuzz;

    CHECK(j37dsp::readFxTargets(handles).fuzz == 0.2f);
    fuzz.store(0.7f);
    CHECK(j37dsp::readFxTargets(handles).fuzz == 0.7f);
    CHECK(j37dsp::readFxTargets({}).fuzz == 0.0f);
}
