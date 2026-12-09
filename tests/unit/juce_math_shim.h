#pragma once
#include <algorithm>
#include <cmath>
#include <type_traits>

namespace juce {
template <typename T>
constexpr T jmax(T a, T b) noexcept {
    return a < b ? b : a;
}

template <typename T>
constexpr T jlimit(T lower, T upper, T value) noexcept {
    return value < lower ? lower : (upper < value ? upper : value);
}

template <typename T>
constexpr int roundToInt(T value) noexcept {
    return static_cast<int>(std::lround(value));
}

template <typename T>
struct MathConstants {
    static constexpr T twoPi = static_cast<T>(6.28318530717958647692);
};
} // namespace juce
