#pragma once

#include "Ui/ViewportInteraction.h"
#include "Viewport.hpp"
#include <OpenLoco/Engine/World.hpp>
#include <cstdint>

namespace OpenLoco::Gfx
{
    class DrawingContext;
    struct RenderTarget;
}

// Multiplayer edition: lights at night (v4.2 on, see Graphics/DayNight.h).
//
// The paint code knows exactly what is visible and where: while the main window draws the
// world it reports light sources here (street lamps, platforms, airfields, docks, the
// headquarters). From that a light map is built: around each light the night darkening is
// partly lifted, warm tinted, fading softly (v4.7; before that a bright disc was drawn on top,
// "looks like UFOs"). Then the lamps themselves get a pixel or two.
// Lights are not hidden by a house in front of them; at this size that is not noticeable.
// Purely visual, no game state.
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
        // v4.13: vehicles get a lamp per side instead of one blob in the middle (players:
        // "a truck has one cone instead of two like every car", "modern trains have two
        // lights and two tail lights") and a smaller beam that lies AHEAD of the vehicle.
        headBulb,  // the lamp itself: a white point with a tiny glow
        headBulbLarge, // one big lamp (early American engines)
        headBeam,  // the light it throws on the road or track ahead, no bulb
        tailLight, // red rear lamp of the last car
        // v4.13 beta 4 (prototype): the far end of the beam - wider and fainter, so the light on
        // the track ahead fades out like a cone instead of ending in one round pool.
        headBeamFar,
        headBeamNear, // the near end of a train's beam (road vehicles keep the small headBeam)
    };

    // Only the main window's world drawing is recorded, not the small views in other windows.
    void beginCapture();

    // v4.7, occlusion: while the world is drawn, every sprite is drawn a second time into a
    // tag buffer, as a silhouette in one value - ground (surface, road, track), station or the
    // object it belongs to (a building tile, a tree, a vehicle; 2..255 from its position or
    // entity id). A street lamp then only lights ground pixels, so the house or tram in front of
    // it stays dark (the players: "the light goes through the houses"), and a lit window only
    // its own house, not the tower block in front of it.
    constexpr uint8_t kTagGround = 1;
    // v4.13 beta 2: stations (halls, roofs, platforms) were ground, so the lamps and beam of a
    // train inside a station hall shone on top of its roof. A station is still lit by street,
    // platform and airfield lights like ground, but it covers vehicle lamps.
    constexpr uint8_t kTagStation = 2;
    constexpr uint8_t kTagObject = 3; // shapes: "lights its owner"; tags: 3..255 = owners
    // Lamps of vehicles (head, beam, tail) - they do not light or show through a station.
    bool isVehicleLight(Kind kind);
    // For a column render target of the main viewport: the same target in the tag buffer.
    bool tagTarget(const Gfx::RenderTarget& column, Gfx::RenderTarget& out);
    bool isObjectType(Ui::ViewportInteraction::InteractionItem type);
    uint8_t ownerOfTile(const World::Pos2& tile);
    uint8_t ownerOfEntity(uint16_t entityId);
    void endCapture();
    bool isCapturing();

    // From the paint code: a light at a viewport position (Ui::viewport_pos of a sprite)...
    // owner: for lights of an object (windows), its tag (ownerOfTile/ownerOfEntity).
    void addAtViewport(const Ui::viewport_pos& pos, Kind kind, uint8_t owner = 0);
    // ...or at a world position, for code that has no sprite position at hand.
    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind, uint8_t owner = 0);

    // After the world is drawn, before DayNight::apply: one value per render target pixel
    // (0..DayNight::kLightLevels), or nullptr when nothing is lit.
    const uint8_t* buildLightMap(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, uint8_t darknessStep);

    // After DayNight::apply: the light sources themselves (bulb, headlight, signal), then the
    // recorded lights are forgotten.
    void drawSources(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep);

    // Whether lights are on at this darkness step (from dusk on).
    bool lightsOn(uint8_t darknessStep);
}
