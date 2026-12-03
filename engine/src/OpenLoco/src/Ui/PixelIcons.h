#pragma once

#include "Graphics/Colour.h"
#include <cstddef>
#include <cstdint>
#include <span>

namespace OpenLoco::Gfx
{
    class DrawingContext;
}

// Multiplayer edition: small hand drawn icons for menus that have no sprite in the game data.
//
// Each icon is a grid of characters, one per pixel; '.' is transparent and every other letter
// stands for a palette shade (see colour()). Drawn pixel by pixel with fillRect, so they work
// at every UI scale like the game's own sprites. Lines are kept two pixels wide where they
// matter, so they do not vanish when the UI is scaled by an uneven factor.
namespace OpenLoco::Ui::PixelIcons
{
    PaletteIndex_t colour(char c);

    // greyed: drawn in two greys only, for menu entries that are disabled.
    void draw(Gfx::DrawingContext& drawingCtx, std::span<const char* const> rows, int32_t left, int32_t top, bool greyed = false);

    // The entries of the network menu behind the map button (Ui/Windows/TimePanel.cpp).
    enum class NetworkIcon : uint8_t
    {
        chatHistory,
        playerBalance,
        jumpToPartner,
        jumpToPing,
        desyncReport,
        resync,
        upnp,
    };

    void draw(Gfx::DrawingContext& drawingCtx, NetworkIcon icon, int32_t left, int32_t top, bool greyed = false);
}
