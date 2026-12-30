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
// world it reports light sources here (street lamps, platforms, runways, docks, the
// headquarters). From that a light map is built: around each light the night darkening is
// partly lifted, warm tinted, fading softly (v4.7; before that a bright disc was drawn on top,
// "looks like UFOs"). Then the lamps themselves get a pixel or two.
// Houses stand in the way of the light (28.12.2026, buildLightMap).
// Purely visual, no game state.
namespace OpenLoco::Lights
{
    enum class Kind : uint8_t
    {
        lamp,      // street lamp: a small warm pool on the road below it
        platform,  // station platform / stop: wider warm glow
        runwayEdge,  // airport: the small lamps along both sides of the runway
        runwayStart, // green row where aircraft touch down
        runwayEnd,   // red row at the far end
        dock,      // dock: warm glow by the water
        signalRed,     // signal heads (v4.4)
        signalGreen,
        crossingRed,   // level crossing closing or closed (v4.4)
        // v4.13: vehicles get a lamp per side instead of one blob in the middle (players:
        // "a truck has one cone instead of two like every car", "modern trains have two
        // lights and two tail lights") and a beam that lies AHEAD of the vehicle.
        headBulb,  // the lamp itself: a white point with a tiny glow
        headBulbLarge, // one big lamp (early American engines)
        headBeam,  // the cone of light it throws on the road or track ahead, no bulb (Detail: direction, length)
        tailLight, // red rear lamp of the last car
        // Aircraft: position lamps on the wing tips and the tail, the red flashing beacon on the
        // fuselage and the white strobes. Who flashes when: PaintVehicle.cpp addAircraftLamps.
        navRed,   // left wing tip
        navGreen, // right wing tip
        navWhite, // tail
        beacon,
        strobe,
        fire, // a flame over a factory: warm, unsteady light on the works around it
        steamGlow, // the fire of a steam engine on its own fresh steam, on nothing else
    };

    // Only the main window's world drawing is recorded, not the small views in other windows.
    void beginCapture();

    // v4.7, occlusion: while the world is drawn, every sprite is drawn a second time into a
    // tag buffer, as a silhouette in one value that says what lies there. A street lamp then only
    // lights ground, so the house or tram in front of it stays dark (the players: "the light goes
    // through the houses"), and a lit window only its own house, not the tower block in front of it.
    //
    // 28.12.2026: every kind of thing has a range of its own. Until then houses, trees and vehicles
    // shared the values 3..239 by hash, so now and then a house had the number of a train and was lit
    // by its lamps; and ground was one value whatever its height, so a train under a viaduct lit the
    // track on top of it.
    //   1..24    ground (surface, road, track), by height in steps of 16
    //   25       stations: lit by lamps like ground, but they cover vehicle and street lamps
    //            (v4.13: a train in a station hall shone on top of its roof)
    //   26..119  houses, industries, headquarters: walls for the light, one value per tile
    //            (26..45 industries: these are lit by their own flames)
    //   120      trees, fences, bridge girders: neither lit nor in the way
    //   121..222 vehicles, one value per train
    //   223      water: mirrors the lights on its shore
    //   232..235 lit windows of vehicles, 236..238 flames, 240..255 lit windows of houses (LitWindows.h)
    constexpr uint8_t kGroundFirst = 1;
    constexpr uint8_t kGroundLevels = 24;
    constexpr uint8_t kTagStation = 25;
    constexpr uint8_t kHouseFirst = 26;
    constexpr uint8_t kIndustryLast = 45;
    constexpr uint8_t kHouseLast = 119;
    constexpr uint8_t kTagOther = 120;
    constexpr uint8_t kVehicleFirst = 121;
    constexpr uint8_t kVehicleLast = 198;
    // Wet roads, one per height like the ground they are otherwise. Dry ones are ground.
    constexpr uint8_t kRoadFirst = kVehicleLast + 1;
    constexpr uint8_t kTagWater = 223;
    constexpr int16_t kAnyHeight = -32768;
    uint8_t tagOfGround(int32_t height);
    // Lamps of vehicles (head, beam, tail) - they do not light or show through a station.
    bool isVehicleLight(Kind kind);
    // Lamps of an aircraft: high above the ground, so their glow falls on the aircraft only.
    bool isAircraftLight(Kind kind);
    // For a column render target of the main viewport: the same target in the tag buffer.
    bool tagTarget(const Gfx::RenderTarget& column, Gfx::RenderTarget& out);
    // The value of something that is not a vehicle or other entity; tile, height: where it stands.
    uint8_t tagOf(Ui::ViewportInteraction::InteractionItem type, const World::Pos2& tile, int32_t height);
    uint8_t ownerOfEntity(uint16_t entityId);
    void endCapture();
    bool isCapturing();

    // What only some lights have.
    struct Detail
    {
        int16_t groundZ = kAnyHeight; // height of the ground it lights; other levels stay dark
        uint8_t half = 0;             // the lamp sits half a unit further: 1 right, 2 down (sharp world)
        uint8_t size = 0;             // diameter of the lamp in pixels of the sharp world, 0 = usual for its kind
        // headBeam: direction on the ground after the view rotation and climb per unit, times 100
        int8_t dirX = 0;
        int8_t dirY = 0;
        int8_t climb = 0;
        uint8_t reach = 0; // length in world units
    };

    // From the paint code: a light at a viewport position (Ui::viewport_pos of a sprite)...
    // owner: for lights of a vehicle (lamps, windows), its tag (ownerOfEntity).
    // glow: size of the lit pool in percent; a helicopter would vanish in the glow of a jumbo.
    // drop: how far below the lamp the ground is, in pixels at zoom 0; 0 = the usual for its kind.
    void addAtViewport(const Ui::viewport_pos& pos, Kind kind, uint8_t owner = 0, uint8_t glow = 100, uint8_t drop = 0, const Detail& detail = {});
    // The tag of all white steam in the picture: it shines a little in the dark by itself.
    uint8_t tagOfSteam();
    // ...or at a world position, for code that has no sprite position at hand.
    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind, uint8_t owner = 0, const Detail& detail = {});

    // After the world is drawn, before DayNight::apply: one value per render target pixel
    // (0..DayNight::kLightLevels * kLightTints), or nullptr when nothing is lit.
    const uint8_t* buildLightMap(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, uint8_t darknessStep);

    // After DayNight::apply: the light sources themselves (bulb, headlight, signal), then the
    // recorded lights are forgotten.
    void drawSources(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep);

    // Game ticks for flashing and changing lights: a paused game stands still, and at the fast
    // speeds they run slower, otherwise every beacon would flicker. Read once per frame.
    uint32_t displayTicks();

    // Whether lights are on at this darkness step (from dusk on).
    bool lightsOn(uint8_t darknessStep);
}
