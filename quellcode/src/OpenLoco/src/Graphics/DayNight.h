#pragma once

#include <cstdint>

namespace OpenLoco::Gfx
{
    struct RenderTarget;
}

// Multiplayer edition: day and night (v4.1).
//
// The world gets darker and bluer over a cycle of game days, the interface does not. Purely a
// way of drawing: nothing here touches game state, so it cannot desync, and each player can
// switch it on or off (config dayNight, view menu). The time of day comes from the game date,
// which both machines share, so in a network game both have night at the same time.
//
// It works on the 8 bit picture: right after the main window has drawn the world, every pixel
// of it is replaced by the palette colour closest to its darkened, blue tinted self (one table
// per darkness step). Lights in later versions are simply pixels drawn after that.
namespace OpenLoco::DayNight
{
    constexpr uint8_t kSteps = 8;

    // 0 = full daylight, kSteps = deepest night. 0 when switched off.
    uint8_t currentStep();

    // Darkens the world pixels of this render target (the main window's part of the frame).
    void apply(const Gfx::RenderTarget& rt);

    // Once per frame from the main window: repaints the world when the darkness step changes.
    void update();
}
