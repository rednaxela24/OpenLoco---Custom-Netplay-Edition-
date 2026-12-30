#include "Weather.h"
#include "Colour.h"
#include "Config.h"
#include "Date.h"
#include "DayNight.h"
#include "Lights.h"
#include "Objects/ClimateObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/SnowObject.h"
#include "RenderTarget.h"
#include "Scenario/Scenario.h"
#include "SceneManager.h"
#include <algorithm>
#include <utility>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string_view>

namespace OpenLoco::Weather
{
    using Scenario::Season;

    static uint32_t hashOf(uint32_t a, uint32_t b)
    {
        uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
        h ^= h >> 15;
        h *= 3266489917u;
        return h ^ h >> 13;
    }

    // For testing the look: OPENLOCO_FORCE_WEATHER=rain or snow, whatever the date says.
    static std::optional<State> forced()
    {
        static const std::optional<State> state = []() -> std::optional<State> {
            const char* value = std::getenv("OPENLOCO_FORCE_WEATHER");
            if (value == nullptr || value[0] == 0)
            {
                return std::nullopt;
            }
            return State{ value[0] == 's' ? Kind::snow : value[0] == 'r' ? Kind::rain : Kind::none, 1.0f };
        }();
        return state;
    }

    // As Scenario::updateSeason, for any day.
    static Season seasonOf(uint32_t day, const ClimateObject* climate)
    {
        if (climate == nullptr)
        {
            return Scenario::getCurrentSeason();
        }
        auto season = static_cast<uint32_t>(climate->firstSeason);
        int32_t left = calcDate(day).dayOfYear;
        for (const auto length : climate->seasonLength)
        {
            left -= length;
            if (left < 0)
            {
                break;
            }
            season++;
        }
        return static_cast<Season>(season % 4);
    }

    static State weatherAt(uint32_t day, float partOfDay, const ClimateObject* climate)
    {
        constexpr uint32_t kDays = 10;
        const auto spell = day / kDays;
        const auto season = seasonOf(day, climate);
        const bool hasSnow = climate != nullptr && climate->winterSnowLine != 0xFF;
        uint32_t chance = season == Season::autumn ? 28 : season == Season::summer ? 12 : season == Season::winter && hasSnow ? 40 : 22;
        if (!hasSnow)
        {
            chance /= 2; // deserts and the like
        }
        const auto dice = hashOf(spell, 77);
        if (dice % 100 >= chance)
        {
            return {};
        }
        const float at = (day % kDays + partOfDay) / kDays;
        const float begin = (dice >> 8) % 100 / 400.0f;
        const float end = 0.75f + (dice >> 16) % 100 / 400.0f;
        const float ramp = std::clamp(std::min(at - begin, end - at) / 0.12f, 0.0f, 1.0f);
        const float peak = 0.45f + 0.55f * ((dice >> 24) / 255.0f);
        if (ramp <= 0)
        {
            return {};
        }
        return { hasSnow && season == Season::winter ? Kind::snow : Kind::rain, ramp * peak };
    }

    State current()
    {
        if (SceneManager::isTitleMode() || SceneManager::isEditorMode())
        {
            return {};
        }
        if (const auto state = forced())
        {
            return *state;
        }
        if (!Config::get().weather)
        {
            return {};
        }
        // One chance for a shower every ten days (a minute at normal speed).
        return weatherAt(getCurrentDay(), getDayProgression() / 65536.0f, ObjectManager::get<ClimateObject>());
    }

    static float _lyingSnow = 0;

    static float snowDepth()
    {
        if (SceneManager::isTitleMode() || SceneManager::isEditorMode() || ObjectManager::get<SnowObject>() == nullptr)
        {
            return 0;
        }
        if (const auto state = forced())
        {
            // OPENLOCO_FORCE_WEATHER=snow3: that much of it on the ground
            const auto last = std::string_view(std::getenv("OPENLOCO_FORCE_WEATHER")).back();
            return state->kind != Kind::snow ? 0.0f : last >= '0' && last <= '9' ? static_cast<float>(last - '0') : kDeepSnow;
        }
        const auto* climate = ObjectManager::get<ClimateObject>();
        if (!Config::get().weather || climate == nullptr || climate->winterSnowLine == 0xFF)
        {
            return 0;
        }
        // From sixty days ago on: by then the snow of any day before has gone.
        static uint32_t lastKey = 0xFFFFFFFF;
        static float depth = 0;
        const uint32_t today = getCurrentDay();
        const uint32_t part = getDayProgression() >> 13; // eighths of a day
        if (const auto key = today * 8 + part; key != lastKey)
        {
            lastKey = key;
            depth = 0;
            for (uint32_t day = today > 60 ? today - 60 : 0; day <= today; day++)
            {
                const auto weather = weatherAt(day, 0.5f, climate);
                const float change = weather.kind == Kind::snow ? 1.8f * weather.strength
                    : weather.kind == Kind::rain                ? -0.8f * weather.strength
                    : seasonOf(day, climate) == Season::winter  ? -0.08f
                                                                : -0.45f;
                depth = std::clamp(depth + change * (day == today ? part / 8.0f : 1.0f), 0.0f, kDeepSnow);
            }
        }
        return depth;
    }

    void updateLyingSnow()
    {
        _lyingSnow = snowDepth();
    }

    float lyingSnow()
    {
        return _lyingSnow;
    }

    uint8_t fallenAt(int32_t x, int32_t y)
    {
        if (_lyingSnow <= 0)
        {
            return 0;
        }
        // Not everywhere the same, or the whole country would change its look at once.
        const float here = (hashOf(x >> 5, y >> 5) & 0xFF) / 255.0f;
        return static_cast<uint8_t>(std::clamp(static_cast<int>((_lyingSnow - here * 1.6f) * 1.5f), 0, static_cast<int>(kFullyCovered)));
    }

