#pragma once

#include <cstdint>

namespace ofsim_simulation
{
class SimulationClock
{
public:
    void reset(std::uint64_t nowMs)
    {
        previousMs = nowMs;
        elapsedMs = 0;
    }

    std::uint64_t advance(std::uint64_t nowMs, int timeFactor)
    {
        const auto delta = nowMs - previousMs;
        previousMs = nowMs;
        if (timeFactor <= 0)
            return 0;

        const auto scaledDelta = delta * timeFactor;
        elapsedMs += scaledDelta;
        return scaledDelta;
    }

    std::uint64_t elapsed() const
    {
        return elapsedMs;
    }

private:
    std::uint64_t previousMs{0};
    std::uint64_t elapsedMs{0};
};
} // namespace ofsim_simulation
