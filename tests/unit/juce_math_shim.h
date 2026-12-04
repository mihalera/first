#pragma once
#include <algorithm>

namespace juce {
template <typename T>
constexpr T jlimit(T lower, T upper, T value) noexcept {
    return value < lower ? lower : (upper < value ? upper : value);
}
} // namespace juce
