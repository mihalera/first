// =============================================================================
//  Unit tests for cached machine mode and type switches -
//  Source/DSP/EngineSwitches.h.
// =============================================================================
#include "shim.h"

#include "DSP/EngineSwitches.h"

#include <catch_amalgamated.hpp>

#include <atomic>

TEST_CASE("EngineSwitches: absent parameters use the legacy defaults") {
    const auto values = j37switches::read({});

    CHECK_FALSE(values.modernMode);
    CHECK_FALSE(values.lofiMode);
    CHECK(values.delayType == 0);
    CHECK(values.valveType == 0);
    CHECK(values.pentodeType == 0);
    CHECK(values.triodeType == 0);
    CHECK(values.transistorType == 0);
    CHECK(values.transformerType == 0);
    CHECK(values.digitalType == 0);
    CHECK(values.vinylType == 0);
}

TEST_CASE("EngineSwitches: modern and lofi switches use the half-scale boundary") {
    std::atomic<float> modern{0.49f};
    std::atomic<float> lofi{0.50f};
    j37switches::Handles handles;
    handles.modernMode = &modern;
    handles.lofiMode = &lofi;

    auto values = j37switches::read(handles);
    CHECK_FALSE(values.modernMode);
    CHECK(values.lofiMode);

    modern.store(0.50f);
    values = j37switches::read(handles);
    CHECK(values.modernMode);
    CHECK_FALSE(values.lofiMode);

    lofi.store(1.0f);
    values = j37switches::read(handles);
    CHECK(values.modernMode);
    CHECK_FALSE(values.lofiMode);
}

TEST_CASE("EngineSwitches: type indices clamp to each list but delay type stays raw") {
    std::atomic<float> delay{-8.0f};
    std::atomic<float> valve{100.0f};
    std::atomic<float> pentode{-3.0f};
    std::atomic<float> triode{2.9f};
    std::atomic<float> vinyl{100.0f};

    j37switches::Handles handles;
    handles.delayType = &delay;
    handles.valveType = &valve;
    handles.pentodeType = &pentode;
    handles.triodeType = &triode;
    handles.vinylType = &vinyl;

    const auto values = j37switches::read(handles);
    CHECK(values.delayType == -8);
    CHECK(values.valveType == valveTypeCount - 1);
    CHECK(values.pentodeType == 0);
    CHECK(values.triodeType == 2);
    CHECK(values.vinylType == vinylTypeCount - 1);
}

TEST_CASE("EngineSwitches: held spindown state changes only when a handle exists") {
    std::atomic<bool> held{true};
    std::atomic<float> raw{0.49f};

    j37switches::storeSpindownHeld(nullptr, held);
    CHECK(held.load());

    j37switches::storeSpindownHeld(&raw, held);
    CHECK_FALSE(held.load());

    raw.store(0.50f);
    j37switches::storeSpindownHeld(&raw, held);
    CHECK(held.load());
}
