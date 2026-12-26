#include <lukasx/core.hpp>

#include <limits>

int main() {
    ax::FixedStep clock;
    clock.addFrame(ax::FixedStep::seconds * 0.5);
    if (clock.nextTick() || clock.alpha() != 0.5f) return 1;
    clock.addFrame(ax::FixedStep::seconds * 0.5);
    if (!clock.nextTick() || clock.nextTick() || clock.alpha() != 0.0f) return 2;

    clock.addFrame(-10.0);
    clock.addFrame(std::numeric_limits<double>::infinity());
    if (clock.nextTick() || clock.alpha() != 0.0f) return 3;

    clock.addFrame(10.0);
    int ticks = 0;
    while (clock.nextTick()) ++ticks;
    if (ticks != 19 || clock.alpha() < 0.0f || clock.alpha() >= 1.0f) return 4;
    clock.reset();
    return clock.nextTick() || clock.alpha() != 0.0f ? 5 : 0;
}
