#include "DayNight.h"
#include "Config.h"
#include "Date.h"
#include "Gfx.h"
#include "RenderTarget.h"
#include "Rows.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include "Weather.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>
#include <vector>

namespace OpenLoco::DayNight
{
    // The game's own colours; 0-9 and 246-255 are reserved (transparency, text remaps).
    static constexpr int kFirstColour = 10;
    static constexpr int kLastColour = 245;

    // How the daylight looks at the moment (28.12.2026: the glow of evening and morning).
    struct Look
    {
        uint8_t step = 0;    // darkness, 0..kSteps
        uint8_t glow = 0;    // warmth of the low sun, 0..kGlowSteps
        bool morning = false; // its colour: rosy in the morning, golden in the evening
        uint8_t clouds = 0;   // rain or snow: the world gets paler, 0..kCloudSteps
        bool snow = false;

        bool operator==(const Look&) const = default;
        bool isPlainDay() const { return step == 0 && glow == 0 && clouds == 0; }
    };
    static constexpr uint8_t kGlowSteps = 6;
    static constexpr uint8_t kCloudSteps = 4;

    static std::array<uint8_t, 256> _map{};
    static std::optional<Look> _mapLook;
    // Lit versions of the current map, one per light level (Lights.h). Rebuilt when the look
    // changes, which happens a few times per game day at most.
    static std::array<std::array<uint8_t, 256>, kLightLevels * kLightTints + 1> _litMaps{};
    static std::optional<Look> _litMapsLook;

    static bool isGreen(float r, float g, float b)
    {
        return g > r + 6.0f && g > b + 6.0f;
    }

    // Dry grass and moss: as much red as green, and little blue.
    static bool isOlive(float r, float g, float b)
    {
        return g >= r - 4 && g > b + 24;
    }

    enum class Avoid : uint8_t
    {
        none,
        green, // and purple
        blue,
        violet,
        greenAndViolet,
        allButGreen, // for what is green by day
        brown,       // for olive
    };

    // Lilac and lavender: more blue than green, and not less red.
    static bool isViolet(float r, float g, float b)
    {
        return b > g + 12 && r > g - 12;
    }

