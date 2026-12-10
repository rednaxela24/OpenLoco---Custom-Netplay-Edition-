#include "Lights.h"
#include "Colour.h"
#include "DayNight.h"
#include "DrawingContext.h"
#include "Gfx.h"
#include "Map/Tile.h"
#include "RenderTarget.h"
#include "SoftwareDrawingEngine.h"
#include "Logging.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <vector>

namespace OpenLoco::Lights
{
    struct Light
    {
        Ui::viewport_pos pos;
        Kind kind;
        uint8_t owner;
    };

    static bool _capturing = false;
    static std::vector<Light> _lights;
    // v4.13: was 4096 - too few for a big town at night (see addAtViewport).
    static constexpr size_t kMaxLights = 16384;
    static size_t _lightsDropped = 0;
    static uint32_t _lastCapLogTime = 0;
    // Viewport::paint draws the world in several threads at once (chunks of the render target),
    // and each of them reports its lights - the first version crashed in vector::push_back.
    static std::mutex _lightsMutex;
    // Per pixel of the main window's render target: how much the night is lifted there
    // (0..DayNight::kLightLevels). Kept between frames so it is not reallocated every frame.
    static std::vector<uint8_t> _lightMap;

    // v4.7: what lies on each screen pixel, ground or object (Lights.h, kTagGround/kTagObject).
    // Same layout as the screen buffer, so a render target into the screen maps 1:1.
    static std::vector<uint8_t> _tags;
    static const uint8_t* _screenBits = nullptr;
    static size_t _screenSize = 0;
    static bool _tagging = false;

    bool lightsOn(uint8_t darknessStep)
    {
        // Lights come on at dusk; before that the pools would only blur the picture.
        return darknessStep >= 3;
    }

    void beginCapture()
    {
        // Lights the last frame had no room for: once a minute in the log, so a too small limit
        // shows up instead of lamps quietly missing.
        if (_lightsDropped > 0)
        {
            const auto now = Platform::getTime();
            if (now - _lastCapLogTime > 60000)
            {
                _lastCapLogTime = now;
                Diagnostics::Logging::warn("LIGHTS-CAP: {} light(s) dropped in one frame, limit {}", _lightsDropped, kMaxLights);
            }
            _lightsDropped = 0;
        }
        _lights.clear();
        const auto& screen = Gfx::getDrawingEngine().getScreenRT();
        _screenBits = screen.bits;
        _screenSize = screen.bits != nullptr ? static_cast<size_t>(screen.width + screen.pitch) * screen.height : 0;
        if (_tags.size() != _screenSize)
        {
            _tags.assign(_screenSize, 0);
        }
        // The silhouettes cost a second pass over every sprite; only worth it with lights on.
        _tagging = lightsOn(DayNight::currentStep());
        _capturing = true;
    }

    // Offset of a render target's first pixel in the screen buffer, if it lies inside.
    static std::optional<size_t> screenOffset(const Gfx::RenderTarget& rt)
    {
        if (_screenBits == nullptr || rt.bits == nullptr || rt.bits < _screenBits || rt.bits >= _screenBits + _screenSize)
        {
            return std::nullopt;
        }
        return static_cast<size_t>(rt.bits - _screenBits);
    }

    bool tagTarget(const Gfx::RenderTarget& column, Gfx::RenderTarget& out)
    {
        if (!_capturing || !_tagging || _tags.empty())
        {
            return false;
        }
        const auto offset = screenOffset(column);
        if (!offset)
        {
            return false;
        }
        // The last row must fit as well (pitch is "stride - width" of the zoomed picture).
        const size_t stride = static_cast<size_t>((column.width >> column.zoomLevel) + column.pitch);
        const size_t rows = static_cast<size_t>(column.height >> column.zoomLevel);
        if (rows > 0 && *offset + (rows - 1) * stride + (column.width >> column.zoomLevel) > _screenSize)
        {
            return false;
        }
        out = column;
        out.bits = _tags.data() + *offset;
        return true;
    }

