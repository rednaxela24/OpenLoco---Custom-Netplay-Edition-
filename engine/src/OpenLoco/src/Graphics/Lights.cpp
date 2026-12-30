#include "Lights.h"
#include "Graphics/Weather.h"
#include "Colour.h"
#include "DayNight.h"
#include "DrawingContext.h"
#include "Gfx.h"
#include "LitWindows.h"
#include "Map/Tile.h"
#include "RenderTarget.h"
#include "Scenario/ScenarioManager.h"
#include "SceneManager.h"
#include "SoftwareDrawingEngine.h"
#include "Logging.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

namespace OpenLoco::Lights
{
    struct Light
    {
        Ui::viewport_pos pos;
        Kind kind;
        uint8_t owner;
        uint8_t glow;
        uint8_t drop;
        Detail detail;
        uint32_t seen; // when it was last reported, ms
    };

    static bool _capturing = false;
    static std::vector<Light> _lights;
    // 28.12.2026: all lights on the screen, whichever part of it was painted when they were reported.
    // The view is not painted in one piece but in upright strips and around open windows, and
    // each piece only hears of the lights that stand in it - so every pool and beam ended in a
    // straight line where the next strip began. See gatherLights.
    static std::vector<Light> _known;
    // v4.13: was 4096 - too few for a big town at night (see addAtViewport).
    static constexpr size_t kMaxLights = 16384;
    static size_t _lightsDropped = 0;
    static uint32_t _lastCapLogTime = 0;
    // Viewport::paint draws the world in several threads at once (chunks of the render target),
    // and each of them reports its lights - the first version crashed in vector::push_back.
    static std::mutex _lightsMutex;
    // Per pixel of the main window's render target: how much the night is lifted there
    // (see DayNight::kLightTints). Kept between frames so it is not reallocated every frame.
    static std::vector<uint8_t> _lightMap;

    // v4.7: what lies on each screen pixel (Lights.h, kGroundFirst and following).
    // Same layout as the screen buffer, so a render target into the screen maps 1:1.
    static std::vector<uint8_t> _tags;
    static const uint8_t* _screenBits = nullptr;
    static size_t _screenSize = 0;
    static size_t _screenStride = 0;
    static bool _tagging = false;

    static uint32_t _displayTicks = 0;

