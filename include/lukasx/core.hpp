#pragma once

#include <lukasx/version.hpp>
#include "sim.hpp"

#include <algorithm>
#include <cmath>

namespace ax {
// Advance the clock once per frame and consume each available 120 Hz tick.
class FixedStep {
public:
    static constexpr double seconds = 1.0 / 120.0;

    void addFrame(double elapsedSeconds) noexcept {
        if (std::isfinite(elapsedSeconds))
            accumulated += std::clamp(elapsedSeconds, 0.0, 0.16);
    }

    bool nextTick() noexcept {
        if (accumulated < seconds) return false;
        accumulated -= seconds;
        return true;
    }

    // Read after consuming all available ticks to interpolate the render pose.
    float alpha() const noexcept { return static_cast<float>(accumulated / seconds); }
    void reset() noexcept { accumulated = 0.0; }

private:
    double accumulated = 0.0;
};
}
