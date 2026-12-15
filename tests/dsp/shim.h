// Minimal stand-in for the handful of JUCE helpers the extracted DSP uses, so
// the harness compiles with nothing but a C++17 compiler. Only what the
// extracted code actually calls is here: jmin / jmax / jlimit / roundToInt,
// MathConstants, and the two Decibels conversions. Anything the plugin's DSP needs
// that is missing will fail to compile rather than quietly behaving differently.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>

namespace juce
{
template <typename T>
constexpr T jmin (T a, T b) noexcept { return b < a ? b : a; }

template <typename T>
constexpr T jmax (T a, T b) noexcept { return a < b ? b : a; }

template <typename T>
constexpr T jlimit (T lo, T hi, T v) noexcept { return v < lo ? lo : (hi < v ? hi : v); }

// juce::roundToInt, spelled the way juce_MathsFunctions.h spells it: round half
// away from zero rather than truncate towards zero, which is what makes 2.5 into
// 3 and -2.5 into -3. It is here because ThreeBandEq.h turns a slope in dB per
// octave into a pole COUNT with it, and that header is now measured by a unit
// test of its own (tests/unit/) - not because the extracted signal path calls it.
template <typename T>
constexpr int roundToInt (T value) noexcept { return static_cast<int> (std::lround (value)); }

template <typename T>
struct MathConstants
{
    static constexpr T pi = static_cast<T> (3.14159265358979323846);
    static constexpr T twoPi = static_cast<T> (2.0 * 3.14159265358979323846);
    static constexpr T halfPi = static_cast<T> (0.5 * 3.14159265358979323846);
};

struct Decibels
{
    static float decibelsToGain (float decibels) noexcept
    {
        return std::pow (10.0f, decibels / 20.0f);
    }

    static float gainToDecibels (float gain, float floorDb = -100.0f) noexcept
    {
        if (gain <= 1.0e-6f)
            return floorDb;
        return 20.0f * std::log10 (gain);
    }
};

// A minimal stand-in for the two juce::String members NeuralStage needs when it
// is compiled with J37_HAS_RTNEURAL 0: the empty query the loaded-model guard
// uses, plus toStdString/from-string construction so the JSON path still type
// checks. The text IS stored here, because tests/neural/fixture_test.cpp now
// drives the real RTNeural loader through loadFromJson with a real JSON
// document - a stand-in that dropped the text would refuse every document at
// the isEmpty() check and could never tell a refused multichannel model from
// an empty one. Storing it changes nothing else: every other harness reads
// the same emptiness answers as before for the values they construct, and
// nothing here grows a dependency on JUCE's string semantics beyond
// emptiness and the stored bytes.
class String
{
public:
    String() = default;
    String (const char* text) : value (text == nullptr ? "" : text) {}
    String (const std::string& text) : value (text) {}

    bool isEmpty() const noexcept { return value.empty(); }
    bool isNotEmpty() const noexcept { return ! value.empty(); }

    std::string toStdString() const { return value; }

private:
    std::string value;
};

// A minimal stand-in for the list type the four saturation voice lists build.
// Like String above it is deliberately not the real thing: the harness has to
// type check the list builders (SaturationCore.h holds them beside the struct),
// never to call them, and a container that could actually be called would tempt
// the harness into depending on JUCE's semantics. What the real StringArray is
// asked to prove is checked by tests/dsp/check_headers_juce.sh instead.
class StringArray
{
public:
    void add (const String&) {}
    void add (const char*) {}

    int size() const noexcept { return 0; }
};

/** The harness compiles the extracted text with warnings as errors in places, so
    the innocuous ignoreUnused the shipping code uses must resolve here too. */
template <typename... Ts>
inline void ignoreUnused (Ts&&...) noexcept {}
} // namespace juce

