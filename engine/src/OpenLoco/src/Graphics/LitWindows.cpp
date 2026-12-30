#include "LitWindows.h"
#include "DayNight.h"
#include "Gfx.h"
#include "HdSprites.h"
#include "Remembered.h"
#include "Rows.h"
#include "RenderTarget.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace OpenLoco::LitWindows
{
    constexpr uint8_t kWindowColour = 58; // the darkest of the dull reds
    constexpr uint8_t kLastRed = 69;      // end of that ramp: a red crane has the colour in its shadows

    // Colours of light, four per kind of building: palette entries, not touched by the night.
    constexpr std::array<uint8_t, 16> kLight = {
        53, 52, 51, 43,    // warm yellow
        44, 43, 42, 20,    // pale, neon tubes
        236, 235, 186, 51, // homely amber
        52, 43, 239, 42,   // a bit of everything
    };

    // The new pictures of the sharp world have grey glass, a lighter glint and a curtain: the same
    // light, one step darker behind the curtain.
    constexpr std::array<uint8_t, 16> kCurtainLight = {
        51, 50, 49, 41,
        42, 41, 40, 18,
        50, 49, 185, 49,
        50, 41, 51, 40,
    };
    constexpr std::array<uint8_t, 6> kGlassColours = { 10, 11, 12, 13, 14, 15 };
    constexpr std::array<uint8_t, 5> kCurtainColours = { 16, 17, 18, 19, 20 };

    // Vehicles: a pane, and one that mirrors the sky by day; warm, then pale.
    constexpr std::array<uint8_t, 4> kVehicleLight = { 239, 44, 44, 45 };
    // What a dark pane looks like in the pictures of the vehicles.
    constexpr std::array<uint8_t, 5> kPaneColours = { 10, 11, 12, 13, 14 };

    struct WindowPixel
    {
        int16_t x;
        int16_t y;
        uint16_t window; // number of the window in this picture
    };

    struct Mask
    {
        std::vector<WindowPixel> pixels; // by rows
        uint16_t windows = 0;
    };

    // Colours of a flame at night: the tips, the middle, the hot root. By day the same pictures use a
    // few shades of each.
    constexpr std::array<uint8_t, 3> kFlameColours = { 174, 185, 55 };

    static int flameShade(uint8_t colour)
    {
        return colour >= 172 && colour <= 176 ? 0 : colour >= 182 && colour <= 188 ? 1 : colour >= 53 && colour <= 57 ? 2 : -1;
    }

    // The flames of the new pictures burn in colours of their own.
    static int newFlameShade(uint8_t colour)
    {
        return colour >= 181 && colour <= 183 ? 0 : colour >= 184 && colour <= 188 ? 1 : colour >= 236 && colour <= 243 ? 2 : -1;
    }

    struct FlameMask
    {
        std::vector<WindowPixel> pixels; // window: shade, 0..2
        std::vector<Flame> flames;       // pos: in the picture
    };

    static std::shared_mutex _mutex;
    static std::unordered_map<uint32_t, std::unique_ptr<Mask>> _masks;
    static std::unordered_map<uint32_t, std::unique_ptr<FlameMask>> _flameMasks;
    static std::unordered_map<uint32_t, std::unique_ptr<FlameMask>> _newFlames[2]; // twice as large, ordinary size
    static uint32_t _generation = 0;

    static uint8_t _step = 0;
    static uint32_t _clock = 0;

    static bool lightsOn()
    {
        return _step >= 3; // Lights::lightsOn
    }

    static uint32_t mix(uint32_t h)
    {
        h ^= h >> 16;
        h *= 0x7FEB352Du;
        h ^= h >> 15;
        h *= 0x846CA68Bu;
        return h ^ (h >> 16);
    }

    static std::unique_ptr<Mask> findWindows(const Gfx::G1Element& element)
    {
        auto mask = std::make_unique<Mask>();
        std::vector<uint8_t> image;
        Gfx::Hd::decodeImage(element, image);
        const int w = element.width;
        const int h = element.height;
        std::vector<bool> seen(image.size(), false);
        std::vector<int> patch;
        for (int start = 0; start < static_cast<int>(image.size()); start++)
        {
            if (seen[start] || image[start] != kWindowColour)
            {
                continue;
            }
            // One connected patch, its extent, and how much of its edge is red.
            patch.assign(1, start);
            seen[start] = true;
            int x0 = start % w, x1 = x0, y0 = start / w, y1 = y0;
            int edge = 0, redEdge = 0;
            for (size_t i = 0; i < patch.size(); i++)
            {
                const int px = patch[i] % w;
                const int py = patch[i] / w;
                x0 = std::min(x0, px);
                x1 = std::max(x1, px);
                y0 = std::min(y0, py);
                y1 = std::max(y1, py);
                const std::array<std::pair<int, int>, 4> next = { { { px - 1, py }, { px + 1, py }, { px, py - 1 }, { px, py + 1 } } };
                for (const auto& [nx, ny] : next)
                {
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                    {
                        continue;
                    }
                    const int at = ny * w + nx;
                    if (image[at] != kWindowColour)
                    {
                        edge++;
                        redEdge += image[at] > kWindowColour && image[at] <= kLastRed;
                    }
                    else if (!seen[at])
                    {
                        seen[at] = true;
                        patch.push_back(at);
                    }
                }
            }
            if (patch.size() < 2 || redEdge * 4 > edge)
            {
                continue;
            }
            // Window bands and glass fronts: panes of about a window's size.
            const int columns = x1 - x0 + 1 > 9 ? (x1 - x0 + 5) / 5 : 1;
            const int rows = y1 - y0 + 1 > 14 ? (y1 - y0 + 7) / 7 : 1;
            for (const int at : patch)
            {
                const int column = (at % w - x0) * columns / (x1 - x0 + 1);
                const int row = (at / w - y0) * rows / (y1 - y0 + 1);
                mask->pixels.push_back({ static_cast<int16_t>(at % w), static_cast<int16_t>(at / w), static_cast<uint16_t>(mask->windows + row * columns + column) });
            }
            mask->windows += columns * rows;
        }
        return mask;
    }

    static std::unique_ptr<FlameMask> findFlames(const Gfx::G1Element& element)
    {
        auto mask = std::make_unique<FlameMask>();
        std::vector<uint8_t> image;
        Gfx::Hd::decodeImage(element, image);
        const int w = element.width;
        const int h = element.height;
        std::vector<bool> seen(image.size(), false);
        std::vector<int> patch;
        for (int start = 0; start < static_cast<int>(image.size()); start++)
        {
            if (seen[start] || flameShade(image[start]) < 0)
            {
                continue;
            }
            // One connected patch: a flame has all three shades, a red crane or a yellow sign has not.
            patch.assign(1, start);
            seen[start] = true;
            std::array<int, 3> shades{};
            int sumX = 0, sumY = 0;
            for (size_t i = 0; i < patch.size(); i++)
            {
                const int px = patch[i] % w;
                const int py = patch[i] / w;
                shades[flameShade(image[patch[i]])]++;
                sumX += px;
                sumY += py;
                for (int ny = std::max(0, py - 1); ny <= std::min(h - 1, py + 1); ny++)
                {
                    for (int nx = std::max(0, px - 1); nx <= std::min(w - 1, px + 1); nx++)
                    {
                        const int at = ny * w + nx;
                        if (!seen[at] && flameShade(image[at]) >= 0)
                        {
                            seen[at] = true;
                            patch.push_back(at);
                        }
                    }
                }
            }
            if (shades[1] < 3 || shades[2] < 3)
            {
                continue;
            }
            const int size = static_cast<int>(patch.size());
            // In some pictures the red tip has come loose from the rest: without it the flame went dark for a moment.
            for (int at = 0; shades[0] < 4 && at < static_cast<int>(image.size()); at++)
            {
                const int y = at / w;
                if (flameShade(image[at]) == 0 && std::abs(at % w - sumX / size) <= 8 && y < sumY / size && y > sumY / size - 60)
                {
                    shades[0]++;
                }
            }
            if (shades[0] < 4)
            {
                continue;
            }
            mask->flames.push_back({ Ui::Point(sumX / size, sumY / size), size });
            for (const int at : patch)
            {
                mask->pixels.push_back({ static_cast<int16_t>(at % w), static_cast<int16_t>(at / w), static_cast<uint16_t>(flameShade(image[at])) });
            }
        }
        // Sparks that came loose above it.
        for (int at = 0; !mask->flames.empty() && at < static_cast<int>(image.size()); at++)
        {
            const int x = at % w, y = at / w;
            const bool above = std::any_of(mask->flames.begin(), mask->flames.end(), [&](const Flame& flame) { return std::abs(x - flame.pos.x) <= 8 && y < flame.pos.y && y > flame.pos.y - 60; });
            if (above && flameShade(image[at]) == 0)
            {
                mask->pixels.push_back({ static_cast<int16_t>(x), static_cast<int16_t>(y), 0 });
            }
        }
        return mask;
    }

    // A new picture has its flames in about the same place as the old one (its element: original), but in
    // another shape. A crane or a brick wall has some of these colours too: only what is near counts.
    static std::unique_ptr<FlameMask> findNewFlames(const Gfx::G1Element& element, const FlameMask& old, const Gfx::G1Element& original, int scale)
    {
        auto mask = std::make_unique<FlameMask>();
        std::vector<uint8_t> image;
        Gfx::Hd::decodeImage(element, image);
        const int w = element.width;
        for (int at = 0; at < static_cast<int>(image.size()); at++)
        {
            const int shade = newFlameShade(image[at]);
            if (shade < 0)
            {
                continue;
            }
            const int x = (at % w + element.xOffset) / scale - original.xOffset;
            const int y = (at / w + element.yOffset) / scale - original.yOffset;
            if (std::any_of(old.flames.begin(), old.flames.end(), [&](const Flame& flame) { return std::abs(x - flame.pos.x) <= 14 && std::abs(y - flame.pos.y) <= 60; }))
            {
                mask->pixels.push_back({ static_cast<int16_t>(at % w), static_cast<int16_t>(at / w), static_cast<uint16_t>(shade) });
            }
        }
        return mask;
    }

    template<typename T, typename Find>
    static const T* cached(std::unordered_map<uint32_t, std::unique_ptr<T>>& masks, uint32_t imageIndex, Find&& find, const Gfx::G1Element* (*pictureOf)(uint32_t))
    {
        const auto generation = Gfx::Hd::imagesGeneration();
        {
            std::shared_lock lock(_mutex);
            if (_generation == generation)
            {
                if (const auto it = masks.find(imageIndex); it != masks.end())
                {
                    return it->second.get();
                }
            }
        }
        std::unique_lock lock(_mutex);
        if (_generation != generation)
        {
            // Objects were (re)loaded: image numbers mean something else now.
            _masks.clear();
            _flameMasks.clear();
            _newFlames[0].clear();
            _newFlames[1].clear();
            _generation = generation;
        }
        auto& slot = masks[imageIndex];
        if (!slot)
        {
            const auto* element = pictureOf(imageIndex);
            slot = element != nullptr && element->offset != nullptr ? find(*element) : std::make_unique<T>();
        }
        return slot.get();
    }

    static const Mask* maskOf(uint32_t imageIndex)
    {
        thread_local Gfx::Hd::Remembered<uint32_t, const Mask*, 4096, Gfx::Hd::ImageHash> known;
        return known.get(imageIndex, [&] { return cached(_masks, imageIndex, findWindows, Gfx::Hd::shownElement); });
    }

    static const FlameMask* flamesOf(uint32_t imageIndex)
    {
        thread_local Gfx::Hd::Remembered<uint32_t, const FlameMask*, 1024, Gfx::Hd::ImageHash> known;
        return known.get(imageIndex, [&] { return cached(_flameMasks, imageIndex, findFlames, [](uint32_t image) -> const Gfx::G1Element* { return Gfx::getG1Element(image); }); });
    }

    // The same for the new picture that is shown instead. nullptr: there is none.
    static const FlameMask* newFlamesOf(uint32_t imageIndex, const FlameMask& old, bool sharp)
    {
        thread_local std::array<Gfx::Hd::Remembered<uint32_t, const FlameMask*, 1024, Gfx::Hd::ImageHash>, 2> known;
        return known[sharp ? 0 : 1].get(imageIndex, [&]() -> const FlameMask* {
            if (Gfx::Hd::newElement(imageIndex) == nullptr)
            {
                return nullptr;
            }
            const auto* original = Gfx::getG1Element(imageIndex);
            const auto find = [&](const Gfx::G1Element& element) { return findNewFlames(element, old, *original, sharp ? 2 : 1); };
            return cached(_newFlames[sharp ? 0 : 1], imageIndex, find, sharp ? Gfx::Hd::newElement : Gfx::Hd::shownElement);
        });
    }

    void forgetLand()
    {
        std::unique_lock lock(_mutex);
        std::erase_if(_masks, [](const auto& entry) { return Gfx::Hd::isLandImage(entry.first); });
        std::erase_if(_flameMasks, [](const auto& entry) { return Gfx::Hd::isLandImage(entry.first); });
        std::erase_if(_newFlames[0], [](const auto& entry) { return Gfx::Hd::isLandImage(entry.first); });
        std::erase_if(_newFlames[1], [](const auto& entry) { return Gfx::Hd::isLandImage(entry.first); });
    }

    void beginFrame(uint8_t darknessStep, uint32_t clock)
    {
        _step = darknessStep;
        _clock = clock;
    }

    void tag(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner, Use use)
    {
        // The new pictures of the sharp world come with their windows, each with its number. From
        // farther away the same pictures are drawn smaller (Hd::smallElement), with the same windows.
        const auto* known = Gfx::Hd::enabled() ? Gfx::Hd::lightMaskOf(imageIndex) : nullptr;
        const auto* mask = known == nullptr ? maskOf(imageIndex) : nullptr;
        if (known != nullptr ? known->panes.empty() : mask->pixels.empty())
        {
            return;
        }
        const auto* element = Gfx::Hd::shownElement(imageIndex);
        const int scale = tagRt.hd ? 2 : 1;
        const int zoom = tagRt.hd ? 0 : tagRt.zoomLevel;
        const int left = pos.x + element->xOffset - tagRt.x;
        const int top = pos.y + element->yOffset - tagRt.y;
        if (left >= tagRt.width || left + element->width <= 0 || top >= tagRt.height || top + element->height <= 0)
        {
            return;
        }

        // A house has its own share of lit rooms and its own colour of light; the storeys of a tower
        // use the same picture, so the height goes into the pattern as well. From dusk on one
        // window after the other goes on; later now and then one changes.
        const uint32_t house = mix(owner * 2654435761u ^ 0x5bd1e995u);
        const uint32_t place = mix(static_cast<uint32_t>(pos.x) * 73856093u ^ static_cast<uint32_t>(pos.y) * 19349663u ^ house);
        const uint32_t dusk = std::clamp((_step - 2) * 256 / 6, 0, 256);
        const uint32_t share = (use == Use::station ? 220u : 70u + house % 110u) * dusk / 256;
        const uint32_t kind = use == Use::station ? 1 : (house >> 8) % 4;
        const auto lightOf = [&](uint16_t window) -> uint8_t {
            // The cabin of a glass lift is always lit. It rides up and down, so a pattern made
            // from its place would make it flicker.
            if (window == kAlwaysLitWindow)
            {
                return dusk > 0 ? static_cast<uint8_t>(kFirstHouseTag + kind * 4 + (house >> 20) % 4) : 0;
            }
            const uint32_t h = mix(place + window * 2246822519u);
            const uint32_t evening = (_clock + (h & 8191u)) >> 13;
            const uint32_t now = mix(h ^ evening * 3266489917u);
            return (now & 255u) < share ? static_cast<uint8_t>(kFirstHouseTag + kind * 4 + (h >> 20) % 4) : 0;
        };

        const int pixW = tagRt.pixelWidth();
        const int pixH = tagRt.pixelHeight();
        const int stride = pixW + tagRt.pitch;
        const int skip = (1 << zoom) - 1;
        int lastWindow = -1;
        uint8_t light = 0;
        if (known != nullptr)
        {
            // One pixel of the target is 1 << small pixels of the sharp picture wide: the first of them counts.
            const int small = tagRt.hd ? 0 : zoom + 1;
            const int between = (1 << small) - 1;
            const int originX = (pos.x - tagRt.x) * 2, originY = (pos.y - tagRt.y) * 2;
            for (const auto& run : known->panes)
            {
                // Most of them lie between two rows or beside this part of the view: that first.
                const int row = originY + run.y;
                const int py = row >> small;
                if ((row & between) != 0 || py < 0 || py >= pixH)
                {
                    continue;
                }
                const int first = originX + run.x;
                const int begin = std::max(0, (first + between) >> small);
                const int end = std::min(pixW, (first + run.length + between) >> small);
                if (begin >= end)
                {
                    continue;
                }
                if (run.shade != lastWindow)
                {
                    lastWindow = run.shade;
                    light = lightOf(run.shade);
                }
                if (light == 0)
                {
                    continue;
                }
                for (int px = begin; px < end; px++)
                {
                    auto& target = tagRt.bits[py * stride + px];
                    if (target == owner)
                    {
                        target = light;
                    }
                }
            }
            return;
        }
        for (const auto& pixel : mask->pixels)
        {
            const int x = left + pixel.x;
            const int y = top + pixel.y;
            if (x < 0 || y < 0 || x >= tagRt.width || y >= tagRt.height || (x & skip) != 0 || (y & skip) != 0)
            {
                continue;
            }
            if (pixel.window != lastWindow)
            {
                lastWindow = pixel.window;
                light = lightOf(pixel.window);
            }
            if (light == 0)
            {
                continue;
            }
            for (int row = 0; row < scale; row++)
            {
                const int py = (y >> zoom) * scale + row;
                for (int column = 0; column < scale; column++)
                {
                    const int px = (x >> zoom) * scale + column;
                    if (px < pixW && py < pixH)
                    {
                        auto& target = tagRt.bits[py * stride + px];
                        // Only where the picture itself was drawn (zoomed out the rows can differ).
                        if (target == owner)
                        {
                            target = light;
                        }
                    }
                }
            }
        }
    }

    std::vector<Flame> tagFlames(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner)
    {
        const auto* mask = lightsOn() ? flamesOf(imageIndex) : nullptr;
        if (mask == nullptr || mask->flames.empty())
        {
            return {};
        }
        const auto* element = Gfx::getG1Element(imageIndex);
        const int left = pos.x + element->xOffset;
        const int top = pos.y + element->yOffset;
        auto flames = mask->flames;
        for (auto& flame : flames)
        {
            flame.pos += Ui::Point(left, top);
        }
        const int scale = tagRt.hd ? 2 : 1;
        const int zoom = tagRt.hd ? 0 : tagRt.zoomLevel;
        const int skip = (1 << zoom) - 1;
        const int pixW = tagRt.pixelWidth();
        const int pixH = tagRt.pixelHeight();
        const int stride = pixW + tagRt.pitch;
        if (const auto* shown = newFlamesOf(imageIndex, *mask, tagRt.hd); shown != nullptr)
        {
            const auto* picture = tagRt.hd ? Gfx::Hd::newElement(imageIndex) : Gfx::Hd::shownElement(imageIndex);
            for (const auto& pixel : shown->pixels)
            {
                const int x = (pos.x - tagRt.x) * scale + picture->xOffset + pixel.x;
                const int y = (pos.y - tagRt.y) * scale + picture->yOffset + pixel.y;
                const int px = x >> zoom;
                const int py = y >> zoom;
                if (x >= 0 && y >= 0 && (x & skip) == 0 && (y & skip) == 0 && px < pixW && py < pixH && tagRt.bits[py * stride + px] == owner)
                {
                    tagRt.bits[py * stride + px] = static_cast<uint8_t>(kFirstFlameTag + pixel.window);
                }
            }
            return flames;
        }
        for (const auto& pixel : mask->pixels)
        {
            const int x = left + pixel.x - tagRt.x;
            const int y = top + pixel.y - tagRt.y;
            if (x < 0 || y < 0 || (x & skip) != 0 || (y & skip) != 0)
            {
                continue;
            }
            for (int i = 0; i < scale * scale; i++)
            {
                const int px = (x >> zoom) * scale + i % scale;
                const int py = (y >> zoom) * scale + i / scale;
                if (px < pixW && py < pixH && tagRt.bits[py * stride + px] == owner)
                {
                    tagRt.bits[py * stride + px] = static_cast<uint8_t>(kFirstFlameTag + pixel.window);
                }
            }
        }
        return flames;
    }

    void tagSign(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t background, uint8_t owner)
    {
        const auto* sign = lightsOn() && tagRt.hd ? Gfx::Hd::hdElement(imageIndex) : nullptr;
        if (sign == nullptr)
        {
            return;
        }
        const int stride = tagRt.pixelWidth() + tagRt.pitch;
        const int left = (pos.x - tagRt.x) * 2 + sign->xOffset;
        const int top = (pos.y - tagRt.y) * 2 + sign->yOffset;
        for (int row = std::max(0, -top); row < std::min<int>(sign->height, tagRt.pixelHeight() - top); row++)
        {
            for (int column = std::max(0, -left); column < std::min<int>(sign->width, tagRt.pixelWidth() - left); column++)
            {
                const auto colour = sign->offset[row * sign->width + column];
                auto& tag = tagRt.bits[(top + row) * stride + left + column];
                if (colour != 0 && colour != background && tag == owner)
                {
                    tag = kSignTag;
                }
            }
        }
    }

    void tagVehicle(const Gfx::RenderTarget& tagRt, const Ui::Point& pos, uint32_t imageIndex, uint8_t owner, Tone tone)
    {
        if (!lightsOn())
        {
            return;
        }
        const auto* mask = Gfx::Hd::lightMaskOf(imageIndex);
        if (mask == nullptr || mask->panes.empty())
        {
            return;
        }
        const int pixW = tagRt.pixelWidth();
        const int pixH = tagRt.pixelHeight();
        const int stride = pixW + tagRt.pitch;
        const auto first = static_cast<uint8_t>(kFirstVehicleTag + static_cast<uint8_t>(tone) * 2);
        const auto put = [&](int x, int y, uint8_t shade) {
            // Only where the picture itself was drawn: the original can differ from the new one.
            if (x >= 0 && y >= 0 && x < pixW && y < pixH && tagRt.bits[y * stride + x] == owner)
            {
                tagRt.bits[y * stride + x] = first + (shade != 0 ? 1 : 0);
            }
        };
        if (tagRt.hd)
        {
            const int left = (pos.x - tagRt.x) * 2;
            const int top = (pos.y - tagRt.y) * 2;
            for (const auto& run : mask->panes)
            {
                for (int i = 0; i < run.length; i++)
                {
                    put(left + run.x + i, top + run.y, run.shade);
                }
            }
            return;
        }
        // Drawn small: every second pixel, or every fourth and so on when zoomed out.
        const int step = 2 << tagRt.zoomLevel;
        for (const auto& run : mask->panes)
        {
            const int y = (pos.y - tagRt.y) * 2 + run.y;
            if ((y & (step - 1)) != 0)
            {
                continue;
            }
            for (int i = 0; i < run.length; i++)
            {
                const int x = (pos.x - tagRt.x) * 2 + run.x + i;
                if ((x & (step - 1)) == 0)
                {
                    put(x / step, y / step, run.shade);
                }
            }
        }
    }

    uint8_t lightOf(uint8_t tag)
    {
        if (tag >= kFirstHouseTag)
        {
            return kLight[tag - kFirstHouseTag];
        }
        if (tag >= kFirstFlameTag)
        {
            return tag < kFirstFlameTag + kFlameColours.size() ? kFlameColours[tag - kFirstFlameTag] : 0;
        }
        return tag >= kFirstVehicleTag ? kVehicleLight[(tag - kFirstVehicleTag) % kVehicleLight.size()] : 0;
    }

    void paintRows(uint8_t* allPixels, const uint8_t* allTags, size_t stride, int count, int rows)
    {
        // Smoke in front does not reach the tag buffer: only what still has the colour of a dark
        // window at night is one.
        const auto dark = DayNight::nightColour(kWindowColour);
        std::array<uint8_t, 256> signLight{}; // the figures of a destination board keep their colours
        std::for_each(Gfx::Hd::kSignShades.begin() + 1, Gfx::Hd::kSignShades.end(), [&](uint8_t shade) { signLight[DayNight::nightColour(shade)] = shade; });
        std::array<uint8_t, 256> flameLight{}; // so do new flames, all their shades
        for (int colour = 0; colour < 256; colour++)
        {
            if (newFlameShade(static_cast<uint8_t>(colour)) >= 0)
            {
                flameLight[DayNight::nightColour(static_cast<uint8_t>(colour))] = static_cast<uint8_t>(colour);
            }
        }
        std::array<uint8_t, kPaneColours.size()> darkPane;
        std::transform(kPaneColours.begin(), kPaneColours.end(), darkPane.begin(), DayNight::nightColour);
        std::array<uint8_t, kGlassColours.size()> glass;
        std::transform(kGlassColours.begin(), kGlassColours.end(), glass.begin(), DayNight::nightColour);
        std::array<uint8_t, kCurtainColours.size()> curtain;
        std::transform(kCurtainColours.begin(), kCurtainColours.end(), curtain.begin(), DayNight::nightColour);
        Gfx::forRows(rows, count, [&](int y) {
            auto* pixels = allPixels + y * stride;
            const auto* tags = allTags + y * stride;
            int x = 0;
            while (x < count)
            {
                // Eight pixels at a time while there is no window among them.
                if (x + 8 <= count)
                {
                    uint64_t eight;
                    std::memcpy(&eight, tags + x, 8);
                    const uint64_t rest = ~eight & 0xE0E0E0E0E0E0E0E0ull; // zero in a byte: 224 or more
                    if (((rest - 0x0101010101010101ull) & ~rest & 0x8080808080808080ull) == 0)
                    {
                        x += 8;
                        continue;
                    }
                }
                const int end = std::min(count, x + 8);
                for (; x < end; x++)
                {
                    if (tags[x] >= kFirstHouseTag)
                    {
                        if (pixels[x] == dark || std::find(glass.begin(), glass.end(), pixels[x]) != glass.end())
                        {
                            pixels[x] = kLight[tags[x] - kFirstHouseTag];
                        }
                        else if (std::find(curtain.begin(), curtain.end(), pixels[x]) != curtain.end())
                        {
                            pixels[x] = kCurtainLight[tags[x] - kFirstHouseTag];
                        }
                    }
                    else if (tags[x] >= kFirstFlameTag)
                    {
                        if (tags[x] < kFirstFlameTag + kFlameColours.size())
                        {
                            pixels[x] = flameLight[pixels[x]] != 0 ? flameLight[pixels[x]] : kFlameColours[tags[x] - kFirstFlameTag];
                        }
                        else if (signLight[pixels[x]] != 0)
                        {
                            pixels[x] = signLight[pixels[x]];
                        }
                    }
                    else if (tags[x] >= kFirstVehicleTag && std::find(darkPane.begin(), darkPane.end(), pixels[x]) != darkPane.end())
                    {
                        pixels[x] = kVehicleLight[(tags[x] - kFirstVehicleTag) % kVehicleLight.size()];
                    }
                }
            }
        });
    }
}
