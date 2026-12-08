// =============================================================================
//  Unit tests for model-name completeness and JUCE list conversion -
//  Source/DSP/ModelTypeList.h.
// =============================================================================
#include "juce_string_array_shim.h"

#include "DSP/ModelTypeList.h"

#include <catch_amalgamated.hpp>

#include <array>

TEST_CASE("ModelTypeList: completeness accepts fully populated and empty arrays") {
    constexpr std::array<const char *, 3> complete{"Tape", "Chrome", "Off"};
    constexpr std::array<const char *, 0> empty{};

    STATIC_CHECK(j37model::namesAreComplete(complete));
    STATIC_CHECK(j37model::namesAreComplete(empty));
}

TEST_CASE("ModelTypeList: completeness rejects a missing name slot") {
    constexpr std::array<const char *, 3> missingMiddle{"Tape", nullptr, "Off"};
    constexpr std::array<const char *, 2> missingTail{"Tape", nullptr};

    STATIC_CHECK_FALSE(j37model::namesAreComplete(missingMiddle));
    STATIC_CHECK_FALSE(j37model::namesAreComplete(missingTail));
}

TEST_CASE("ModelTypeList: conversion retains choice count, spelling and order") {
    constexpr std::array<const char *, 4> names{"J37", "Ampex 456", "Chrome", "OFF"};
    const auto choices = j37model::toStringArray(names);

    REQUIRE(choices.size() == 4);
    CHECK(choices[0].toStdString() == "J37");
    CHECK(choices[1].toStdString() == "Ampex 456");
    CHECK(choices[2].toStdString() == "Chrome");
    CHECK(choices[3].toStdString() == "OFF");
}
