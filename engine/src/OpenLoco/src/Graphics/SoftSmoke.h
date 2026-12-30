#pragma once

#include <OpenLoco/Engine/Ui/Point.hpp>
#include <cstdint>

namespace OpenLoco
{
    struct ImageId;
}

namespace OpenLoco::Gfx
{
    struct RenderTarget;
}

// Multiplayer edition (28.12.2026): steam and smoke of engines as soft, see-through clouds in HD.
//
// The game's puffs are up to 21 x 14 hard pixels that crumble to single dots. In the doubled
// picture each of them is drawn as a cloud made from that very image: the same size, place and
// light, but with soft edges, and what crumbled becomes a thin veil. The exhaust of diesels, which
// the game draws as a mere shadow (a blended image), becomes a thin dark one. Only a way of drawing.
namespace OpenLoco::Gfx::SoftSmoke
{
    // False: not an HD picture, or the image is no grey smoke (sparks); draw it as usual.
    bool draw(const RenderTarget& rt, const Ui::Point& pos, const ImageId& image);

    // What of it is thick enough to catch light, in the tag buffer (Graphics/Lights.h).
    void tag(const RenderTarget& rt, const Ui::Point& pos, const ImageId& image, uint8_t value);
}
