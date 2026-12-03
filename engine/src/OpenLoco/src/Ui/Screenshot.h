#pragma once

#include <cstdint>
#include <string>

namespace OpenLoco::Ui
{
    enum class ScreenshotType : uint8_t
    {
        regular = 0,
        giant = 1,
    };

    void triggerScreenshotCountdown(int8_t numTicks, ScreenshotType type);
    void handleScreenshotCountdown();

    // Multiplayer edition: the current frame as PNG at this path, without a message window
    // (Showcase.cpp, --lightshot).
    void saveScreenshotTo(const std::string& path);
}
