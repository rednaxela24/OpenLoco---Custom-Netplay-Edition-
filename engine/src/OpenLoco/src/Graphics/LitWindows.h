#pragma once

#include <OpenLoco/Engine/Ui/Point.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace OpenLoco::Gfx
{
    struct RenderTarget;
}

// Lit windows at night (27.12.2026). The original artists painted the windows of every town
// building, headquarters, factory and station in one palette colour that hardly appears
// anywhere else, a dark red. So the windows can be found in the pictures themselves: connected
// patches of that colour, long bands and glass fronts cut into panes. Each window of each house is
// then lit or dark for itself. Until now a house only had a warm spot at its front corner.
//
// Lit windows go into the tag buffer (Graphics/Lights.h) right after the silhouette of their
// building, as values of their own - whatever is painted in front later covers them. Purely
// visual, no game state.
//
// Vehicles (28.12.2026): a coach with passengers had a warm spot in its middle ("a random light in the
// middle of the train") while its windows stayed black. In the new pictures it is known where the panes
// are (Gfx::Hd::lightMaskOf), so now they are lit themselves: all of them, in one colour per vehicle.
namespace OpenLoco::LitWindows
{
    constexpr uint8_t kFirstVehicleTag = 232; // 232..235: a lit pane of a vehicle
    constexpr uint8_t kFirstFlameTag = 236;   // 236..238: a flame, red to yellow
    constexpr uint8_t kSignTag = 239;         // the figures of a sign
    // The colour of light a tag from kFirstVehicleTag on stands for, 0 for none.
    uint8_t lightOf(uint8_t tag);

    constexpr uint16_t kAlwaysLitWindow = 255; // number of a window in a .hdl mask that never goes dark at night
    constexpr uint8_t kFirstHouseTag = 240;   // 240..255: a lit window, one value per colour of light

    // Some pictures made by Gfx::Hd are gone and their numbers free for others, see Hd::trimLandImages().
    void forgetLand();

    enum class Use : uint8_t
    {
        building, // some rooms dark, some lit
        station,  // mostly lit
    };

    // Once per frame, before the world is painted. clock: game ticks, for lights going on and off.
    void beginFrame(uint8_t darknessStep, uint32_t clock);

    // Marks the shining figures of a sign (Gfx::Hd::signImage) drawn in the sharp world.
    void tagSign(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t background, uint8_t owner);

    // Marks the lit windows of a picture just drawn with the tag `owner` on the tag target.
    void tag(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner, Use use);

    // Flames of a factory (28.12.2026): the torches of a refinery went as dark at night as the tower
    // under them. They are painted in colours of their own, so they are found like the windows. They keep
    // their colours at night; the result says where the flame is, for the light it throws on the works.
    struct Flame
    {
        Ui::Point pos; // its middle, in the same units as pos
        int pixels;    // how large it is
    };
    std::vector<Flame> tagFlames(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner);

    enum class Tone : uint8_t
    {
        warm, // bulbs
        pale, // neon tubes
    };

    // The same for the panes of a vehicle, if they are known for this picture.
    void tagVehicle(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner, Tone tone);

    // After the night colours are applied: puts the light into the windows. stride: from one row to the next.
    void paintRows(uint8_t* pixels, const uint8_t* tags, size_t stride, int count, int rows);
}
