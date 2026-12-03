#include "DayNight.h"
#include "Config.h"
#include "Date.h"
#include "Gfx.h"
#include "RenderTarget.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>

namespace OpenLoco::DayNight
{
    // The game's own colours; 0-9 and 246-255 are reserved (transparency, text remaps).
    static constexpr int kFirstColour = 10;
    static constexpr int kLastColour = 245;

    static std::array<std::array<uint8_t, 256>, kSteps + 1> _maps{};
    static bool _mapsBuilt = false;
    // Lit versions of the current step's map, one per light level (Lights.h). Rebuilt when
    // the step changes, which happens a few times per game day at most.
    static std::array<std::array<uint8_t, 256>, kLightLevels + 1> _litMaps{};
    static int _litMapsStep = -1;

    static uint8_t nearestColour(float r, float g, float b)
    {
        const auto palette = Gfx::getRgbaPalette();
        int best = kFirstColour;
        float bestDistance = std::numeric_limits<float>::max();
        for (int j = kFirstColour; j <= kLastColour; j++)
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

    // Light of an incandescent lamp: the day colour, tinted warm, blended into the night
    // colour. At the full level it is 85 % lamp light - never brighter than the day.
    static void buildLitMaps(uint8_t step)
    {
        const auto palette = Gfx::getRgbaPalette();
        for (int level = 0; level <= kLightLevels; level++)
        {
            auto& map = _litMaps[level];
            const float a = 0.85f * level / kLightLevels;
            for (int i = 0; i < 256; i++)
            {
                if (level == 0 || i < kFirstColour || i > kLastColour)
                {
                    map[i] = _maps[step][i];
                    continue;
                }
                const auto& day = palette[i];
                const auto& night = palette[_maps[step][i]];
                const float r = night.r * (1.0f - a) + std::min(255.0f, day.r * 1.05f) * a;
                const float g = night.g * (1.0f - a) + day.g * 0.88f * a;
                const float b = night.b * (1.0f - a) + day.b * 0.62f * a;
                map[i] = nearestColour(r, g, b);
            }
        }
        _litMapsStep = step;
    }
    static uint8_t _lastStep = 0;

    // The palette only changes for the intro, so the tables are built once, on first use in a
    // scene (the default palette is loaded by then).
    static void buildMaps()
    {
        const auto palette = Gfx::getRgbaPalette();
        for (int step = 0; step <= kSteps; step++)
        {
            auto& map = _maps[step];
            const float t = static_cast<float>(step) / kSteps;
            // Night keeps a bit less than half of the light, shifted towards blue.
            const float f = 1.0f - 0.55f * t;
            for (int i = 0; i < 256; i++)
            {
                if (step == 0 || i < kFirstColour || i > kLastColour)
                {
                    map[i] = static_cast<uint8_t>(i);
                    continue;
                }
                const auto& c = palette[i];
                const float r = c.r * f * (1.0f - 0.30f * t);
                const float g = c.g * f * (1.0f - 0.18f * t);
                const float b = std::min(255.0f, c.b * f * (1.0f + 0.20f * t));
                int best = i;
                float bestDistance = std::numeric_limits<float>::max();
                for (int j = kFirstColour; j <= kLastColour; j++)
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
                map[i] = static_cast<uint8_t>(best);
            }
        }
        _mapsBuilt = true;
    }

    // Position in the cycle, 0..1: day, dusk, night, dawn.
    static float darkness()
    {
        const auto& config = Config::get();
        const uint32_t cycleDays = std::max<int32_t>(1, config.dayNightCycleDays);
        const float phase = (static_cast<float>(getCurrentDay() % cycleDays) + getDayProgression() / 65536.0f) / cycleDays;
        if (phase < 0.45f)
        {
            return 0.0f;
        }
        if (phase < 0.55f)
        {
            return (phase - 0.45f) / 0.10f;
        }
        if (phase < 0.90f)
        {
            return 1.0f;
        }
        return 1.0f - (phase - 0.90f) / 0.10f;
    }

    // For testing the look (and the lights of later versions): OPENLOCO_FORCE_NIGHT=<0..8>
    // fixes the darkness step, whatever the date or the setting say.
    static std::optional<uint8_t> forcedStep()
    {
        static const std::optional<uint8_t> forced = []() -> std::optional<uint8_t> {
            const char* value = std::getenv("OPENLOCO_FORCE_NIGHT");
            if (value == nullptr || value[0] == 0)
            {
                return std::nullopt;
            }
            return static_cast<uint8_t>(std::clamp(std::atoi(value), 0, static_cast<int>(kSteps)));
        }();
        return forced;
    }

    uint8_t currentStep()
    {
        if (const auto forced = forcedStep(); forced && !SceneManager::isTitleMode())
        {
            return *forced;
        }
        if (!Config::get().dayNight || SceneManager::isTitleMode() || SceneManager::isEditorMode())
        {
            return 0;
        }
        return static_cast<uint8_t>(std::lround(darkness() * kSteps));
    }

    void apply(const Gfx::RenderTarget& rt, const uint8_t* lightMap)
    {
        const auto step = currentStep();
        if (step == 0 || rt.bits == nullptr || rt.zoomLevel != 0)
        {
            return;
        }
        if (!_mapsBuilt)
        {
            buildMaps();
        }
        const auto& map = _maps[step];
        if (lightMap != nullptr && _litMapsStep != step)
        {
            buildLitMaps(step);
        }
        uint8_t* row = rt.bits;
        for (int y = 0; y < rt.height; y++)
        {
            if (lightMap == nullptr)
            {
                for (int x = 0; x < rt.width; x++)
                {
                    row[x] = map[row[x]];
                }
            }
            else
            {
                const uint8_t* lit = lightMap + static_cast<size_t>(y) * rt.width;
                for (int x = 0; x < rt.width; x++)
                {
                    row[x] = lit[x] == 0 ? map[row[x]] : _litMaps[lit[x]][row[x]];
                }
            }
            row += rt.width + rt.pitch;
        }
    }

    void update()
    {
        const auto step = currentStep();
        if (step != _lastStep)
        {
            _lastStep = step;
            Gfx::invalidateScreen();
        }
    }
}
