#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <execution>

namespace OpenLoco::Gfx
{
    // Calls work(y) for y = 0 .. count - 1, spread over the cores of the processor when it is worth it: the big
    // steps that go over every pixel of the sharp world. The rows must not depend on each other.
    template<typename Work>
    void forRows(int count, int width, Work&& work)
    {
        constexpr int kParts = 32;
        if (count < kParts || static_cast<int64_t>(count) * width < 100'000)
        {
            for (int y = 0; y < count; y++)
            {
                work(y);
            }
            return;
        }
        std::array<int, kParts> parts{};
        for (int i = 0; i < kParts; i++)
        {
            parts[i] = i;
        }
        std::for_each(std::execution::par, parts.begin(), parts.end(), [&](int part) {
            for (int y = count * part / kParts; y < count * (part + 1) / kParts; y++)
            {
                work(y);
            }
        });
    }
}
