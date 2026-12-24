// =============================================================================
//  Unit tests for creative effects rack targets - Source/DSP/FxTargets.h.
// =============================================================================
#include "DSP/FxTargets.h"

#include <catch_amalgamated.hpp>

#include <atomic>

TEST_CASE("FxTargets: missing parameters default all stages off except neutral speed") {
    const auto targets = j37dsp::readFxTargets({});

    CHECK(targets.wah == 0.0f);
    CHECK(targets.gate == 0.0f);
    CHECK(targets.bitcrusher == 0.0f);
    CHECK(targets.rateCrusher == 0.0f);
    CHECK(targets.ringMod == 0.0f);
    CHECK(targets.octaver == 0.0f);
    CHECK(targets.pitch == 0.0f);
    CHECK(targets.comb == 0.0f);
    CHECK(targets.formant == 0.0f);
    CHECK(targets.deHarsh == 0.0f);
    CHECK(targets.deBox == 0.0f);
    CHECK(targets.mouthDeClick == 0.0f);
    CHECK(targets.antiSpike == 0.0f);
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
    std::atomic<float> gate{0.30f};
    std::atomic<float> bitcrusher{0.70f};
    std::atomic<float> rateCrusher{0.80f};
    std::atomic<float> ringMod{0.90f};
    std::atomic<float> octaver{0.15f};
    std::atomic<float> pitch{0.25f};
    std::atomic<float> comb{0.35f};
    std::atomic<float> formant{0.45f};
    std::atomic<float> deHarsh{0.55f};
    std::atomic<float> deBox{0.56f};
    std::atomic<float> mouthDeClick{0.57f};
    std::atomic<float> antiSpike{0.58f};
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
    handles.gate = &gate;
    handles.bitcrusher = &bitcrusher;
    handles.rateCrusher = &rateCrusher;
    handles.ringMod = &ringMod;
    handles.octaver = &octaver;
    handles.pitch = &pitch;
    handles.comb = &comb;
    handles.formant = &formant;
    handles.deHarsh = &deHarsh;
    handles.deBox = &deBox;
    handles.mouthDeClick = &mouthDeClick;
    handles.antiSpike = &antiSpike;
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
    CHECK(targets.gate == 0.30f);
    CHECK(targets.bitcrusher == 0.70f);
    CHECK(targets.rateCrusher == 0.80f);
    CHECK(targets.ringMod == 0.90f);
    CHECK(targets.octaver == 0.15f);
    CHECK(targets.pitch == 0.25f);
    CHECK(targets.comb == 0.35f);
    CHECK(targets.formant == 0.45f);
    CHECK(targets.deHarsh == 0.55f);
    CHECK(targets.deBox == 0.56f);
    CHECK(targets.mouthDeClick == 0.57f);
    CHECK(targets.antiSpike == 0.58f);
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
    std::atomic<float> chorus{0.2f};
    j37dsp::FxHandles handles;
    handles.chorus = &chorus;

    CHECK(j37dsp::readFxTargets(handles).chorus == 0.2f);
    chorus.store(0.7f);
    CHECK(j37dsp::readFxTargets(handles).chorus == 0.7f);
    CHECK(j37dsp::readFxTargets({}).chorus == 0.0f);
}
