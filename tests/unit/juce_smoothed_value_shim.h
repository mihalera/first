#pragma once
#include <algorithm>
#include <cmath>

namespace juce {
namespace ValueSmoothingTypes {
struct Linear {};
} // namespace ValueSmoothingTypes

template <typename FloatType, typename SmoothingType>
class SmoothedValue {
  public:
    explicit SmoothedValue(FloatType initialValue) noexcept :
        current(initialValue), target(initialValue) {}

    void reset(double sampleRate, double seconds) noexcept {
        reset(static_cast<int>(std::floor(sampleRate * seconds)));
    }

    void reset(int steps) noexcept {
        rampSteps = steps;
        setCurrentAndTargetValue(target);
    }

    void setCurrentAndTargetValue(FloatType value) noexcept {
        current = target = value;
        countdown = 0;
    }

    void setTargetValue(FloatType value) noexcept {
        if (rampSteps <= 0) {
            setCurrentAndTargetValue(value);
            return;
        }

        target = value;
        countdown = rampSteps;
        step = (target - current) / static_cast<FloatType>(countdown);
    }

    FloatType getNextValue() noexcept {
        if (countdown <= 0)
            return target;

        --countdown;
        if (countdown > 0)
            current += step;
        else
            current = target;
        return current;
    }

    FloatType getCurrentValue() const noexcept { return current; }
    FloatType getTargetValue() const noexcept { return target; }
    bool isSmoothing() const noexcept { return countdown > 0; }

    FloatType skip(int steps) noexcept {
        if (steps >= countdown) {
            setCurrentAndTargetValue(target);
            return target;
        }

        current += step * static_cast<FloatType>(steps);
        countdown -= steps;
        return current;
    }

  private:
    FloatType current = 0;
    FloatType target = 0;
    FloatType step = 0;
    int rampSteps = 0;
    int countdown = 0;
};
} // namespace juce