    uint32_t displayTicks()
    {
        return _displayTicks;
    }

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
        // v5.0: with the sharp world the main view is drawn into the 2x buffer instead.
        auto& engine = Gfx::getDrawingEngine();
        const auto& screen = engine.isHdActive() ? engine.getHdRT() : engine.getScreenRT();
        _screenBits = screen.bits;
        _screenStride = static_cast<size_t>(screen.width + screen.pitch);
        _screenSize = screen.bits != nullptr ? _screenStride * screen.height : 0;
        if (_tags.size() != _screenSize)
        {
            _tags.assign(_screenSize, 0);
        }
        // The silhouettes cost a second pass over every sprite; only worth it with lights on.
        const auto step = DayNight::currentStep();
        _tagging = lightsOn(step);
        if (!_tagging)
        {
            _known.clear();
        }
        _displayTicks = ScenarioManager::getScenarioTicks();
        switch (SceneManager::getGameSpeed())
        {
            case GameSpeed::FastForward: _displayTicks /= 3; break;
            case GameSpeed::ExtraFastForward: _displayTicks /= 9; break;
            default: break;
        }
        LitWindows::beginFrame(step, _displayTicks);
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
        const size_t stride = static_cast<size_t>(column.pixelWidth() + column.pitch);
        const size_t rows = static_cast<size_t>(column.pixelHeight());
        if (rows > 0 && *offset + (rows - 1) * stride + column.pixelWidth() > _screenSize)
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
            case Kind::headBulb:
            case Kind::headBulbLarge:
            case Kind::headBeam:
            case Kind::tailLight:
                return true;
            default:
                return isAircraftLight(kind);
        }
    }

    bool isAircraftLight(Kind kind)
    {
        switch (kind)
        {
            case Kind::navRed:
            case Kind::navGreen:
            case Kind::navWhite:
            case Kind::beacon:
            case Kind::strobe:
                return true;
            default:
                return false;
        }
    }

    static_assert(kRoadFirst + kGroundLevels == kTagWater);
    static bool isWetRoad(uint8_t tag)
    {
        return tag >= kRoadFirst && tag < kRoadFirst + kGroundLevels;
    }

    static bool isGround(uint8_t tag)
    {
        return (tag >= kGroundFirst && tag < kGroundFirst + kGroundLevels) || isWetRoad(tag);
    }

    // A house, or one of its lit windows.
    static bool isHouse(uint8_t tag)
    {
        return (tag >= kHouseFirst && tag <= kHouseLast) || tag >= LitWindows::kFirstHouseTag;
    }

    uint8_t tagOfGround(int32_t height)
    {
        return static_cast<uint8_t>(kGroundFirst + (static_cast<uint32_t>(std::max(0, height)) / 16) % kGroundLevels);
    }

    uint8_t tagOf(Ui::ViewportInteraction::InteractionItem type, const World::Pos2& tile, int32_t height)
    {
        using Ui::ViewportInteraction::InteractionItem;
        switch (type)
        {
            case InteractionItem::building:
            case InteractionItem::industry:
            case InteractionItem::headquarterBuilding:
            {
                const auto hash = static_cast<uint32_t>(tile.x / 32) * 2654435761u ^ static_cast<uint32_t>(tile.y / 32) * 40503u;
                if (type == InteractionItem::industry)
                {
                    return static_cast<uint8_t>(kHouseFirst + (hash >> 8) % (kIndustryLast - kHouseFirst + 1));
                }
                return static_cast<uint8_t>(kIndustryLast + 1 + (hash >> 8) % (kHouseLast - kIndustryLast));
            }
            case InteractionItem::trainStation:
            case InteractionItem::roadStation:
            case InteractionItem::airport:
            case InteractionItem::dock:
                return kTagStation;
            case InteractionItem::water:
                return kTagWater;
            case InteractionItem::entity:
            case InteractionItem::industryTree:
            case InteractionItem::tree:
            case InteractionItem::wall:
            // v4.10: bridge girders stand in front of the track - a headlight lit them as if they
            // were ground (white blob on the truss). The deck itself is drawn as track/road.
            case InteractionItem::bridge:
                return kTagOther;
            case InteractionItem::road:
                return static_cast<uint8_t>(tagOfGround(height) + (Weather::wetRoads() > 0 ? kRoadFirst - kGroundFirst : 0));
            default:
                return tagOfGround(height);
        }
    }

    uint8_t ownerOfEntity(uint16_t entityId)
    {
        const auto hash = (static_cast<uint32_t>(entityId) + 0x9E37u) * 2654435761u;
        return static_cast<uint8_t>(kVehicleFirst + (hash >> 8) % (kVehicleLast - kVehicleFirst + 1));
    }

    // Until a picture without any steam.
    static std::atomic<bool> _steamSeen{ false };

    uint8_t tagOfSteam()
    {
        _steamSeen = true;
        return ownerOfEntity(0xFFF0);
    }

    void endCapture()
    {
        _capturing = false;
    }

    bool isCapturing()
    {
        return _capturing;
    }

    void addAtViewport(const Ui::viewport_pos& pos, Kind kind, uint8_t owner, uint8_t glow, uint8_t drop, const Detail& detail)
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
        // v4.13: 4096 was too few. A big town at night (house windows, lamps, runways) filled
        // it before the vehicles were drawn, and their lamps were dropped without a trace.
        if (_lights.size() < kMaxLights)
        {
            _lights.push_back(Light{ pos, kind, owner, glow, drop, detail, 0 });
        }
        else
        {
            _lightsDropped++;
        }
    }

    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind, uint8_t owner, const Detail& detail)
    {
        if (_capturing)
        {
            addAtViewport(World::gameToScreen(pos, rotation), kind, owner, 100, 0, detail);
        }
    }

    enum class Bulb : uint8_t
    {
        none,
        warm,   // incandescent / sodium lamp
        white,  // headlight, runway
        red,
        green,
        navRed, // brighter and purer than the signal lamps: seen against the sky-lit wing
        navGreen,
    };

    // v4.7: the v4.2-v4.6 lights painted a brightened disc with a white centre on top of the
    // darkened picture - the players said they looked like UFOs, and they were right: a lamp
    // does not make the ground brighter than daylight, it gives back some of its colour, warm
    // tinted, fading softly outwards. So a light is now a pool where the night darkening is
    // partly lifted (DayNight::apply with a light map), plus at most a pixel or two for the
    // lamp itself.
    enum class Reach : uint8_t
    {
        ground,  // the ground at its own height, and stations; not the house or tram in front of it
        station, // ... for the lamps of a platform, whatever height the roof is at
        vehicle, // only the vehicle it belongs to
        works,   // factories, and a little of it on the ground: from above, nothing is in the way
    };

    struct Shape
    {
        Reach reach;
        int radius;    // pool radius at zoom 0, in pixels
        int ySquash;   // percent: pools lie flat on the ground, so they are wider than high
        int dropY;     // the pool lies this far below the reported point (lamp head -> ground)
        int strength;  // peak lift in the centre, in eighths
        Bulb bulb;     // the light source itself
        int bulbWidth; // pixels; at zoom 0, one pixel less when zoomed out
        int ring = 0; // a darker ring around the lamp, without corners; in half pixels
        uint8_t tint = 0; // colour of the pool (DayNight::kLightTints)
    };

    // Tints of the light map, see DayNight::kLightTints; 0 is warm lamp light.
    constexpr uint8_t kRedLight = 1;
    constexpr uint8_t kGreenLight = 2;
    constexpr uint8_t kWhiteLight = 3;
    constexpr uint8_t kBeamLight = 4;
    constexpr uint8_t kFireLight = 5;

    static Shape shapeOf(Kind kind)
    {
        switch (kind)
        {
            // Was radius 26: next to each other the lamps of a street made one orange carpet.
            case Kind::lamp: return { Reach::ground, 9, 50, 20, 6, Bulb::warm, 1 };
            // 28.12.2026: was radius 17, a tile is 32 wide - under a glass roof every tile had a
            // bright cross of its own. Wide enough now to run into one even light.
            case Kind::platform: return { Reach::station, 40, 50, 4, 3, Bulb::none, 0 };
            case Kind::runwayEdge: return { Reach::station, 3, 60, 0, 4, Bulb::white, 1, 0, kWhiteLight };
            case Kind::runwayStart: return { Reach::station, 3, 60, 0, 4, Bulb::green, 1, 0, kGreenLight };
            case Kind::runwayEnd: return { Reach::station, 3, 60, 0, 4, Bulb::red, 1, 0, kRedLight };
            case Kind::dock: return { Reach::station, 14, 55, 4, 5, Bulb::warm, 1 };
            case Kind::signalRed: return { Reach::ground, 5, 80, 0, 4, Bulb::red, 1, 0, kRedLight };
            case Kind::signalGreen: return { Reach::ground, 5, 80, 0, 4, Bulb::green, 1, 0, kGreenLight };
            case Kind::crossingRed: return { Reach::ground, 6, 80, 0, 5, Bulb::red, 1, 0, kRedLight };
            // Lamps of a vehicle: a small glow on the paint around them, nothing on the ground
            // behind (28.12.2026: that was a pale blob beside the vehicle). The ground gets the beam.
            case Kind::headBulb: return { Reach::vehicle, 6, 80, 0, 5, Bulb::white, 2, 0, kWhiteLight };
            case Kind::headBulbLarge: return { Reach::vehicle, 7, 80, 0, 5, Bulb::white, 3, 0, kWhiteLight };
            case Kind::tailLight: return { Reach::vehicle, 5, 80, 0, 4, Bulb::red, 2, 0, kRedLight };
            case Kind::headBeam: return { Reach::ground, 0, 50, 0, 7, Bulb::none, 0, 0, kBeamLight }; // layBeam
            case Kind::navRed: return { Reach::vehicle, 7, 80, 0, 6, Bulb::navRed, 1, 1, kRedLight };
            case Kind::navGreen: return { Reach::vehicle, 7, 80, 0, 6, Bulb::navGreen, 1, 1, kGreenLight };
            case Kind::navWhite: return { Reach::vehicle, 6, 80, 0, 5, Bulb::white, 1, 0, kWhiteLight };
            case Kind::beacon: return { Reach::vehicle, 8, 80, 0, 5, Bulb::navRed, 1, 1, kRedLight };
            case Kind::fire: return { Reach::works, 80, 90, 6, 4, Bulb::none, 0, 0, kFireLight };
            case Kind::steamGlow: return { Reach::vehicle, 40, 80, 0, 2, Bulb::none, 0 };
            case Kind::strobe: return { Reach::vehicle, 14, 80, 0, 8, Bulb::white, 1, 2, kWhiteLight };
        }
        return { Reach::ground, 8, 60, 0, 3, Bulb::none, 0 };
    }

    // Whether light on the ground at `level` (tagOfGround, 0 = any) reaches a pixel with this tag.
    static bool reachesGround(uint8_t tag, uint8_t level)
    {
        if (!isGround(tag))
        {
            return false;
        }
        if (level == 0)
        {
            return true;
        }
        // One step up or down: slopes, and pieces that start a little higher than the tile.
        const int apart = std::abs(static_cast<int>(isWetRoad(tag) ? tag - kRoadFirst + kGroundFirst : tag) - level);
        return apart <= 1 || apart == kGroundLevels - 1;
    }

    static uint8_t levelOf(const Light& light)
    {
        return light.detail.groundZ == kAnyHeight ? uint8_t{ 0 } : tagOfGround(light.detail.groundZ);
    }

    // Lamps that stand in rows: where their pools meet, the stronger one counts. Added up, a
    // corner with four lamps was one yellow patch.
    static bool isFixedLamp(Kind kind)
    {
        switch (kind)
        {
            case Kind::lamp:
            case Kind::platform:
            case Kind::dock:
            case Kind::runwayEdge:
            case Kind::runwayStart:
            case Kind::runwayEnd:
                return true;
            default:
                return false;
        }
    }

    // A point of the view in pixels of the target buffer (2 per unit in the sharp world).
    static Ui::Point toPixels(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, const Light& light)
    {
        const int scale = rt.hd ? 2 : 1;
        const int halfX = rt.hd ? light.detail.half & 1 : 0;
        const int halfY = rt.hd ? light.detail.half >> 1 & 1 : 0;
        const int x = (((light.pos.x - viewport.viewX) * scale + halfX) >> viewport.zoom) + (viewport.x - rt.x) * scale;
        const int y = (((light.pos.y - viewport.viewY) * scale + halfY) >> viewport.zoom) + (viewport.y - rt.y) * scale;
        return Ui::Point(x, y);
    }

    // The part of the picture one light can reach, in pixels, all ends included.
    struct Box
    {
        int x0, y0, x1, y1;

        bool empty() const { return x0 > x1 || y0 > y1; }
    };

    // The part of the picture being painted, in pixels from its first one.
    struct Canvas
    {
        const uint8_t* tags; // its first pixel in the tag buffer
        ptrdiff_t stride;
        int width;
        int height;
        Box screen; // the whole screen: the tags around the part are known as well
        float pixelsPerUnit;

        Box part(const Box& box) const { return { std::max(0, box.x0), std::max(0, box.y0), std::min(width - 1, box.x1), std::min(height - 1, box.y1) }; }
        Box onScreen(const Box& box) const { return { std::max(screen.x0, box.x0), std::max(screen.y0, box.y0), std::min(screen.x1, box.x1), std::min(screen.y1, box.y1) }; }
    };

    // Houses in the way of a light (28.12.2026). A pool lies flat on the ground and has no idea of
    // what stands on it: light from a street, a platform or a train came out again on the other side
    // of the houses, as if they were glass. A house shuts off the light where the straight line to
    // the lamp passes over the ground it stands on: that is the lowest part of its picture; the part
    // above only rises in front of the ground behind the house, and light may well be there.
    class Walls
    {
    public:
        // box: may reach out of the part of the picture being painted, but not out of the screen.
        Walls(const Canvas& canvas, const Box& box)
            : _box(box)
        {
            const auto* tags = canvas.tags;
            const auto stride = canvas.stride;
            const int foot = static_cast<int>(20 * canvas.pixelsPerUnit); // depth of a tile, 32 at its middle
            const int below = std::min(canvas.screen.y1, box.y1 + foot);
            if (box.empty())
            {
                return;
            }
            for (int y = box.y0; y <= box.y1 && !_any; y++)
            {
                const auto* row = tags + y * stride;
                _any = std::any_of(row + box.x0, row + box.x1 + 1, isHouse);
            }
            if (!_any)
            {
                return;
            }
            _width = box.x1 - box.x0 + 1;
            _wall.assign(static_cast<size_t>(_width) * (box.y1 - box.y0 + 1), 0);
            for (int x = box.x0; x <= box.x1; x++)
            {
                int up = 0; // pixels above the lowest one of this house
                uint8_t house = 0;
                for (int y = below; y >= box.y0; y--)
                {
                    const auto tag = tags[y * stride + x];
                    if (!isHouse(tag))
                    {
                        house = 0;
                        continue;
                    }
                    // The next house behind it starts anew; lit windows belong to the house they are in.
                    if (tag <= kHouseLast && tag != house)
                    {
                        up = 0;
                        house = tag;
                    }
                    if (up++ < foot && y <= box.y1)
                    {
                        _wall[static_cast<size_t>(y - box.y0) * _width + (x - box.x0)] = 1;
                    }
                }
            }
        }

        // Whether a house stands between the pixel and the lamp at (cx, cy).
        bool between(int x, int y, int cx, int cy) const
        {
            if (!_any)
            {
                return false;
            }
            const int steps = std::max(std::abs(cx - x), std::abs(cy - y));
            if (steps < 4)
            {
                return false;
            }
            // Every other pixel; one alone is a corner that is only brushed.
            const float dx = 2.0f * (cx - x) / steps;
            const float dy = 2.0f * (cy - y) / steps;
            float px = x + dx, py = y + dy;
            int hits = 0;
            for (int i = 2; i < steps - 2; i += 2, px += dx, py += dy)
            {
                const int qx = static_cast<int>(std::lround(px));
                const int qy = static_cast<int>(std::lround(py));
                if (qx < _box.x0 || qx > _box.x1 || qy < _box.y0 || qy > _box.y1)
                {
                    continue; // outside of the screen
                }
                hits += _wall[static_cast<size_t>(qy - _box.y0) * _width + (qx - _box.x0)];
                if (hits >= 2)
                {
                    return true;
                }
            }
            return false;
        }

    private:
        Box _box;
        int _width = 0;
        bool _any = false;
        std::vector<uint8_t> _wall;
    };

    // Adds `add` levels of light in the colour `tint` to a pixel of the light map.
    static void addLight(uint8_t& target, uint8_t tint, int add, bool fixedLamp)
    {
        // Overlapping lights add up, as real light does - up to daylight colours; not so the lamps
        // of a street, see isFixedLamp. Two colours do not mix: the stronger one stays.
        const int base = tint * DayNight::kLightLevels;
        const int tintBefore = target == 0 ? tint : (target - 1) / DayNight::kLightLevels;
        const int before = target == 0 ? 0 : target - tintBefore * DayNight::kLightLevels;
        if (tintBefore == tint)
        {
            target = static_cast<uint8_t>(base + std::min<int>(DayNight::kLightLevels, fixedLamp ? std::max(before, add) : before + add));
        }
        else if (add > before)
        {
            target = static_cast<uint8_t>(base + std::min<int>(DayNight::kLightLevels, add));
        }
    }

    // The cone of light ahead of a vehicle (28.12.2026). It was two round pools in a row, seen as two
    // loose orange blobs. Now every pixel is taken back to the point of the ground it shows and lit by
    // how far ahead of the lamps and how far off the middle of the cone that is.
    static void layBeam(const Canvas& canvas, const Light& light, const Ui::Point& start, const Shape& shape)
    {
        const auto& d = light.detail;
        const float ux = d.dirX / 100.0f, uy = d.dirY / 100.0f, climb = d.climb / 100.0f;
        const float reach = d.reach;
        const float ppu = canvas.pixelsPerUnit;
        const auto halfWidth = [](float along) { return 3.5f + 0.30f * along; };
        // Corners of the cone on the screen: x = y' - x', y = (x' + y') / 2 - height (World::gameToScreen).
        const float wide = halfWidth(reach);
        float left = 0, right = 0, top = 0, bottom = 0;
        for (const auto& [along, across] : { std::pair{ 0.0f, 4.0f }, { 0.0f, -4.0f }, { reach, wide }, { reach, -wide } })
        {
            const float gx = ux * along - uy * across, gy = uy * along + ux * across;
            const float sx = (gy - gx) * ppu, sy = ((gx + gy) / 2 - climb * along) * ppu;
            left = std::min(left, sx);
            right = std::max(right, sx);
            top = std::min(top, sy);
            bottom = std::max(bottom, sy);
        }
        const Box whole{ start.x + static_cast<int>(left), start.y + static_cast<int>(top), start.x + static_cast<int>(right) + 1, start.y + static_cast<int>(bottom) + 1 };
        const Box box = canvas.part(whole);
        const float slope = 1.0f - climb * (ux + uy);
        if (box.empty() || slope < 0.2f)
        {
            return;
        }
        const Walls walls(canvas, canvas.onScreen(whole));
        for (int y = box.y0; y <= box.y1; y++)
        {
            const auto* tagRow = canvas.tags + y * canvas.stride;
            auto* row = &_lightMap[static_cast<size_t>(y) * canvas.width];
            const float sy = (y + 0.5f - start.y) / ppu;
            for (int x = box.x0; x <= box.x1; x++)
            {
                if (!isGround(tagRow[x]))
                {
                    continue;
                }
                const float sx = (x + 0.5f - start.x) / ppu;
                const float gx = (sy - sx / 2 + climb * sx * uy) / slope;
                const float gy = gx + sx;
                const float along = gx * ux + gy * uy;
                if (along < 0.0f || along >= reach)
                {
                    continue;
                }
                const float across = (gy * ux - gx * uy) / halfWidth(along);
                if (across <= -1.0f || across >= 1.0f)
                {
                    continue;
                }
                const float side = 1.0f - across * across;
                const float far = 1.0f - along / reach;
                const float strength = std::min(1.0f, (along + 1.0f) / 5.0f) * far * (2.0f - far) * side * std::sqrt(side);
                const int add = static_cast<int>(strength * shape.strength * DayNight::kLightLevels / 8 + 0.5f);
                if (add <= 0 || !reachesGround(tagRow[x], tagOfGround(light.detail.groundZ + static_cast<int>(climb * along)))
                    || walls.between(x, y, start.x, start.y))
                {
                    continue;
                }
                addLight(row[x], shape.tint, add, false);
            }
        }
    }

    static constexpr std::array<std::array<uint8_t, 4>, 4> kBayer{ { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } } };

    static void dropDoubles(std::vector<Light>& lights)
    {
        const auto key = [](const Light& l) { return std::tie(l.pos.x, l.pos.y, l.kind, l.owner, l.glow, l.drop, l.detail.half, l.detail.dirX, l.detail.dirY); };
        std::sort(lights.begin(), lights.end(), [&](const Light& a, const Light& b) { return key(a) < key(b); });
        lights.erase(std::unique(lights.begin(), lights.end(), [&](const Light& a, const Light& b) { return key(a) == key(b); }), lights.end());
    }

    // Adds to the lights reported for this part of the view those that stand beside it.
    static void gatherLights(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport)
    {
        // The view is painted in narrow columns, and every column that a lamp post or an aircraft
        // reaches into reported its lights again. They were all added up: a lamp shone two to five
        // times as strong as meant, depending on where it stood on the screen, and pools turned
        // into flat discs. Each light counts once.
        dropDoubles(_lights);

        // Turned or zoomed: the positions mean something else now.
        static std::pair<uint8_t, uint8_t> view{};
        const std::pair<uint8_t, uint8_t> viewNow{ viewport.zoom, viewport.getRotation() };
        if (view != viewNow)
        {
            view = viewNow;
            _known.clear();
        }

        // In pixels of the interface. A light just off the edge of the view belongs to the part there.
        const auto place = [&](const Light& light) {
            return Ui::Point(((light.pos.x - viewport.viewX) >> viewport.zoom) + viewport.x, ((light.pos.y - viewport.viewY) >> viewport.zoom) + viewport.y);
        };
        const auto standsHere = [&](const Light& light) {
            const auto at = place(light);
            const int x = std::clamp<int>(at.x, viewport.x, viewport.x + viewport.width - 1);
            const int y = std::clamp<int>(at.y, viewport.y, viewport.y + viewport.height - 1);
            return x >= rt.x && x < rt.x + rt.width && y >= rt.y && y < rt.y + rt.height;
        };

        // This part has just been painted: what stands in it was reported anew. Behind an open window
        // nothing is painted, so a light there is forgotten after a while.
        constexpr uint32_t kForget = 400;
        const auto now = Platform::getTime();
        std::erase_if(_known, [&](const Light& light) { return now - light.seen > kForget || standsHere(light); });

        const auto here = _lights.size();
        const int margin = 128 >> viewport.zoom; // farther than any light reaches
        for (const auto& light : _known)
        {
            const auto at = place(light);
            if (at.x < rt.x - margin || at.x >= rt.x + rt.width + margin || at.y < rt.y - margin || at.y >= rt.y + rt.height + margin)
            {
                continue;
            }
            // The same lamp of a vehicle, a frame ago.
            const bool moved = light.owner != 0 && std::any_of(_lights.begin(), _lights.begin() + here, [&](const Light& other) { return other.owner == light.owner && other.kind == light.kind; });
            if (!moved)
            {
                _lights.push_back(light);
            }
        }
        for (size_t i = 0; i < here; i++)
        {
            if (standsHere(_lights[i]))
            {
                _known.push_back(_lights[i]);
                _known.back().seen = now;
            }
        }
        dropDoubles(_lights);
    }

    const uint8_t* buildLightMap(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, uint8_t darknessStep)
    {
        if (!_tagging || !lightsOn(darknessStep) || rt.bits == nullptr || rt.zoomLevel != 0 || rt.width <= 0 || rt.height <= 0)
        {
            return nullptr;
        }
        const auto tagOffset = screenOffset(rt);
        if (!tagOffset)
        {
            return nullptr;
        }
        // v5.0: in the sharp world (rt.hd) every unit is two pixels; everything below is in
        // pixels of the buffer.
        const int scale = rt.hd ? 2 : 1;
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const size_t stride = static_cast<size_t>(pixW + rt.pitch);
        const size_t size = static_cast<size_t>(pixW) * pixH;
        if (_lightMap.size() < size)
        {
            _lightMap.resize(size);
        }
        std::fill_n(_lightMap.begin(), size, uint8_t{ 0 });

        gatherLights(rt, viewport);

        const int left = static_cast<int>(*tagOffset % _screenStride);
        const int top = static_cast<int>(*tagOffset / _screenStride);
        const Box screen{ -left, -top, static_cast<int>(_screenStride) - 1 - left, static_cast<int>(_screenSize / _screenStride) - 1 - top };
        const Canvas canvas{ _tags.data() + *tagOffset, static_cast<ptrdiff_t>(stride), pixW, pixH, screen, static_cast<float>(scale) / (1 << viewport.zoom) };
        bool any = false;
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            const auto px = toPixels(rt, viewport, light);
            if (light.kind == Kind::headBeam)
            {
                layBeam(canvas, light, px, shape);
                any = true;
                continue;
            }
            const int radius = std::max(2, (shape.radius * scale * light.glow / 100) >> viewport.zoom);
            const int radiusY = std::max(1, radius * shape.ySquash / 100);
            const int cx = px.x;
            const int cy = px.y + (((light.drop != 0 ? light.drop : shape.dropY) * scale) >> viewport.zoom);
            const Box whole{ cx - radius, cy - radiusY, cx + radius, cy + radiusY };
            const Box box = canvas.part(whole);
            if (box.empty())
            {
                continue;
            }
            any = true;
            const bool fixedLamp = isFixedLamp(light.kind);
            const bool onVehicle = shape.reach == Reach::vehicle;
            const auto level = levelOf(light);
            std::optional<Walls> walls;
            const bool onWorks = shape.reach == Reach::works;
            if (!onVehicle && !onWorks)
            {
                walls.emplace(canvas, canvas.onScreen(whole));
            }
            for (int y = box.y0; y <= box.y1; y++)
            {
                const float ny = static_cast<float>(y - cy) / radiusY;
                auto* row = &_lightMap[static_cast<size_t>(y) * pixW];
                const auto* tagRow = canvas.tags + y * canvas.stride;
                for (int x = box.x0; x <= box.x1; x++)
                {
                    const bool reaches = onVehicle ? light.owner != 0 && tagRow[x] == light.owner
                        : onWorks                  ? isGround(tagRow[x]) || (tagRow[x] >= kHouseFirst && tagRow[x] <= kIndustryLast)
                                                   : reachesGround(tagRow[x], level) || (tagRow[x] == kTagStation && shape.reach == Reach::station);
                    if (!reaches)
                    {
                        continue;
                    }
                    const float nx = static_cast<float>(x - cx) / radius;
                    float d = nx * nx + ny * ny;
                    if (light.kind == Kind::platform && tagRow[x] != kTagStation)
                    {
                        d *= 4.0f; // only a rim of light on the grass beside the station
                    }
                    if (d >= 1.0f)
                    {
                        continue;
                    }
                    // Soft bell: (1-d)^2 has no visible edge, unlike the old rings. The small pool
                    // of a street lamp needs a broader top, or only its middle would show; the lamps
                    // of a platform have to meet halfway.
                    const float share = onWorks && isGround(tagRow[x]) ? 0.25f : 1.0f;
                    const float falloff = light.kind == Kind::lamp ? std::pow(1.0f - d, 1.3f) : light.kind == Kind::platform ? 1.0f - d
                                                                                                                            : (1.0f - d) * (1.0f - d);
                    // This pool is so wide that one level is a band of its own: the border between two
                    // of them is broken up, or the edge of the light would be a line.
                    const float soften = onWorks ? (kBayer[y & 3][x & 3] - 7.5f) * (1.6f / 16) : 0.0f;
                    const int add = static_cast<int>(std::max(0.0f, falloff * share * shape.strength * DayNight::kLightLevels / 8 + 0.5f + soften));
                    if (add > 0 && !(walls && walls->between(x, y, cx, cy)))
                    {
                        addLight(row[x], shape.tint, add, fixedLamp);
                    }
                }
            }
        }
        // The night turns light greys violet: a whole plume of steam was a violet snake. So it catches
        // some light everywhere, which keeps it grey, and never more than a glow next to the fire.
        if (_steamSeen)
        {
            constexpr int kFaint = 5;
            constexpr int kGlowing = 10;
            const auto steam = tagOfSteam();
            bool found = false;
            for (int y = 0; y < pixH; y++)
            {
                const auto* tags = canvas.tags + y * canvas.stride;
                auto* row = _lightMap.data() + static_cast<size_t>(y) * pixW;
                for (int x = 0; x < pixW; x++)
                {
                    if (tags[x] == steam)
                    {
                        found = true;
                        row[x] = static_cast<uint8_t>(row[x] == 0 ? kFaint : row[x] <= DayNight::kLightLevels ? std::min(row[x] + kFaint - 1, kGlowing) : row[x]);
                    }
                }
            }
            _steamSeen = found;
            any = any || found;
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
            case Bulb::navRed: return Colours::getShade(Colour::red, 8);
            case Bulb::navGreen: return Colours::getShade(Colour::green, 7);
            case Bulb::none: break;
        }
        return 0;
    }

    static uint8_t bulbRingColour(Bulb bulb)
    {
        switch (bulb)
        {
            case Bulb::warm: return Colours::getShade(Colour::yellow, 5);
            case Bulb::white: return Colours::getShade(Colour::white, 7);
            case Bulb::navGreen: return Colours::getShade(Colour::green, 5);
            default: return Colours::getShade(Colour::red, 5);
        }
    }

    // 28.12.2026: in the rain every lamp leaves a short, broken streak on the asphalt below it. Weak:
    // the road shines a little, it is no mirror.
    static void drawOnWetRoads(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, size_t tagOffset)
    {
        const float ppu = static_cast<float>(rt.hd ? 2 : 1) / (1 << viewport.zoom);
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const ptrdiff_t stride = pixW + rt.pitch;
        const auto* tags = _tags.data() + tagOffset;
        const int length = static_cast<int>(17 * ppu);
        const int half = std::max(1, static_cast<int>(ppu));
        const int strongest = 3 + 2 * Weather::wetRoads();
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            if (shape.bulb == Bulb::none)
            {
                continue;
            }
            const auto at = toPixels(rt, viewport, light);
            const auto colour = bulbColour(shape.bulb);
            // The foot of a lamp post, or just under the bumper.
            const int first = at.y + static_cast<int>((shape.dropY > 0 ? shape.dropY : 4) * ppu);
            for (int y = std::max(0, first); y < std::min(pixH, first + length); y++)
            {
                const int below = y - first;
                // Ripples: some rows are missing, and the others are not quite below each other.
                const uint32_t hash = (static_cast<uint32_t>(below / half) * 2654435761u) ^ (static_cast<uint32_t>(light.pos.x) * 40503u);
                if ((hash >> 9) % 100 < 22u)
                {
                    continue;
                }
                const int middle = at.x + static_cast<int>((hash >> 17) % 3) - 1;
                const auto share = static_cast<uint8_t>(strongest - strongest * below / length);
                for (int x = std::max(0, middle - half); x < std::min(pixW, middle + half); x++)
                {
                    if (isWetRoad(tags[y * stride + x]))
                    {
                        auto& pixel = rt.bits[y * stride + x];
                        pixel = DayNight::shineOn(colour, pixel, share);
                    }
                }
            }
        }
    }

    // 28.12.2026: lights by the water glitter in it. Water shows what stands on its shore upside down:
    // from the shore line down, the lit windows, and every lamp as a long, broken streak. Only
    // lights are mirrored - the shapes of the houses could not be told from dirt at night.
    static void drawReflections(const Gfx::RenderTarget& rt, const Ui::Viewport& viewport, size_t tagOffset)
    {
        const float ppu = static_cast<float>(rt.hd ? 2 : 1) / (1 << viewport.zoom);
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const int stride = pixW + rt.pitch;
        const int top = static_cast<int>(tagOffset / _screenStride);
        const int left = static_cast<int>(tagOffset % _screenStride);
        const int right = static_cast<int>(_screenStride) - left;
        const auto* tags = _tags.data() + tagOffset;
        const int depth = static_cast<int>(90 * ppu);
        const uint32_t clock = _displayTicks / 3;

        // Each row of the water is a small wave that shifts the picture to the side ...
        // (worked out per row: there can be a million pixels of water in the picture).
        const auto waveOf = [&](int y) { return std::sin((y + top) / ppu * 0.9f + clock * 0.35f) + 0.6f * std::sin((y + top) / ppu * 0.37f - clock * 0.22f); };
        const float swing = 1.6f / depth;
        const auto sway = [&](float wave, int below) {
            const float move = wave * (0.5f + swing * below) * ppu;
            return static_cast<int>(move + (move < 0 ? -0.5f : 0.5f));
        };
        // ... or lets nothing through; farther out fewer do.
        const auto isDull = [&](int x, int y, int below) {
            const auto row = static_cast<uint32_t>((y + top) / std::max(1.0f, ppu));
            const auto patch = static_cast<uint32_t>((x + left) / (5 * ppu));
            const uint32_t hash = (row * 2654435761u) ^ (patch * 40503u + (clock / 4 + row % 5) * 9176u);
            return static_cast<int>((hash >> 7) % 100) > 78 - 60 * below / depth;
        };

        static std::vector<int> shore; // per column: the last row above that is not water
        shore.assign(pixW, -(depth + 1));
        bool anyWater = false;
        for (int x = 0; x < pixW; x++)
        {
            if (tags[x] != kTagWater)
            {
                continue;
            }
            anyWater = true;
            for (int y = -1; y >= -std::min(top, depth); y--)
            {
                if (tags[static_cast<ptrdiff_t>(y) * stride + x] != kTagWater)
                {
                    shore[x] = y;
                    break;
                }
            }
        }
        for (int y = 0; y < pixH; y++)
        {
            const auto* tagRow = tags + static_cast<ptrdiff_t>(y) * stride;
            if (!anyWater && std::memchr(tagRow, kTagWater, pixW) == nullptr)
            {
                std::fill(shore.begin(), shore.end(), y);
                continue;
            }
            anyWater = false;
            const float wave = waveOf(y);
            auto* row = rt.bits + static_cast<ptrdiff_t>(y) * stride;
            for (int x = 0; x < pixW; x++)
            {
                if (tagRow[x] != kTagWater)
                {
                    shore[x] = y;
                    continue;
                }
                anyWater = true;
                const int below = y - shore[x];
                const int from = shore[x] - below;
                if (below > depth || from < -top)
                {
                    continue;
                }
                const int fromX = x + sway(wave, below);
                if (fromX < -left || fromX >= right)
                {
                    continue;
                }
                const auto light = LitWindows::lightOf(tags[static_cast<ptrdiff_t>(from) * stride + fromX]);
                if (light == 0 || isDull(x, y, below))
                {
                    continue;
                }
                row[x] = DayNight::shineOn(light, row[x], static_cast<uint8_t>(10 - 5 * below / depth));
            }
        }

        const int bottom = static_cast<int>(_screenSize / _screenStride) - top;
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            if (shape.bulb == Bulb::none)
            {
                continue;
            }
            const auto at = toPixels(rt, viewport, light);
            if (at.x < -left || at.x >= right || at.y < -top || at.y >= bottom)
            {
                continue;
            }
            const auto column = [&](int y) { return tags[static_cast<ptrdiff_t>(y) * stride + at.x]; };
            const auto own = column(at.y);
            if (!(light.owner != 0 && own == light.owner) && own != kTagStation && own != kTagOther && !isGround(own))
            {
                continue; // hidden by a house
            }
            const int farthest = std::min(bottom - 1, at.y + static_cast<int>(48 * ppu));
            int edge = at.y;
            while (edge <= farthest && column(edge) != kTagWater)
            {
                edge++;
            }
            if (edge > farthest)
            {
                continue;
            }
            const int height = edge - at.y;
            const int first = edge + height / 2;
            const int last = edge + height + static_cast<int>((8 + 0.5f * height / ppu) * ppu);
            const int half = std::max(1, static_cast<int>(ppu));
            const auto colour = bulbColour(shape.bulb);
            for (int y = std::max(0, first); y <= std::min(pixH - 1, last); y++)
            {
                const int middle = at.x + sway(waveOf(y), (y - edge) / 3);
                const float along = static_cast<float>(y - first) / std::max(1, last - first);
                for (int x = std::max(0, middle - half); x < std::min(pixW, middle + half); x++)
                {
                    if (tags[static_cast<ptrdiff_t>(y) * stride + x] == kTagWater && !isDull(at.x, y, y - edge))
                    {
                        auto& pixel = rt.bits[static_cast<ptrdiff_t>(y) * stride + x];
                        pixel = DayNight::shineOn(colour, pixel, static_cast<uint8_t>(12 - 8 * along));
                    }
                }
            }
        }
    }

    void drawSources(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep)
    {
        const auto& rt = drawingCtx.currentRenderTarget();
        if (const auto tags = _tagging ? screenOffset(rt) : std::nullopt; tags && rt.zoomLevel == 0)
        {
            const size_t rowLength = static_cast<size_t>(rt.pixelWidth() + rt.pitch);
            LitWindows::paintRows(rt.bits, _tags.data() + *tags, rowLength, rt.pixelWidth(), rt.pixelHeight());
        }
        if (!lightsOn(darknessStep) || rt.bits == nullptr || rt.zoomLevel != 0 || viewport.zoom > 1)
        {
            _lights.clear();
            return;
        }
        const int scale = rt.hd ? 2 : 1;
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const int stride = pixW + rt.pitch;
        const auto tagOffset = screenOffset(rt);
        if (_tagging && tagOffset)
        {
            drawReflections(rt, viewport, *tagOffset);
            if (Weather::wetRoads() > 0)
            {
                drawOnWetRoads(rt, viewport, *tagOffset);
            }
        }
        // Diagnostics: OPENLOCO_LIGHT_TAGS=1 shows the tag buffer instead of the world.
        static const bool showTags = std::getenv("OPENLOCO_LIGHT_TAGS") != nullptr;
        if (showTags && tagOffset)
        {
            for (int y = 0; y < pixH; y++)
            {
                std::copy_n(_tags.data() + *tagOffset + static_cast<size_t>(y) * stride, pixW, rt.bits + static_cast<size_t>(y) * stride);
            }
            _lights.clear();
            return;
        }
        for (const auto& light : _lights)
        {
            const auto shape = shapeOf(light.kind);
            if (shape.bulb == Bulb::none)
            {
                continue;
            }
            // v4.13: square lamps (2x2 at zoom 0 for vehicle lamps) - a single pixel per lamp was
            // lost in the night picture, the players saw one headlight or none.
            // 28.12.2026: in the sharp world round, and as large as the lamp in the picture where that is known.
            const int known = rt.hd && viewport.zoom == 0 ? light.detail.size : 0;
            const int core = known != 0 ? std::clamp<int>(known, 2, 8) : std::max(1, shape.bulbWidth - viewport.zoom) * scale;
            const auto level = levelOf(light);
            const int ring = viewport.zoom == 0 ? shape.ring * scale / 2 : 0;
            const int width = core + 2 * ring;
            const int height = width;
            const auto screen = toPixels(rt, viewport, light);
            const auto coreColour = bulbColour(shape.bulb);
            const auto ringColour = bulbRingColour(shape.bulb);
            for (int row = 0; row < height; row++)
            {
                const int y = screen.y - height / 2 + row;
                if (y < 0 || y >= pixH)
                {
                    continue;
                }
                // A lamp behind a house is hidden by it: its bulb only shows where ground was
                // drawn last (the lamp post counts as road), or on its own vehicle.
                const uint8_t* tagRow = tagOffset ? _tags.data() + *tagOffset + static_cast<size_t>(y) * stride : nullptr;
                for (int i = 0; i < width; i++)
                {
                    const int x = screen.x - width / 2 + i;
                    if (x < 0 || x >= pixW)
                    {
                        continue;
                    }
                    if (tagRow != nullptr && !(light.owner != 0 && tagRow[x] == light.owner)
                        && !(tagRow[x] == kTagStation && shape.reach == Reach::station)
                        && !(known == 0 && reachesGround(tagRow[x], level)))
                    {
                        // v4.10: hidden by what is in front - also the headlight, which until
                        // then shone through bridge girders and the cars of other trains.
                        continue;
                    }
                    const bool sideRing = i < ring || i >= ring + core;
                    const bool endRing = row < ring || row >= ring + core;
                    if (sideRing && endRing)
                    {
                        continue; // no corners: a round flash
                    }
                    if (core >= 4)
                    {
                        const int fromX = 2 * i + 1 - width, fromY = 2 * row + 1 - height; // from the middle, in half pixels
                        if (fromX * fromX + fromY * fromY > width * width)
                        {
                            continue;
                        }
                    }
                    rt.bits[y * stride + x] = sideRing || endRing ? ringColour : coreColour;
                }
            }
        }
        _lights.clear();
    }
}