    bool isVehicleLight(Kind kind)
    {
        switch (kind)
        {
            case Kind::headlight:
            case Kind::headBulb:
            case Kind::headBulbLarge:
            case Kind::headBeam:
            case Kind::headBeamFar:
            case Kind::headBeamNear:
            case Kind::tailLight:
                return true;
            default:
                return false;
        }
    }

    bool isObjectType(Ui::ViewportInteraction::InteractionItem type)
    {
        using Ui::ViewportInteraction::InteractionItem;
        switch (type)
        {
            case InteractionItem::entity:
            case InteractionItem::building:
            case InteractionItem::industry:
            case InteractionItem::industryTree:
            case InteractionItem::headquarterBuilding:
            case InteractionItem::tree:
            case InteractionItem::wall:
            // v4.10: bridge girders stand in front of the track - a headlight lit them as if they
            // were ground (white blob on the truss). The deck itself is drawn as track/road.
            case InteractionItem::bridge:
                return true;
            default:
                return false;
        }
    }

    static uint8_t ownerFromHash(uint32_t hash)
    {
        return static_cast<uint8_t>(kTagObject + (hash >> 8) % 253);
    }

    uint8_t ownerOfTile(const World::Pos2& tile)
    {
        return ownerFromHash(static_cast<uint32_t>(tile.x / 32) * 2654435761u ^ static_cast<uint32_t>(tile.y / 32) * 40503u);
    }

    uint8_t ownerOfEntity(uint16_t entityId)
    {
        return ownerFromHash((static_cast<uint32_t>(entityId) + 0x9E37u) * 2654435761u);
    }

    void endCapture()
    {
        _capturing = false;
    }

    bool isCapturing()
    {
        return _capturing;
    }

