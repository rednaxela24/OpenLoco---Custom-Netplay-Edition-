#pragma once

#include <cstdint>

namespace OpenLoco::Gfx
{
    struct RenderTarget;
}

// 28.12.2026: rain and snow now and then, for the eye only. Nothing here touches game state. When it
// rains follows from the game date and the season, which both machines of a network game share, so
// both see the same shower. Each player can switch it off (config weather, view menu).
namespace OpenLoco::Weather
{
    enum class Kind : uint8_t
    {
        none,
        rain,
        snow,
    };

    struct State
    {
        Kind kind = Kind::none;
        float strength = 0; // 0..1: a shower comes and goes, it does not start all at once
    };

    State current();

    // Roads in the rain, 0 (dry) to kSoaked: dark asphalt with puddles that mirror the lamps.
    constexpr uint8_t kSoaked = 3;
    uint8_t wetRoads();
    // Once per frame from the main window; true when it changed and the world has to be drawn anew.
    bool updateWetRoads();

    // How deep the snow lies in the open, 0 (none) to kDeepSnow. It gathers while it snows, stays
    // through most of the winter and melts in spring or when it rains. Follows from the game date as
    // well. The snow the game itself puts on high ground (SurfaceElement::snowCoverage, which decides
    // about farms and industries) is not touched: this is only what the eye sees.
    constexpr float kDeepSnow = 6.0f;
    void updateLyingSnow(); // before painting, not thread safe
    float lyingSnow();

    // How much of the ground it covers at a corner of a tile. The tiles around share the corner, so
    // the snow runs on from one to the next (Gfx::Hd::snowedLandImage).
    constexpr uint8_t kFullyCovered = 6;
    uint8_t fallenAt(int32_t x, int32_t y);

    // The same for the whole tile at x, y in the steps of snowCoverage: its own snow, or 5 where most
    // of it is white. dotted: with the dotted pictures of the game in between, for the zoomed out view.
    // The same for roofs and gardens on this tile, 0 to kFullyCovered.
    uint8_t snowOnHouse(uint8_t ownCoverage, int32_t x, int32_t y);
    uint8_t snowShownOn(uint8_t ownCoverage, int32_t x, int32_t y, bool dotted = false);

    // Drops or flakes over the world pixels of this render target, after the night and the lights.
    // Colour and brightness of the world under the clouds: DayNight.cpp.
    void draw(const Gfx::RenderTarget& rt, const State& weather);
}