    uint8_t snowShownOn(uint8_t ownCoverage, int32_t x, int32_t y, bool dotted)
    {
        if (_lyingSnow <= 0 || ownCoverage >= 5)
        {
            return ownCoverage;
        }
        const int sum = fallenAt(x, y) + fallenAt(x + 32, y) + fallenAt(x, y + 32) + fallenAt(x + 32, y + 32);
        return std::max<uint8_t>(ownCoverage, sum >= kFullyCovered * 2 + (dotted ? 3 : 0) ? 5 : dotted && sum >= kFullyCovered + 2 ? 4 : 0);
    }

    static uint8_t _wetRoads = 0;

    uint8_t wetRoads()
    {
        return _wetRoads;
    }

    bool updateWetRoads()
    {
        const auto weather = current();
        const auto wet = weather.kind == Kind::rain ? static_cast<uint8_t>(std::clamp(static_cast<int>(weather.strength * (kSoaked + 1)), 0, static_cast<int>(kSoaked))) : uint8_t{ 0 };
        return std::exchange(_wetRoads, wet) != wet;
    }

    uint8_t snowOnHouse(uint8_t ownCoverage, int32_t x, int32_t y)
    {
        const uint8_t own = ownCoverage >= 5 ? kFullyCovered : ownCoverage;
        if (_lyingSnow <= 0)
        {
            return own;
        }
        const int sum = fallenAt(x, y) + fallenAt(x + 32, y) + fallenAt(x, y + 32) + fallenAt(x + 32, y + 32);
        return std::max<uint8_t>(own, static_cast<uint8_t>((sum + 2) / 4));
    }

    struct Layer
    {
        int lane;     // one row of drops above each other per so many units of the screen
        int distance; // between two of them
        float speed;  // units per tick
        float wind;   // to the side per unit it falls
        int length;   // units; flakes: pixels across
        uint8_t share;
        uint8_t shareAtNight;
    };

    void draw(const Gfx::RenderTarget& rt, const State& weather)
    {
        if (weather.kind == Kind::none || rt.bits == nullptr || rt.zoomLevel != 0)
        {
            return;
        }
        // From far away to near: the near ones are longer, faster and clearer. Short and quick
        // (30.12.2026): long slow lines looked like faults in the picture.
        static constexpr Layer kRain[] = {
            { 7, 62, 11.0f, -0.16f, 4, 5, 2 },
            { 13, 90, 16.0f, -0.18f, 7, 8, 4 },
        };
        static constexpr Layer kSnow[] = {
            { 9, 34, 0.9f, -0.20f, 2, 11, 6 },
            { 17, 50, 1.5f, -0.30f, 3, 15, 10 },
        };
        const bool snow = weather.kind == Kind::snow;
        const int scale = rt.hd ? 2 : 1;
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const ptrdiff_t stride = pixW + rt.pitch;
        const float clock = static_cast<float>(Lights::displayTicks() % 100000u);
        const auto white = Colours::getShade(Colour::white, 9);
        const bool night = DayNight::currentStep() > 4;

        for (const auto& layer : snow ? kSnow : kRain)
        {
            const auto share = night ? layer.shareAtNight : layer.share;
            const float fallen = clock * layer.speed;
            // The wind carries drops in from the side, so the lanes start beside the picture. All in
            // places of the screen: the picture is painted in parts, and a drop goes over their borders.
            const float top = rt.y, bottom = rt.y + rt.height;
            const int reach = static_cast<int>(std::abs(layer.wind) * bottom) + 8;
            const int firstLane = (rt.x - 8) / layer.lane - 1;
            const int lastLane = (rt.x + rt.width + reach) / layer.lane + 1;
            for (int lane = firstLane; lane <= lastLane; lane++)
            {
                const int first = static_cast<int>(std::floor((top - fallen) / layer.distance)) - 2;
                const int last = static_cast<int>(std::floor((bottom - fallen) / layer.distance)) + 1;
                for (int k = first; k <= last; k++)
                {
                    const auto dice = hashOf(static_cast<uint32_t>(lane), static_cast<uint32_t>(k));
                    if (dice % 100 >= weather.strength * 100.0f)
                    {
                        continue;
                    }
                    const float y = fallen + (k + (dice >> 8 & 0xFF) / 256.0f) * layer.distance;
                    float x = (lane + (dice >> 16 & 0xFF) / 256.0f) * layer.lane + layer.wind * y;
                    if (snow)
                    {
                        x += 4.0f * std::sin(clock * 0.045f + (dice >> 24) * 0.0245f);
                    }
                    const int startX = static_cast<int>(std::floor((x - rt.x) * scale));
                    const int startY = static_cast<int>(std::floor((y - rt.y) * scale));
                    // No two drops are of the same length, and the tail of each is fainter.
                    const int rows = snow ? layer.length : std::max(2, layer.length * scale * static_cast<int>(70 + (dice >> 24) % 31) / 100);
                    const int across = snow ? layer.length : 1;
                    for (int row = std::max(0, -startY); row < rows && startY + row < pixH; row++)
                    {
                        const int left = startX + (snow ? 0 : static_cast<int>(std::lround(layer.wind * row)));
                        const auto strength = static_cast<uint8_t>(snow || row * 3 >= rows ? share : (share + 1) / 2);
                        for (int i = 0; i < across; i++)
                        {
                            if (left + i >= 0 && left + i < pixW)
                            {
                                auto& pixel = rt.bits[(startY + row) * stride + left + i];
                                pixel = DayNight::shineOn(white, pixel, strength);
                            }
                        }
                    }
                }
            }
        }
    }
}
