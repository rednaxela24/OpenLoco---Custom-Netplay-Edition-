#pragma once

#include <OpenLoco/Engine/Ui/Rect.hpp>
#include <cstdint>
#include <optional>

namespace OpenLoco::Gfx
{
    // TODO: Convert this to a handle once everything is implemented.
    // Depending on the rendering engine this could be a buffer on GPU or RAM.
    struct RenderTarget
    {
        uint8_t* bits;      // 0x00
        int16_t x;          // 0x04
        int16_t y;          // 0x06
        int16_t width;      // 0x08
        int16_t height;     // 0x0A
        int16_t pitch;      // 0x0C note: this is actually (pitch - width)
        uint16_t zoomLevel; // 0x0E
        // v5.0 sharp world: 1 = two pixels per unit of x/y/width/height in both directions
        // ("zoom -1"); pitch then counts those small pixels too. Drawing code doubles
        // positions and uses the 2x images (Graphics/HdSprites.h).
        uint8_t hd = 0;

        // Pixels of one row / number of rows in the buffer.
        int32_t pixelWidth() const { return hd ? width * 2 : width >> zoomLevel; }
        int32_t pixelHeight() const { return hd ? height * 2 : height >> zoomLevel; }

        Ui::Rect getUiRect() const;
        Ui::Rect getDrawableRect() const;
    };

    std::optional<RenderTarget> clipRenderTarget(const RenderTarget& src, const Ui::Rect& newRect);
}
