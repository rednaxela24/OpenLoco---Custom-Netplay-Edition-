#include "Graphics/SoftSmoke.h"
#include "Graphics/DayNight.h"
#include "Graphics/Gfx.h"
#include "Graphics/HdSprites.h"
#include "Graphics/ImageId.h"
#include "Graphics/RenderTarget.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace OpenLoco::Gfx::SoftSmoke
{
    // The smoke images only use the greys 16 to 21 (dark to light).
    constexpr uint8_t kFirstGrey = 10;
    constexpr uint8_t kLastGrey = 21;
    constexpr int kShades = 10;
    constexpr int kOpacities = 24;
    constexpr int kMargin = 4;            // HD pixels the soft edge may reach beyond the image
    constexpr float kMostOpaque = 0.86f; // of the thickest smoke

    struct Puff
    {
        int width = 0;
        int height = 0;
        int x = 0;
        int y = 0;
        std::vector<uint8_t> pixels; // 0 = nothing, else 1 + shade * kOpacities + opacity
    };
    static_assert(kShades * kOpacities < 256);

    static std::shared_mutex _mutex;
    static uint32_t _generation = 0;
    static std::unordered_map<uint32_t, std::unique_ptr<Puff>> _puffs; // nullptr: no smoke
    // What this kind of smoke makes of each colour behind it.
    static std::vector<std::array<uint8_t, 256>> _mixed;

    static void mixColours()
    {
        const auto palette = getRgbaPalette();
        _mixed.resize(1 + kShades * kOpacities);
        for (int shade = 0; shade < kShades; shade++)
        {
            const auto& smoke = palette[kLastGrey - kShades + 1 + shade];
            for (int opacity = 0; opacity < kOpacities; opacity++)
            {
                const float a = kMostOpaque * static_cast<float>(opacity + 1) / kOpacities;
                auto& row = _mixed[1 + shade * kOpacities + opacity];
                for (int under = 0; under < 256; under++)
                {
                    const auto& c = palette[under];
                    row[under] = DayNight::closestColour(c.r + (smoke.r - c.r) * a, c.g + (smoke.g - c.g) * a, c.b + (smoke.b - c.b) * a);
                }
            }
        }
    }

    static void blur(std::vector<float>& picture, int width, int height, float sigma)
    {
        const int reach = static_cast<int>(std::ceil(sigma * 2.5f));
        std::vector<float> weights(reach + 1);
        float sum = 0;
        for (int i = 0; i <= reach; i++)
        {
            weights[i] = std::exp(-0.5f * i * i / (sigma * sigma));
            sum += weights[i] * (i == 0 ? 1 : 2);
        }
        std::vector<float> across(picture.size());
        const auto pass = [&](const std::vector<float>& from, std::vector<float>& to, int dx, int dy) {
            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    float value = 0;
                    for (int i = -reach; i <= reach; i++)
                    {
                        const int sx = x + i * dx;
                        const int sy = y + i * dy;
                        if (sx >= 0 && sx < width && sy >= 0 && sy < height)
                        {
                            value += from[sy * width + sx] * weights[std::abs(i)];
                        }
                    }
                    to[y * width + x] = value / sum;
                }
            }
        };
        pass(picture, across, 1, 0);
        pass(across, picture, 0, 1);
    }

    static std::unique_ptr<Puff> makePuff(uint32_t imageIndex, bool isExhaust)
    {
        const auto* element = getG1Element(imageIndex);
        if (element == nullptr || element->width <= 0 || element->height <= 0 || element->width > 128 || element->height > 128)
        {
            return nullptr;
        }
        std::vector<uint8_t> original;
        Hd::decodeImage(*element, original);
        auto puff = std::make_unique<Puff>();
        puff->width = element->width * 2 + 2 * kMargin;
        puff->height = element->height * 2 + 2 * kMargin;
        puff->x = element->xOffset * 2 - kMargin;
        puff->y = element->yOffset * 2 - kMargin;
        const size_t count = static_cast<size_t>(puff->width) * puff->height;
        std::vector<float> density(count);
        std::vector<float> weight(count);
        std::vector<float> light(count);
        for (int y = 0; y < element->height * 2; y++)
        {
            for (int x = 0; x < element->width * 2; x++)
            {
                const auto colour = original[(y / 2) * element->width + x / 2];
                if (colour == 0)
                {
                    continue;
                }
                if (colour < kFirstGrey || colour > kLastGrey)
                {
                    return nullptr;
                }
                const auto at = static_cast<size_t>(y + kMargin) * puff->width + x + kMargin;
                density[at] = 1;
                weight[at] = 1;
                light[at] = colour;
            }
        }
        // The outline very soft, the billows inside less, or it would be a grey fog.
        const float softness = std::clamp(element->width * 0.13f, 1.2f, 2.6f);
        blur(density, puff->width, puff->height, softness);
        blur(weight, puff->width, puff->height, 1.3f);
        blur(light, puff->width, puff->height, 1.3f);
        puff->pixels.resize(count);
        for (size_t i = 0; i < count; i++)
        {
            const float t = std::clamp((density[i] - 0.06f) / 0.8f, 0.0f, 1.0f);
            const int opacity = static_cast<int>(std::lround(t * t * (3 - 2 * t) * (isExhaust ? 0.6f : 1.0f) * kOpacities));
            if (opacity == 0 || weight[i] <= 0.0f)
            {
                continue;
            }
            // Averaged, the white dots of the original would drown in its greys: steam is lifted again.
            const float mean = light[i] / weight[i];
            const float grey = isExhaust ? 13.0f + (mean - 18.2f) * 0.6f : 19.6f + (mean - 18.2f) * 1.5f;
            const int shade = std::clamp(static_cast<int>(std::lround(grey)) - (kLastGrey - kShades + 1), 0, kShades - 1);
            puff->pixels[i] = static_cast<uint8_t>(1 + shade * kOpacities + opacity - 1);
        }
        return puff;
    }

    static const Puff* puffOf(uint32_t imageIndex, bool isExhaust)
    {
        const auto now = Hd::imagesGeneration();
        {
            std::shared_lock lock(_mutex);
            if (_generation == now)
            {
                if (const auto it = _puffs.find(imageIndex); it != _puffs.end())
                {
                    return it->second.get();
                }
            }
        }
        std::unique_lock lock(_mutex);
        if (_generation != now)
        {
            // Objects are loaded while nothing is drawn, so no other column still uses these.
            _puffs.clear();
            _generation = now;
        }
        if (_mixed.empty())
        {
            mixColours();
        }
        auto [it, isNew] = _puffs.try_emplace(imageIndex);
        if (isNew)
        {
            it->second = makePuff(imageIndex, isExhaust);
        }
        return it->second.get();
    }

    template<typename TPaint>
    static bool forEachPixel(const RenderTarget& rt, const Ui::Point& pos, const ImageId& image, TPaint&& paint)
    {
        // OPENLOCO_SOFTSMOKE=0: the hard puffs again, to compare.
        static const bool off = [] {
            const char* env = std::getenv("OPENLOCO_SOFTSMOKE");
            return env != nullptr && *env == '0';
        }();
        if (off || !rt.hd || rt.zoomLevel != 0 || rt.bits == nullptr)
        {
            return false;
        }
        const auto* puff = puffOf(image.getIndex(), image.isBlended());
        if (puff == nullptr)
        {
            return false;
        }
        const int width = rt.width * 2;
        const int height = rt.height * 2;
        const ptrdiff_t stride = width + rt.pitch;
        const int left = (pos.x - rt.x) * 2 + puff->x;
        const int top = (pos.y - rt.y) * 2 + puff->y;
        for (int y = std::max(0, -top); y < std::min(puff->height, height - top); y++)
        {
            auto* row = rt.bits + (top + y) * stride + left;
            const auto* from = puff->pixels.data() + static_cast<size_t>(y) * puff->width;
            for (int x = std::max(0, -left); x < std::min(puff->width, width - left); x++)
            {
                if (from[x] != 0)
                {
                    paint(row[x], from[x]);
                }
            }
        }
        return true;
    }

    bool draw(const RenderTarget& rt, const Ui::Point& pos, const ImageId& image)
    {
        return forEachPixel(rt, pos, image, [](uint8_t& pixel, uint8_t smoke) { pixel = _mixed[smoke][pixel]; });
    }

    void tag(const RenderTarget& rt, const Ui::Point& pos, const ImageId& image, uint8_t value)
    {
        forEachPixel(rt, pos, image, [value](uint8_t& pixel, uint8_t smoke) {
            if ((smoke - 1) % kOpacities >= kOpacities * 3 / 5)
            {
                pixel = value;
            }
        });
    }
}
