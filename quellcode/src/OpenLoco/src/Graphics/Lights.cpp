#include "Lights.h"
#include "DayNight.h"
#include "DrawingContext.h"
#include "Gfx.h"
#include "Colour.h"
#include "Map/Tile.h"
#include "RenderTarget.h"
#include <algorithm>
#include <array>
#include <limits>
#include <mutex>
#include <vector>

namespace OpenLoco::Lights
{
    struct Light
    {
        Ui::viewport_pos pos;
        Kind kind;
    };

    static bool _capturing = false;
    static std::vector<Light> _lights;
    // Viewport::paint draws the world in several threads at once (chunks of the render target),
    // and each of them reports its lights - the first version crashed in vector::push_back.
    static std::mutex _lightsMutex;

    // Warm brightening, three strengths (outer ring to centre), built from the palette like
    // the night tables. Index 0 is the identity.
    static constexpr int kGlowLevels = 3;
    static std::array<std::array<uint8_t, 256>, kGlowLevels + 1> _glow{};
    static uint8_t _warmCore = 0;
    static uint8_t _whiteCore = 0;
    static uint8_t _redCore = 0;
    static uint8_t _greenCore = 0;
    static bool _built = false;

    static uint8_t nearest(float r, float g, float b)
    {
        const auto palette = Gfx::getRgbaPalette();
        int best = 10;
        float bestDistance = std::numeric_limits<float>::max();
        for (int j = 10; j <= 245; j++)
        {
            const auto& d = palette[j];
            const float dr = d.r - r;
            const float dg = d.g - g;
            const float db = d.b - b;
            const float distance = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = j;
            }
        }
        return static_cast<uint8_t>(best);
    }

    static void build()
    {
        const auto palette = Gfx::getRgbaPalette();
        for (int level = 0; level <= kGlowLevels; level++)
        {
            for (int i = 0; i < 256; i++)
            {
                if (level == 0 || i < 10 || i > 245)
                {
                    _glow[level][i] = static_cast<uint8_t>(i);
                    continue;
                }
                const auto& c = palette[i];
                const float gain = 1.0f + 0.45f * level;
                _glow[level][i] = nearest(std::min(255.0f, c.r * gain + 40.0f * level),
                    std::min(255.0f, c.g * gain + 28.0f * level),
                    std::min(255.0f, c.b * gain + 6.0f * level));
            }
        }
        // Fixed shades for the cores: the nearest palette colour to pure white turned out to be
        // a pale green (night screenshot of Oil Oasis, 27.11.2026).
        _warmCore = Colours::getShade(Colour::yellow, 9);
        _whiteCore = Colours::getShade(Colour::white, 9);
        _redCore = Colours::getShade(Colour::red, 9);
        _greenCore = Colours::getShade(Colour::green, 9);
        _built = true;
    }

    void beginCapture()
    {
        _lights.clear();
        _capturing = true;
    }

    void endCapture()
    {
        _capturing = false;
    }

    bool isCapturing()
    {
        return _capturing;
    }

    void addAtViewport(const Ui::viewport_pos& pos, Kind kind)
    {
        if (!_capturing)
        {
            return;
        }
        std::lock_guard lock(_lightsMutex);
        if (_lights.size() < 4096)
        {
            _lights.push_back(Light{ pos, kind });
        }
    }

    void addAtWorld(const World::Pos3& pos, uint8_t rotation, Kind kind)
    {
        if (_capturing)
        {
            addAtViewport(World::gameToScreen(pos, rotation), kind);
        }
    }

    enum class Core : uint8_t
    {
        warm,
        white,
        red,
        green,
    };

    struct Shape
    {
        int radius;     // at zoom 0
        int ySquash;    // percent: glows lie flat on the ground, so they are wider than high
        Core core;      // colour of the bright centre
        int coreSize;   // 0 = no core
        int maxLevel;   // strongest glow step; platforms stay softer, a row of full glows
                        // looked like solid white discs (first night screenshot, 27.11.2026)
    };

    static Shape shapeOf(Kind kind)
    {
        switch (kind)
        {
            case Kind::lamp: return { 9, 60, Core::warm, 2, 3 };
            case Kind::platform: return { 11, 50, Core::warm, 0, 2 };
            case Kind::airfield: return { 5, 60, Core::white, 1, 2 };
            case Kind::dock: return { 11, 55, Core::warm, 1, 2 };
            case Kind::building: return { 10, 70, Core::warm, 0, 2 };
            case Kind::headlight: return { 8, 60, Core::white, 2, 3 };
            case Kind::vehicleWindow: return { 6, 60, Core::warm, 0, 1 };
            case Kind::signalRed: return { 4, 80, Core::red, 2, 1 };
            case Kind::signalGreen: return { 4, 80, Core::green, 2, 1 };
            case Kind::crossingRed: return { 5, 80, Core::red, 2, 1 };
            case Kind::houseWindow: return { 8, 70, Core::warm, 0, 1 };
        }
        return { 8, 60, Core::warm, 1, 2 };
    }

    void draw(Gfx::DrawingContext& drawingCtx, const Ui::Viewport& viewport, uint8_t darknessStep)
    {
        // Lights come on at dusk and get stronger with the night.
        if (darknessStep < 3 || _lights.empty())
        {
            _lights.clear();
            return;
        }
        if (!_built)
        {
            build();
        }
        const auto& rt = drawingCtx.currentRenderTarget();
        if (rt.bits == nullptr || rt.zoomLevel != 0)
        {
            _lights.clear();
            return;
        }
        const int stride = rt.width + rt.pitch;
        const int maxLevel = std::clamp((darknessStep - 2) * kGlowLevels / (DayNight::kSteps - 2), 1, kGlowLevels);

        auto plot = [&](int sx, int sy, uint8_t value, bool replace) {
            const int x = sx - rt.x;
            const int y = sy - rt.y;
            if (x < 0 || y < 0 || x >= rt.width || y >= rt.height)
            {
                return;
            }
            auto& px = rt.bits[y * stride + x];
            px = replace ? value : _glow[value][px];
        };

        for (const auto& light : _lights)
        {
            const auto screen = viewport.viewportToScreen(light.pos);
            const auto shape = shapeOf(light.kind);
            const int radius = std::max(2, shape.radius >> viewport.zoom);
            const int radiusY = std::max(1, radius * shape.ySquash / 100);
            // Quick reject: whole glow outside this render target.
            if (screen.x + radius < rt.x || screen.x - radius >= rt.x + rt.width || screen.y + radiusY < rt.y
                || screen.y - radiusY >= rt.y + rt.height)
            {
                continue;
            }
            for (int dy = -radiusY; dy <= radiusY; dy++)
            {
                for (int dx = -radius; dx <= radius; dx++)
                {
                    // Elliptic distance 0..1.
                    const float nx = static_cast<float>(dx) / radius;
                    const float ny = static_cast<float>(dy) / radiusY;
                    const float d = nx * nx + ny * ny;
                    if (d > 1.0f)
                    {
                        continue;
                    }
                    const int cap = std::min(maxLevel, shape.maxLevel);
                    const int level = std::clamp(static_cast<int>((1.0f - d) * cap + 0.5f), 0, cap);
                    if (level > 0)
                    {
                        plot(screen.x + dx, screen.y + dy, static_cast<uint8_t>(level), false);
                    }
                }
            }
            if (shape.coreSize > 0 && viewport.zoom <= 1)
            {
                const auto core = shape.core == Core::warm ? _warmCore
                    : shape.core == Core::white            ? _whiteCore
                    : shape.core == Core::red              ? _redCore
                                                           : _greenCore;
                for (int cy = 0; cy < shape.coreSize; cy++)
                {
                    for (int cx = 0; cx < shape.coreSize; cx++)
                    {
                        plot(screen.x + cx - shape.coreSize / 2, screen.y + cy - shape.coreSize / 2, core, true);
                    }
                }
            }
        }
        _lights.clear();
    }
}