    static uint8_t nearestColour(float r, float g, float b, Avoid avoid = Avoid::none)
    {
        const auto palette = Gfx::getRgbaPalette();
        int best = kFirstColour;
        float bestDistance = std::numeric_limits<float>::max();
        for (int j = kFirstColour; j <= kLastColour; j++)
        {
            const auto& d = palette[j];
            if (avoid == Avoid::green && (isGreen(d.r, d.g, d.b) || (d.b > d.g + 6 && d.r > d.g + 6)))
            {
                continue;
            }
            if (avoid == Avoid::blue && d.b > d.r * 0.75f)
            {
                continue;
            }
            if ((avoid == Avoid::violet || avoid == Avoid::greenAndViolet) && isViolet(d.r, d.g, d.b))
            {
                continue;
            }
            if (avoid == Avoid::greenAndViolet && (isGreen(d.r, d.g, d.b) || (d.b > d.g + 6 && d.r > d.g + 6)))
            {
                continue;
            }
            if (avoid == Avoid::allButGreen && (d.r > d.g - 2 || d.b > d.g + 4))
            {
                continue;
            }
            if (avoid == Avoid::brown && (d.r > d.g + 4 || d.b > d.g + 4))
            {
                continue;
            }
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

    // The same for daylight in another mood: there the hue counts more than the brightness. With the
    // plain distance a cream wall in the evening sun became bright orange, a meadow got red specks.
    static uint8_t nearestHue(float r, float g, float b, Avoid avoid)
    {
        const auto palette = Gfx::getRgbaPalette();
        int best = kFirstColour;
        float bestDistance = std::numeric_limits<float>::max();
        for (int j = kFirstColour; j <= kLastColour; j++)
        {
            const auto& d = palette[j];
            if ((avoid == Avoid::green || avoid == Avoid::greenAndViolet) && isGreen(d.r, d.g, d.b))
            {
                continue;
            }
            if ((avoid == Avoid::violet || avoid == Avoid::greenAndViolet) && isViolet(d.r, d.g, d.b))
            {
                continue;
            }
            // The low sun may turn a meadow olive, but not brown.
            if (avoid == Avoid::allButGreen && (d.r > d.g + 4 || d.b > d.g - 2))
            {
                continue;
            }
            if (avoid == Avoid::brown && d.r > d.g + 12)
            {
                continue;
            }
            const float dr = d.r - r;
            const float dg = d.g - g;
            const float db = d.b - b;
            const float light = 0.3f * dr + 0.6f * dg + 0.1f * db;
            const float distance = 4 * light * light + 4 * (dr - dg) * (dr - dg) + 2 * (dg - db) * (dg - db);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = j;
            }
        }
        return static_cast<uint8_t>(best);
    }

    uint8_t closestColour(float r, float g, float b)
    {
        return nearestHue(r, g, b, Avoid::none);
    }

    // Light of an incandescent lamp: the day colour, tinted warm, blended into the night
    // colour. At the full level it is 85 % lamp light - never brighter than the day.
    // The palette has no colours between its blue-grey tarmac and warm brown: the nearest one was a
    // green, so street lamps lit the road olive. Green is now only allowed on what is green by day.
    // Red and green light add to the night colour instead of replacing it.
    static void buildLitMaps(const Look& look)
    {
        const auto palette = Gfx::getRgbaPalette();
        for (int index = 0; index <= kLightLevels * kLightTints; index++)
        {
            auto& map = _litMaps[index];
            const int tint = index == 0 ? 0 : (index - 1) / kLightLevels;
            const int level = index - tint * kLightLevels;
            const float a = 0.85f * level / kLightLevels;
            for (int i = 0; i < 256; i++)
            {
                if (level == 0 || i < kFirstColour || i > kLastColour)
                {
                    map[i] = _map[i];
                    continue;
                }
                const auto& day = palette[i];
                const auto& night = palette[_map[i]];
                const float grey = (day.r + day.g + day.b) / 3.0f;
                const float fade = 1.0f - 0.7f * a;
                if (tint == 1)
                {
                    const float r = night.r + (day.r * 0.4f + grey * 0.4f + 20.0f) * a * 0.75f;
                    map[i] = nearestColour(r, night.g * fade, night.b * fade, a > 0.3f ? Avoid::blue : Avoid::none);
                }
                else if (tint == 2)
                {
                    const float g = night.g + (day.g * 0.4f + grey * 0.4f + 20.0f) * a * 0.75f;
                    map[i] = nearestColour(night.r * fade, g, night.b * fade);
                }
                else
                {
                    const bool white = tint == 3;
                    if (tint == 4)
                    {
                        // Brighter than the day on dark ground: the day colour of asphalt is so
                        // dark that a beam in it could hardly be seen. Bright sand only gets its day colour.
                        const float more = std::clamp(1.3f - grey / 150.0f, 0.0f, 1.0f);
                        map[i] = nearestColour(
                            night.r * (1.0f - a) + std::min(255.0f, day.r * (0.95f + 0.2f * more) + 48.0f * more) * a,
                            night.g * (1.0f - a) + std::min(255.0f, day.g * (0.95f + 0.2f * more) + 44.0f * more) * a,
                            night.b * (1.0f - a) + std::min(255.0f, day.b * 0.95f + 28.0f * more) * a,
                            isGreen(day.r, day.g, day.b) ? Avoid::none : Avoid::green);
                        continue;
                    }
                    if (tint == 5)
                    {
                        // Firelight has next to no blue and little green: grass in it is brown, not olive.
                        const float r = std::min(255.0f, (day.r * 0.5f + grey * 0.5f) * 1.35f + 34.0f);
                        const float g = (day.g * 0.4f + grey * 0.6f) * 0.80f + 10.0f;
                        const float b = (day.b * 0.5f + grey * 0.5f) * 0.42f;
                        map[i] = nearestColour(night.r * (1.0f - a) + r * a, night.g * (1.0f - a) + g * a, night.b * (1.0f - a) + b * a, a > 0.15f ? Avoid::green : Avoid::none);
                        continue;
                    }
                    const float litR = white ? day.r : std::min(255.0f, (day.r * 0.75f + grey * 0.25f) * 1.35f + 20.0f);
                    const float litG = white ? day.g : std::min(255.0f, (day.g * 0.75f + grey * 0.25f) * 1.1f + 14.0f);
                    const float litB = white ? day.b * 0.92f : (day.b * 0.75f + grey * 0.25f) * 0.65f + 4.0f;
                    map[i] = nearestColour(
                        night.r * (1.0f - a) + litR * a,
                        night.g * (1.0f - a) + litG * a,
                        night.b * (1.0f - a) + litB * a,
                        isGreen(day.r, day.g, day.b) ? Avoid::none : Avoid::green);
                }
            }
        }
        _litMapsLook = look;
    }

    // Any colour of the game under this light. The palette only changes for the intro, so a table
    // stays right for as long as the look does.
    static void buildMap(const Look& look)
    {
        const auto palette = Gfx::getRgbaPalette();
        const float t = static_cast<float>(look.step) / kSteps;
        const float clouds = static_cast<float>(look.clouds) / kCloudSteps;
        // No sunset behind the clouds.
        const float glow = static_cast<float>(look.glow) / kGlowSteps * (1.0f - 0.8f * clouds);
        const float pale = (look.snow ? 0.35f : 0.42f) * clouds;
        // The night is dark enough without them.
        const float shade = 1.0f - (look.snow ? 0.04f : 0.22f) * clouds * (1.0f - 0.85f * t);
        // Night keeps a bit less than half of the light, shifted towards blue.
        const float f = 1.0f - 0.55f * t;
        // The low sun: golden in the evening, a paler rose in the morning. It only takes the blue
        // out and adds a little red - more, and the green of the meadows turned to mud.
        const float glowR = 0.13f;
        const float glowG = look.morning ? -0.08f : -0.03f;
        const float glowB = look.morning ? -0.10f : -0.26f;
        const float cold = 1.0f - 0.7f * glow; // dusk is not blue while the sun still glows
        for (int i = 0; i < 256; i++)
        {
            if (look.isPlainDay() || i < kFirstColour || i > kLastColour)
            {
                _map[i] = static_cast<uint8_t>(i);
                continue;
            }
            const auto& c = palette[i];
            const float grey = (c.r + c.g + c.b) / 3.0f;
            const float dayR = (c.r + (grey - c.r) * pale) * shade;
            const float dayG = (c.g + (grey - c.g) * pale) * shade;
            const float dayB = (c.b + (grey * 1.05f - c.b) * pale) * shade;
            const float r = std::min(255.0f, dayR * f * (1.0f - 0.30f * t * cold) * (1.0f + glowR * glow));
            const float g = dayG * f * (1.0f - 0.18f * t * cold) * (1.0f + glowG * glow);
            const float b = std::min(255.0f, dayB * f * (1.0f + 0.20f * t * cold) * (1.0f + glowB * glow));
            // In the dark there are too few colours to be choosy about the hue. But white and grey must not
            // turn violet, the closest there is: snow on the roofs made whole towns violet (28.12.2026).
            // The same goes for the blue-green of water: the fountains were full of purple.
            // At dusk snow still did, dark trees went rust red and meadows brown (29.12.2026), so what is green
            // by day stays green now, and white and grey never turn violet, whatever the hour.
            // Without blue the grey of the roads is closest to a green: only what is green by day may be.
            const bool isGrey = std::max({ c.r, c.g, c.b }) - std::min({ c.r, c.g, c.b }) < 40 || (c.b > c.r && c.g + 12 > c.b);
            auto avoid = isGrey ? Avoid::violet : Avoid::none;
            if (isGreen(c.r, c.g, c.b))
            {
                avoid = Avoid::allButGreen;
            }
            else if (isOlive(c.r, c.g, c.b))
            {
                avoid = Avoid::brown;
            }
            else if (look.glow > 0)
            {
                avoid = isGrey ? Avoid::greenAndViolet : Avoid::green;
            }
            _map[i] = look.step < 4 ? nearestHue(r, g, b, avoid) : nearestColour(r, g, b, avoid);
        }
        _mapLook = look;
    }

    // Position in the cycle, 0..1: day, evening, night, morning.
    static Look lookAt(float phase)
    {
        // The sun turns warm shortly before it gets dark, and has not quite lost that when the
        // day has come back.
        constexpr float kEvening = 0.45f, kNight = 0.55f, kMorning = 0.90f, kTwilight = 0.10f, kGolden = 0.04f;
        const auto rise = [](float x) { return std::clamp(x, 0.0f, 1.0f); };
        const auto make = [&](float dark, float sinceGolden, bool morning) {
            // Full glow while it is still light, gone well before the night is black.
            const float glow = std::min(rise(sinceGolden), rise((0.85f - dark) / 0.55f));
            return Look{ static_cast<uint8_t>(std::lround(dark * kSteps)), static_cast<uint8_t>(std::lround(glow * kGlowSteps)), morning };
        };
        if (phase < kGolden)
        {
            return make(0.0f, 1.0f - phase / kGolden, true);
        }
        if (phase < kEvening)
        {
            return make(0.0f, (phase - (kEvening - kGolden)) / kGolden, false);
        }
        if (phase < kNight)
        {
            return make((phase - kEvening) / kTwilight, 1.0f, false);
        }
        if (phase < kMorning)
        {
            return Look{ kSteps, 0, false };
        }
        return make(1.0f - (phase - kMorning) / kTwilight, 1.0f, true);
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

    // OPENLOCO_FORCE_PHASE=<0..1>: fixes the time of day instead (0.44 sunset, 0.5 dusk, 0.97 sunrise).
    static std::optional<float> forcedPhase()
    {
        static const std::optional<float> forced = []() -> std::optional<float> {
            const char* value = std::getenv("OPENLOCO_FORCE_PHASE");
            if (value == nullptr || value[0] == 0)
            {
                return std::nullopt;
            }
            return std::clamp(static_cast<float>(std::atof(value)), 0.0f, 1.0f);
        }();
        return forced;
    }

    static Look clearLook()
    {
        if (!SceneManager::isTitleMode())
        {
            if (const auto phase = forcedPhase())
            {
                return lookAt(*phase);
            }
            if (const auto step = forcedStep())
            {
                return Look{ *step, 0, false };
            }
        }
        const auto& config = Config::get();
        if (!config.dayNight || SceneManager::isTitleMode() || SceneManager::isEditorMode())
        {
            return Look{};
        }
        const uint32_t cycleDays = std::max<int32_t>(1, config.dayNightCycleDays);
        return lookAt((static_cast<float>(getCurrentDay() % cycleDays) + getDayProgression() / 65536.0f) / cycleDays);
    }

    static Look currentLook()
    {
        auto look = clearLook();
        const auto weather = Weather::current();
        look.clouds = weather.kind == Weather::Kind::none ? 0 : static_cast<uint8_t>(std::lround(weather.strength * kCloudSteps));
        look.snow = look.clouds > 0 && weather.kind == Weather::Kind::snow;
        return look;
    }

    uint8_t currentStep()
    {
        return clearLook().step;
    }

    bool isPlainDay()
    {
        return currentLook().isPlainDay();
    }

    uint8_t nightColour(uint8_t index)
    {
        if (const auto look = currentLook(); _mapLook != look)
        {
            buildMap(look);
        }
        return _map[index];
    }

    void apply(const Gfx::RenderTarget& rt, const uint8_t* lightMap)
    {
        const auto look = currentLook();
        if (look.isPlainDay() || rt.bits == nullptr || rt.zoomLevel != 0)
        {
            return;
        }
        if (_mapLook != look)
        {
            buildMap(look);
        }
        const auto& map = _map;
        if (lightMap != nullptr && _litMapsLook != look)
        {
            buildLitMaps(look);
        }
        // v5.0: in the sharp world (rt.hd) the buffer has twice the pixels in each direction.
        const int pixW = rt.pixelWidth();
        const int pixH = rt.pixelHeight();
        const size_t stride = static_cast<size_t>(pixW + rt.pitch);
        Gfx::forRows(pixH, pixW, [&](int y) {
            uint8_t* row = rt.bits + y * stride;
            if (lightMap == nullptr)
            {
                for (int x = 0; x < pixW; x++)
                {
                    row[x] = map[row[x]];
                }
                return;
            }
            const uint8_t* lit = lightMap + static_cast<size_t>(y) * pixW;
            for (int x = 0; x < pixW; x++)
            {
                row[x] = lit[x] == 0 ? map[row[x]] : _litMaps[lit[x]][row[x]];
            }
        });
    }

    uint8_t shineOn(uint8_t light, uint8_t surface, uint8_t share)
    {
        // Few pairs ever occur (lights over water), so they are worked out when first needed.
        static std::vector<uint8_t> known(size_t{ 256 } * 256 * 17, 0);
        auto& entry = known[(static_cast<size_t>(std::min<uint8_t>(share, 16)) * 256 + light) * 256 + surface];
        if (entry == 0)
        {
            const auto palette = Gfx::getRgbaPalette();
            const auto& a = palette[light];
            const auto& b = palette[surface];
            const float w = std::min<uint8_t>(share, 16) / 16.0f;
            // Added, not mixed: warm light half mixed with blue water is a dirty green.
            const float rest = 1.0f - 0.7f * w;
            const auto sum = [&](uint8_t shine, uint8_t below) { return std::min(255.0f, shine * w + below * rest); };
            entry = nearestColour(sum(a.r, b.r), sum(a.g, b.g), sum(a.b, b.b) * (isGreen(a.r, a.g, a.b) || a.b > a.r ? 1.0f : 1.0f - 0.35f * w), isGreen(a.r, a.g, a.b) ? Avoid::none : Avoid::green);
        }
        return entry;
    }

    void update()
    {
        static Look last;
        if (const auto look = currentLook(); look != last)
        {
            last = look;
            Gfx::invalidateScreen();
        }
    }
}
