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
// per darkness step). Where a light falls the darkening is partly lifted (v4.7, Lights.h).
namespace OpenLoco::DayNight
{
    constexpr uint8_t kSteps = 8;
    // How strongly a pixel can be lit: 0 = plain night, kLightLevels = day colours, warm tinted.
    constexpr uint8_t kLightLevels = 16;
    // Tint of the light: the levels of each follow those of the one before, so a pixel lit by a
    // red lamp at level 3 has the value kLightLevels + 3 in the light map.
    constexpr uint8_t kLightTints = 6; // 0 warm lamp light, 1 red, 2 green, 3 white (lamps, flashes), 4 the beam of a headlight, 5 fire

    // 0 = full daylight, kSteps = deepest night. 0 when switched off.
    uint8_t currentStep();

    // False as soon as the light changes the colours: at night, but also in the glow of the low
    // sun before it gets dark.
    bool isPlainDay();

    // Darkens the world pixels of this render target (the main window's part of the frame).
    // What a colour looks like at the current step, without any light.
    uint8_t nightColour(uint8_t index);

    // lightMap: one value per pixel (rt.width x rt.height, 0..kLightLevels * kLightTints) or nullptr.
    void apply(const Gfx::RenderTarget& rt, const uint8_t* lightMap = nullptr);

    // Light of this colour falling on (or mirrored by) something of that one; share: how much, in 16ths.
    uint8_t shineOn(uint8_t light, uint8_t surface, uint8_t share);

    // The colour of the game that comes closest, the hue counting more than the brightness.
    uint8_t closestColour(float r, float g, float b);

    // Once per frame from the main window: repaints the world when the darkness step changes.
    void update();
}
