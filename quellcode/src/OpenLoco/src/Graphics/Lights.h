#pragma once

#include "Viewport.hpp"
#include <OpenLoco/Engine/World.hpp>
#include <cstdint>

namespace OpenLoco::Gfx
{
    class DrawingContext;
}

// Multiplayer edition: lights at night (v4.2 on, see Graphics/DayNight.h).
//
// The paint code knows exactly what is visible and where: while the main window draws the
// world it reports light sources here (street lamps, platforms, airfields, docks, the
// headquarters). After the night darkening the main window draws a glow round each of them.
// Lights are drawn on top of everything, a house in front does not hide a lamp behind it;
// at this size that is not noticeable. Purely visual, no game state.
namespace OpenLoco::Lights
{
    enum class Kind : uint8_t
    {
        lamp,      // street lamp: small warm glow
        platform,  // station platform / stop: wider warm glow
        airfield,  // airport: small white points
        dock,      // dock: warm glow by the water
        building,  // lit windows of a building (headquarters)
        headlight, // front of a train or road vehicle (v4.3)
        vehicleWindow, // passenger and mail cars (v4.3)
        signalRed,     // signal heads (v4.4)
        signalGreen,
        crossingRed,   // level crossing closing or closed (v4.4)
        houseWindow,   // lit windows of town buildings (v4.5)
    };

    // Only the main window's world drawing is recorded, not the small views in other windows.
    void beginCapture();
    void endCapture();
    bool isCapturing();

    // From the paint code: a light at a viewport position (Ui::viewport_pos of a sprite)...
    void addAtViewport(const Ui::viewport_pos& pos, Kind kind);
    // ...or at a world position, for code that has no sprite position at hand.
    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind);

    // Draws the recorded lights (when it is dark enough) and forgets them.
    void draw(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep);
}