    void addAtViewport(const Ui::viewport_pos& pos, Kind kind, uint8_t owner)
    {
        if (!_capturing)
        {
            return;
        }
        // Diagnostics: OPENLOCO_LIGHT_KINDS=<bit mask of Kind> shows only those kinds.
        static const uint32_t kindMask = []() -> uint32_t {
            const char* value = std::getenv("OPENLOCO_LIGHT_KINDS");
            return value != nullptr && value[0] != 0 ? static_cast<uint32_t>(std::strtoul(value, nullptr, 0)) : 0xFFFFFFFFu;
        }();
        if ((kindMask & (1u << static_cast<uint32_t>(kind))) == 0)
        {
            return;
        }
        std::lock_guard lock(_lightsMutex);
        // v4.13: 4096 was too few. A big town at night (house windows, lamps, airfields) filled
        // it before the vehicles were drawn, and their lamps were dropped without a trace.
        if (_lights.size() < kMaxLights)
        {
            _lights.push_back(Light{ pos, kind, owner });
        }
        else
        {
            _lightsDropped++;
        }
    }

    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind, uint8_t owner)
    {
        if (_capturing)
        {
            addAtViewport(World::gameToScreen(pos, rotation), kind, owner);
        }
    }

    enum class Bulb : uint8_t
    {
        none,
        warm,   // incandescent / sodium lamp
        white,  // headlight, airfield
        red,
        green,
    };

    // v4.7: the v4.2-v4.6 lights painted a brightened disc with a white centre on top of the
    // darkened picture - the players said they looked like UFOs, and they were right: a lamp
    // does not make the ground brighter than daylight, it gives back some of its colour, warm
    // tinted, fading softly outwards. So a light is now a pool where the night darkening is
    // partly lifted (DayNight::apply with a light map), plus at most a pixel or two for the
    // lamp itself.
    struct Shape
    {
        uint8_t lights; // which pixels it reaches: kTagGround (lamps light the street, not the
                        // house or tram in front of them) or kTagObject (a window lights its own
                        // facade, not the road)
        int radius;    // pool radius at zoom 0, in pixels
        int ySquash;   // percent: pools lie flat on the ground, so they are wider than high
        int dropY;     // the pool lies this far below the reported point (lamp head -> ground)
        int strength;  // peak lift in the centre, 0..DayNight::kLightLevels
        Bulb bulb;     // the light source itself
        int bulbWidth; // pixels; at zoom 0, one pixel less when zoomed out
    };

    static Shape shapeOf(Kind kind)
    {
        switch (kind)
        {
            case Kind::lamp: return { kTagGround, 15, 55, 8, 6, Bulb::warm, 1 };
            case Kind::platform: return { kTagGround, 17, 50, 4, 5, Bulb::none, 0 };
            case Kind::airfield: return { kTagGround, 6, 60, 0, 3, Bulb::white, 1 };
            case Kind::dock: return { kTagGround, 14, 55, 4, 5, Bulb::warm, 1 };
            case Kind::building: return { kTagObject, 16, 90, 4, 4, Bulb::none, 0 };
            case Kind::headlight: return { kTagGround, 12, 55, 2, 5, Bulb::white, 2 };
            case Kind::vehicleWindow: return { kTagObject, 6, 60, 0, 4, Bulb::none, 0 };
            case Kind::signalRed: return { kTagGround, 3, 80, 0, 2, Bulb::red, 1 };
            case Kind::signalGreen: return { kTagGround, 3, 80, 0, 2, Bulb::green, 1 };
            case Kind::crossingRed: return { kTagGround, 4, 80, 0, 2, Bulb::red, 1 };
            case Kind::houseWindow: return { kTagObject, 8, 110, 0, 3, Bulb::none, 0 }; // upright: a lit facade
            // v4.13: smaller and dimmer than the old headlight (radius 12, strength 5) - with many
            // vehicles on screen the old pools merged into one bright carpet.
            // Beta 4 (prototype): the lamps light a little of their own car as well (glow on
            // the nose around the lamp, see buildLightMap), the beam is two pools that fade out.
            case Kind::headBulb: return { kTagGround, 5, 80, 0, 3, Bulb::white, 2 };
            case Kind::headBulbLarge: return { kTagGround, 6, 80, 0, 3, Bulb::white, 3 };
            // Road vehicles: small, a wider pool lit the verge beside the road as green blobs.
            case Kind::headBeam: return { kTagGround, 8, 55, 0, 3, Bulb::none, 0 };
            case Kind::headBeamNear: return { kTagGround, 10, 55, 0, 6, Bulb::none, 0 };
            case Kind::headBeamFar: return { kTagGround, 14, 50, 0, 4, Bulb::none, 0 };
            case Kind::tailLight: return { kTagGround, 4, 80, 0, 2, Bulb::red, 2 };
        }
        return { kTagGround, 8, 60, 0, 3, Bulb::none, 0 };
    }

    const uint8_t* buildLightMap(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, uint8_t darknessStep)
    {
        if (!_tagging || !lightsOn(darknessStep) || _lights.empty() || rt.bits == nullptr || rt.zoomLevel != 0 || rt.width <= 0 || rt.height <= 0)
        {
            return nullptr;
        }
        const auto tagOffset = screenOffset(rt);
        if (!tagOffset)
        {
            return nullptr;
        }
        const size_t stride = static_cast<size_t>(rt.width + rt.pitch);
        const size_t size = static_cast<size_t>(rt.width) * rt.height;
        if (_lightMap.size() < size)
        {
            _lightMap.resize(size);
        }
        std::fill_n(_lightMap.begin(), size, uint8_t{ 0 });

        bool any = false;
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            const auto screen = viewport.viewportToScreen(light.pos);
            const int radius = std::max(2, shape.radius >> viewport.zoom);
            const int radiusY = std::max(1, radius * shape.ySquash / 100);
            const int cx = screen.x - rt.x;
            const int cy = screen.y - rt.y + (shape.dropY >> viewport.zoom);
            const int x0 = std::max(0, cx - radius);
            const int x1 = std::min<int>(rt.width - 1, cx + radius);
            const int y0 = std::max(0, cy - radiusY);
            const int y1 = std::min<int>(rt.height - 1, cy + radiusY);
            if (x0 > x1 || y0 > y1)
            {
                continue;
            }
            any = true;
            for (int y = y0; y <= y1; y++)
            {
                const float ny = static_cast<float>(y - cy) / radiusY;
                auto* row = &_lightMap[static_cast<size_t>(y) * rt.width];
                const auto* tagRow = _tags.data() + *tagOffset + static_cast<size_t>(y) * stride;
                for (int x = x0; x <= x1; x++)
                {
                    // Beta 4 (prototype): a lamp on a vehicle (owner set) also lights the car it
                    // sits on - the glow on the nose around the lamp. The beam has owner 0.
                    const bool reaches = shape.lights == kTagGround
                        ? tagRow[x] == kTagGround || (tagRow[x] == kTagStation && !isVehicleLight(light.kind))
                            || (light.owner != 0 && isVehicleLight(light.kind) && tagRow[x] == light.owner)
                        : tagRow[x] >= kTagObject && (light.owner == 0 || tagRow[x] == light.owner);
                    if (!reaches)
                    {
                        continue;
                    }
                    const float nx = static_cast<float>(x - cx) / radius;
                    const float d = nx * nx + ny * ny;
                    if (d >= 1.0f)
                    {
                        continue;
                    }
                    // Soft bell: (1-d)^2 has no visible edge, unlike the old rings.
                    const float falloff = (1.0f - d) * (1.0f - d);
                    const int add = static_cast<int>(falloff * shape.strength + 0.5f);
                    if (add > 0)
                    {
                        // Overlapping lamps add up, as real light does - up to daylight colours.
                        row[x] = static_cast<uint8_t>(std::min<int>(DayNight::kLightLevels, row[x] + add));
                    }
                }
            }
        }
        return any ? _lightMap.data() : nullptr;
    }

    static uint8_t bulbColour(Bulb bulb)
    {
        switch (bulb)
        {
            case Bulb::warm: return Colours::getShade(Colour::yellow, 8);
            case Bulb::white: return Colours::getShade(Colour::white, 9);
            case Bulb::red: return Colours::getShade(Colour::red, 6);
            case Bulb::green: return Colours::getShade(Colour::green, 8);
            case Bulb::none: break;
        }
        return 0;
    }

    void drawSources(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep)
    {
        const auto& rt = drawingCtx.currentRenderTarget();
        if (!lightsOn(darknessStep) || rt.bits == nullptr || rt.zoomLevel != 0 || viewport.zoom > 1)
        {
            _lights.clear();
            return;
        }
        const int stride = rt.width + rt.pitch;
        const auto tagOffset = screenOffset(rt);
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            if (shape.bulb == Bulb::none)
            {
                continue;
            }
            // v4.13: square lamps (2x2 at zoom 0 for vehicle lamps) - a single pixel per lamp was
            // lost in the night picture, the players saw one headlight or none.
            const int width = std::max(1, shape.bulbWidth - viewport.zoom);
            const int height = width;
            const auto screen = viewport.viewportToScreen(light.pos);
            const auto colour = bulbColour(shape.bulb);
            for (int row = 0; row < height; row++)
            {
                const int y = screen.y - rt.y - height / 2 + row;
                if (y < 0 || y >= rt.height)
                {
                    continue;
                }
                // A lamp behind a house is hidden by it: its bulb only shows where ground was
                // drawn last (the lamp post counts as road), or on its own vehicle.
                const uint8_t* tagRow = tagOffset ? _tags.data() + *tagOffset + static_cast<size_t>(y) * (rt.width + rt.pitch) : nullptr;
                for (int i = 0; i < width; i++)
                {
                    const int x = screen.x - rt.x - width / 2 + i;
                    if (x < 0 || x >= rt.width)
                    {
                        continue;
                    }
                    if (tagRow != nullptr && shape.lights == kTagGround && tagRow[x] != kTagGround
                        && !(tagRow[x] == kTagStation && !isVehicleLight(light.kind))
                        && !(light.owner != 0 && tagRow[x] == light.owner))
                    {
                        // v4.10: hidden by what is in front - also the headlight, which until
                        // then shone through bridge girders and the cars of other trains.
                        continue;
                    }
                    rt.bits[y * stride + x] = colour;
                }
            }
        }
        _lights.clear();
    }
}
