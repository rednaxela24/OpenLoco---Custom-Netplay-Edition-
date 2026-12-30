#include "HdSprites.h"
#include "Config.h"
#include "Environment.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageId.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/SoftwareDrawingEngine.h"
#include "Logging.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "Remembered.h"
#include "SceneManager.h"
#include "Ui/Screenshot.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <array>
#include <string_view>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <unordered_map>
#include <cstdlib>
#include <fmt/format.h>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <tuple>
#include <vector>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Gfx::Hd
{
    struct Range
    {
        std::string name;
        uint32_t count;
        ImagesOf kind;
        const uint8_t* pixels; // of the first original: elsewhere when the object was loaded anew
    };

    // First image -> object. Reloading objects renumbers everything, so a new range replaces
    // whatever it overlaps.
    static std::map<uint32_t, Range> _ranges;
    static std::shared_mutex _rangesMutex;
    static std::atomic<uint64_t> _rangesGeneration{ 0 };
    static std::atomic<uint64_t> _changes{ 1 }; // see answersVersion()

    uint64_t answersVersion()
    {
        return _changes.load(std::memory_order_acquire) * 2 + (enabled() ? 1 : 0);
    }

    static std::string trimmed(std::string_view name)
    {
        while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
        {
            name.remove_suffix(1);
        }
        return std::string(name);
    }

    // Forgets everything kept for these numbers, and only for these.
    static void forgetImages(uint32_t first, uint32_t end);

    void noteObjectImages(std::string_view objectName, uint32_t firstImage, uint32_t count, ImagesOf kind)
    {
        if (count == 0)
        {
            return;
        }
        const auto* original = getG1Element(firstImage);
        const auto* pixels = original != nullptr ? original->offset : nullptr;
        auto name = trimmed(objectName);
        uint32_t end = firstImage + count;
        std::unique_lock lock(_rangesMutex);
        if (const auto known = _ranges.find(firstImage); known != _ranges.end())
        {
            // Every save loads all objects again. They are the same ones in the same places, and to throw
            // away all pictures made from them let the game stand still for most of a second.
            const auto& range = known->second;
            if (range.count == count && range.kind == kind && range.pixels == pixels && range.name == name)
            {
                return;
            }
        }
        bool onlyFaces = kind == ImagesOf::faces;
        uint32_t forgetFirst = firstImage, forgetEnd = end;
        auto it = _ranges.lower_bound(firstImage);
        if (it != _ranges.begin())
        {
            auto prev = std::prev(it);
            if (prev->first + prev->second.count > firstImage)
            {
                it = prev;
            }
        }
        while (it != _ranges.end() && it->first < end)
        {
            onlyFaces = onlyFaces && it->second.kind == ImagesOf::faces;
            forgetFirst = std::min(forgetFirst, it->first);
            forgetEnd = std::max(forgetEnd, it->first + it->second.count);
            it = _ranges.erase(it);
        }
        _ranges.emplace(firstImage, Range{ std::move(name), count, kind, pixels });
        lock.unlock();
        if (onlyFaces)
        {
            forgetImages(forgetFirst, forgetEnd);
        }
        else
        {
            _rangesGeneration++;
        }
        _changes++;
    }

    static bool isGround(uint32_t imageIndex)
    {
        std::shared_lock lock(_rangesMutex);
        const auto it = _ranges.upper_bound(imageIndex);
        return it != _ranges.begin() && std::prev(it)->second.kind == ImagesOf::ground && imageIndex < std::prev(it)->first + std::prev(it)->second.count;
    }

    std::optional<ImageOwner> ownerOf(uint32_t imageIndex)
    {
        if (imageIndex < G1ExpectedCount::kDisc)
        {
            return ImageOwner{ "G1", imageIndex };
        }
        std::shared_lock lock(_rangesMutex);
        auto it = _ranges.upper_bound(imageIndex);
        if (it == _ranges.begin())
        {
            return std::nullopt;
        }
        --it;
        if (imageIndex >= it->first + it->second.count)
        {
            return std::nullopt;
        }
        return ImageOwner{ it->second.name, imageIndex - it->first };
    }

    // --- 2x images ------------------------------------------------------------------------

    struct HdImage
    {
        G1Element element;
        std::vector<uint8_t> pixels;
    };

    // One pack file per object: <name>.hdp, written by mods/hd-grafik/tools/hdpack.py.
    //   "OLHD" u32 version(1) u32 count, then per image: u32 localIndex, i16 width, height,
    //   xOffset, yOffset, u16 stage, width*height bytes (palette indices, 0 transparent).
    // Version 2 (tools/fuellstufen.py) also has fill stages: stage = tons | capacity << 8, the index is the
    // image with the full load, and the pixels are only the part that differs from the empty vehicle.
    struct LoadStages
    {
        uint8_t capacity = 0;
        std::map<uint8_t, std::unique_ptr<HdImage>> patches;
    };
    struct Pack
    {
        std::unordered_map<uint32_t, std::unique_ptr<HdImage>> images;
        std::unordered_map<uint32_t, LoadStages> stages;
    };

    struct StageImage
    {
        uint32_t emptyImage;
        uint32_t fullImage;
        const HdImage* patch;
    };
    // Behind all images the game itself can address (Gfx.cpp, _g1Elements).
    static constexpr uint32_t kFirstStageImage = G1ExpectedCount::kDisc + G1ExpectedCount::kTemporaryObjects + G1ExpectedCount::kObjects;
    static constexpr uint32_t kFirstLandImage = kFirstStageImage + 0x10000;
    static constexpr uint32_t kLastStageImage = kFirstLandImage - 1;
    // About 10 KB each with the sharp one. One view of a town with its hills needs up to seven thousand.
    static constexpr uint32_t kManyLandImages = 0x3000; // then trimLandImages() looks for those nobody needs
    static constexpr uint32_t kMaxLandImages = 0x6000;

    // A picture of the land twice as large is only seen close up, but to make it is four fifths of the work.
    // So that is done when somebody asks for it: moving the map from farther away got twice as fast.
    class SharpPicture
    {
        struct State
        {
            std::once_flag once;
            std::function<std::unique_ptr<HdImage>()> make;
            std::unique_ptr<HdImage> image;
        };
        std::shared_ptr<State> _state;

    public:
        SharpPicture() = default;
        SharpPicture(std::nullptr_t) {}
        SharpPicture(std::unique_ptr<HdImage> ready)
        {
            if (ready != nullptr)
            {
                _state = std::make_shared<State>();
                _state->image = std::move(ready);
            }
        }
        // make must own all it needs. It runs in the thread that asks first, once.
        static SharpPicture later(std::function<std::unique_ptr<HdImage>()> make)
        {
            SharpPicture result;
            result._state = std::make_shared<State>();
            result._state->make = std::move(make);
            return result;
        }
        explicit operator bool() const { return _state != nullptr; }
        // Best without holding a lock. The picture lives as long as one of these does.
        const G1Element* element() const
        {
            if (_state == nullptr)
            {
                return nullptr;
            }
            std::call_once(_state->once, [this] {
                if (_state->make)
                {
                    _state->image = _state->make();
                    _state->make = nullptr;
                }
            });
            return _state->image != nullptr ? &_state->image->element : nullptr;
        }
    };

    struct LandImage
    {
        uint32_t original;
        std::unique_ptr<HdImage> image;
        SharpPicture sharp; // twice as large; none: doubled from the one above
        bool isSign = false;
        uint32_t variant = 0; // houseImage(): the picture in the pack is this much further on
    };
    static std::shared_mutex _landMutex;
    static std::vector<LandImage> _landImages;                   // number - kFirstLandImage
    static std::vector<uint32_t> _landFree;                      // places in it to use again
    static std::array<std::atomic<uint32_t>, kMaxLandImages> _landUsed; // the round it was last asked for in
    static std::atomic<uint32_t> _landRound{ 1 };
    // The image and how much redder, greener, bluer each corner is, in steps.
    struct LandKey
    {
        uint32_t image;
        std::array<int8_t, 12> steps;

        bool operator==(const LandKey&) const = default;
    };
    struct LandKeyHash
    {
        size_t operator()(const LandKey& key) const
        {
            uint64_t hash = key.image * 11400714819323198485ull;
            for (const auto step : key.steps)
            {
                hash = (hash ^ static_cast<uint8_t>(step)) * 1099511628211ull;
            }
            return static_cast<size_t>(hash ^ hash >> 29);
        }
    };
    static std::unordered_map<LandKey, uint32_t, LandKeyHash> _landByCorners;
    static std::unordered_map<uint32_t, std::unique_ptr<std::array<LandSlope, kLandSlopes>>> _landSlopes;
    static uint64_t _landGeneration = 0;

    static std::shared_mutex _cacheMutex;
    static std::unordered_map<uint32_t, const G1Element*> _byIndex;
    static std::unordered_map<const G1Element*, std::unique_ptr<HdImage>> _doubled;
    static std::unordered_map<std::string, std::unique_ptr<Pack>> _packs;
    static std::vector<StageImage> _stageImages;                    // number - kFirstStageImage
    static std::unordered_map<uint64_t, uint32_t> _stageByLoad;     // full image, quantity, capacity -> number
    static std::vector<std::unique_ptr<HdImage>> _stagePictures;    // empty vehicle + patch
    static std::unordered_map<uint32_t, SharpPicture> _landDoubled; // smooth land by its number, see below
    static uint64_t _cacheGeneration = 0;
    static fs::path _packFolder;
    static bool _packFolderSet = false;
    static uint32_t _fromPack = 0;
    static uint32_t _fromDoubling = 0;

    // Panes and lamps, see lightMaskOf().
    //   "OLHL" u32 version(1) u32 count, then per image: u32 localIndex, u16 runs, u16 lamps,
    //   runs: i16 x, i16 y, u8 length, u8 shade; lamps: i16 x, i16 y, u8 kind, u8 size
    struct LightFile
    {
        std::unordered_map<uint32_t, LightMask> images;
        LightMask none; // for an image with nothing to light
    };
    static std::shared_mutex _lightMutex;
    static std::unordered_map<std::string, std::unique_ptr<LightFile>> _lightFiles;
    static std::unordered_map<uint32_t, const LightMask*> _lightByIndex;
    static std::unordered_map<uint32_t, const LightMask*> _skyByIndex; // what is open to the sky, from <object>.hds in the same format
    static uint64_t _lightGeneration = 0;

    // Caller holds the unique lock.
    static void clearCache()
    {
        _byIndex.clear();
        _doubled.clear();
        _stageImages.clear();
        _stageByLoad.clear();
        _stagePictures.clear();
        _landDoubled.clear();
        _changes++;
    }

    static void decode(const G1Element& el, std::vector<uint8_t>& out)
    {
        out.assign(static_cast<size_t>(el.width) * el.height, 0);
        if (!el.hasFlags(G1ElementFlags::isRLECompressed))
        {
            std::copy_n(el.offset, out.size(), out.begin());
            return;
        }
        const uint8_t* src = el.offset;
        for (int y = 0; y < el.height; y++)
        {
            const uint16_t lineOffset = src[y * 2] | (src[y * 2 + 1] << 8);
            const uint8_t* run = src + lineOffset;
            bool last = false;
            while (!last)
            {
                uint8_t size = *run++;
                const uint8_t x = *run++;
                last = (size & 0x80) != 0;
                size &= 0x7F;
                for (int i = 0; i < size && x + i < el.width; i++)
                {
                    out[static_cast<size_t>(y) * el.width + x + i] = run[i];
                }
                run += size;
            }
        }
    }

    void decodeImage(const G1Element& element, std::vector<uint8_t>& out)
    {
        decode(element, out);
    }

    uint32_t imagesGeneration()
    {
        return _rangesGeneration * 2 + (enabled() ? 1 : 0); // ground and fields are measured on what is shown
    }

    static std::unique_ptr<HdImage> makeDoubled(const G1Element& el)
    {
        auto img = std::make_unique<HdImage>();
        std::vector<uint8_t> src;
        decode(el, src);
        const int w = el.width * 2;
        const int h = el.height * 2;
        img->pixels.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                img->pixels[static_cast<size_t>(y) * w + x] = src[static_cast<size_t>(y / 2) * el.width + x / 2];
            }
        }
        img->element.offset = img->pixels.data();
        img->element.width = static_cast<int16_t>(w);
        img->element.height = static_cast<int16_t>(h);
        img->element.xOffset = static_cast<int16_t>(el.xOffset * 2);
        img->element.yOffset = static_cast<int16_t>(el.yOffset * 2);
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    static fs::path packFolder()
    {
        if (!_packFolderSet)
        {
            _packFolderSet = true;
            if (const char* env = std::getenv("OPENLOCO_HD_PACK"); env != nullptr && *env != '\0')
            {
                _packFolder = fs::u8path(env);
            }
            else
            {
                _packFolder = Platform::getCurrentExecutablePath().parent_path() / "hd";
            }
            Logging::info("HD: pack folder {}{}", _packFolder.u8string(), fs::is_directory(_packFolder) ? "" : " (missing - every image doubled)");
        }
        return _packFolder;
    }

    void setPackFolder(const std::string& folder)
    {
        std::unique_lock lock(_cacheMutex);
        _packFolder = fs::u8path(folder);
        _packFolderSet = true;
        clearCache();
        _packs.clear();
        std::unique_lock lightLock(_lightMutex);
        _lightByIndex.clear();
        _skyByIndex.clear();
        _lightFiles.clear();
        _rangesGeneration++;
        _changes++;
    }

    // Caller holds the unique lock.
    static Pack& packFor(const std::string& name)
    {
        auto it = _packs.find(name);
        if (it != _packs.end())
        {
            return *it->second;
        }
        auto pack = std::make_unique<Pack>();
        const auto file = packFolder() / (name + ".hdp");
        std::ifstream in(file, std::ios::binary);
        if (in)
        {
            char magic[4]{};
            uint32_t version = 0, count = 0;
            in.read(magic, 4);
            in.read(reinterpret_cast<char*>(&version), 4);
            in.read(reinterpret_cast<char*>(&count), 4);
            if (std::string_view(magic, 4) == "OLHD" && (version == 1 || version == 2))
            {
                for (uint32_t i = 0; i < count && in; i++)
                {
                    uint32_t local = 0;
                    int16_t dims[5]{};
                    in.read(reinterpret_cast<char*>(&local), 4);
                    in.read(reinterpret_cast<char*>(dims), sizeof(dims));
                    if (!in || dims[0] <= 0 || dims[1] <= 0 || dims[0] > 4096 || dims[1] > 4096)
                    {
                        break;
                    }
                    auto img = std::make_unique<HdImage>();
                    img->pixels.resize(static_cast<size_t>(dims[0]) * dims[1]);
                    in.read(reinterpret_cast<char*>(img->pixels.data()), static_cast<std::streamsize>(img->pixels.size()));
                    if (!in)
                    {
                        // Cut off (broken download): this picture and all after it stay the original ones.
                        Logging::warn("HD: {} ends in the middle of picture {}", file.filename().u8string(), i);
                        break;
                    }
                    img->element.offset = img->pixels.data();
                    img->element.width = dims[0];
                    img->element.height = dims[1];
                    img->element.xOffset = dims[2];
                    img->element.yOffset = dims[3];
                    img->element.flags = G1ElementFlags::hasTransparency;
                    const auto stage = static_cast<uint16_t>(dims[4]);
                    if (version == 2 && stage != 0)
                    {
                        auto& stages = pack->stages[local];
                        stages.capacity = static_cast<uint8_t>(stage >> 8);
                        stages.patches[static_cast<uint8_t>(stage & 0xFF)] = std::move(img);
                        continue;
                    }
                    pack->images[local] = std::move(img);
                }
                Logging::info("HD: {} images of {} from the pack, {} with fill stages", pack->images.size(), name, pack->stages.size());
            }
        }
        auto& ref = *pack;
        _packs.emplace(name, std::move(pack));
        return ref;
    }

    // The pack of an object, read when it is first asked for. It stays as it is until the folder changes, and
    // so do its pictures: no lock is needed to look into it.
    static const Pack& packOf(const std::string& name)
    {
        {
            std::shared_lock lock(_cacheMutex);
            if (const auto it = _packs.find(name); it != _packs.end())
            {
                return *it->second;
            }
        }
        std::unique_lock lock(_cacheMutex);
        return packFor(name);
    }

    struct LandFacts
    {
        const G1Element* element = nullptr; // nullptr: no such number
        uint32_t original = 0;
        uint32_t variant = 0;
        bool isSign = false;
    };
    static LandFacts landFacts(uint32_t imageIndex)
    {
        thread_local Remembered<uint32_t, LandFacts, 4096, ImageHash> known;
        return known.get(imageIndex, [&] {
            std::shared_lock lock(_landMutex);
            const auto slot = imageIndex - kFirstLandImage;
            if (slot >= _landImages.size() || _landImages[slot].image == nullptr)
            {
                return LandFacts{ nullptr, imageIndex };
            }
            const auto& land = _landImages[slot];
            return LandFacts{ &land.image->element, land.original, land.variant, land.isSign };
        });
    }

    static SharpPicture sharpOfLand(uint32_t imageIndex)
    {
        std::shared_lock lock(_landMutex);
        const auto slot = imageIndex - kFirstLandImage;
        return slot < _landImages.size() ? _landImages[slot].sharp : SharpPicture{};
    }

    // --- lights ---------------------------------------------------------------------------

    static std::unique_ptr<LightFile> readLights(const fs::path& file)
    {
        std::ifstream in(file, std::ios::binary);
        if (!in)
        {
            return nullptr;
        }
        char magic[4]{};
        uint32_t version = 0, count = 0;
        in.read(magic, 4);
        in.read(reinterpret_cast<char*>(&version), 4);
        in.read(reinterpret_cast<char*>(&count), 4);
        if (!in || std::string_view(magic, 4) != "OLHL" || version != 1)
        {
            Logging::warn("HD: {} is not a light file of version 1", file.u8string());
            return nullptr;
        }
        auto result = std::make_unique<LightFile>();
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t local = 0;
            uint16_t numbers[2]{};
            in.read(reinterpret_cast<char*>(&local), 4);
            in.read(reinterpret_cast<char*>(numbers), sizeof(numbers));
            if (!in)
            {
                break;
            }
            LightMask mask;
            const auto read = [&in](int16_t& x, int16_t& y, uint8_t& a, uint8_t& b) {
                in.read(reinterpret_cast<char*>(&x), 2);
                in.read(reinterpret_cast<char*>(&y), 2);
                in.read(reinterpret_cast<char*>(&a), 1);
                in.read(reinterpret_cast<char*>(&b), 1);
            };
            mask.panes.resize(numbers[0]);
            for (auto& run : mask.panes)
            {
                read(run.x, run.y, run.length, run.shade);
            }
            mask.lamps.resize(numbers[1]);
            for (auto& lamp : mask.lamps)
            {
                read(lamp.x, lamp.y, lamp.kind, lamp.size);
                result->none.whiteKnown |= lamp.kind == 1;
                result->none.redKnown |= lamp.kind == 2;
            }
            if (!in)
            {
                break;
            }
            result->images.emplace(local, std::move(mask));
        }
        for (auto& [local, mask] : result->images)
        {
            mask.whiteKnown = result->none.whiteKnown;
            mask.redKnown = result->none.redKnown;
        }
        return result;
    }

    static const LightMask* maskFrom(const char* extension, std::unordered_map<uint32_t, const LightMask*>& byIndex, uint32_t imageIndex)
    {
        {
            std::shared_lock lock(_lightMutex);
            if (_lightGeneration == _rangesGeneration)
            {
                if (const auto it = byIndex.find(imageIndex); it != byIndex.end())
                {
                    return it->second;
                }
            }
        }
        const auto object = ownerOf(objectImageOf(imageIndex));
        const uint32_t variant = imageIndex >= kFirstLandImage ? landFacts(imageIndex).variant : 0;
        fs::path folder;
        {
            std::unique_lock lock(_cacheMutex);
            folder = packFolder();
        }
        std::unique_lock lock(_lightMutex);
        if (_lightGeneration != _rangesGeneration)
        {
            _lightByIndex.clear();
            _skyByIndex.clear();
            _lightGeneration = _rangesGeneration;
        }
        const LightMask* result = nullptr;
        if (object && object->objectName != "G1")
        {
            const auto name = object->objectName + extension;
            auto file = _lightFiles.find(name);
            if (file == _lightFiles.end())
            {
                file = _lightFiles.emplace(name, readLights(folder / name)).first;
            }
            if (file->second != nullptr)
            {
                const auto image = file->second->images.find(object->localIndex + variant);
                result = image != file->second->images.end() ? &image->second : &file->second->none;
            }
        }
        byIndex.emplace(imageIndex, result);
        return result;
    }

    const LightMask* lightMaskOf(uint32_t imageIndex)
    {
        thread_local Remembered<uint32_t, const LightMask*, 4096, ImageHash> known;
        return known.get(imageIndex, [&] { return maskFrom(".hdl", _lightByIndex, imageIndex); });
    }

    // Caller holds the unique lock. The picture of an object image, from the pack or doubled.
    static const G1Element* pictureOf(uint32_t imageIndex)
    {
        if (auto it = _byIndex.find(imageIndex); it != _byIndex.end())
        {
            return it->second;
        }
        const auto* original = getG1Element(imageIndex);
        if (original == nullptr || original->width <= 0 || original->height <= 0)
        {
            return nullptr;
        }
        const G1Element* result = nullptr;
        if (const auto owner = ownerOf(imageIndex); owner)
        {
            auto& pack = packFor(owner->objectName);
            if (auto it = pack.images.find(owner->localIndex); it != pack.images.end())
            {
                result = &it->second->element;
                _fromPack++;
            }
        }
        if (result == nullptr)
        {
            auto& slot = _doubled[original];
            if (!slot)
            {
                slot = makeDoubled(*original);
                _fromDoubling++;
            }
            result = &slot->element;
        }
        _byIndex.emplace(imageIndex, result);
        return result;
    }

    // Caller holds the unique lock. Empty vehicle with the pixels of the stage laid over it.
    static const G1Element* stagePicture(uint32_t imageIndex)
    {
        if (imageIndex - kFirstStageImage >= _stageImages.size())
        {
            return nullptr;
        }
        const auto& stage = _stageImages[imageIndex - kFirstStageImage];
        const auto* empty = pictureOf(stage.emptyImage);
        if (empty == nullptr)
        {
            return nullptr;
        }
        const auto& patch = stage.patch->element;
        const int left = std::min(empty->xOffset, patch.xOffset);
        const int top = std::min(empty->yOffset, patch.yOffset);
        const int right = std::max(empty->xOffset + empty->width, patch.xOffset + patch.width);
        const int bottom = std::max(empty->yOffset + empty->height, patch.yOffset + patch.height);
        auto img = std::make_unique<HdImage>();
        img->pixels.resize(static_cast<size_t>(right - left) * (bottom - top));
        for (const auto* part : { empty, &patch })
        {
            for (int y = 0; y < part->height; y++)
            {
                std::copy_n(part->offset + static_cast<size_t>(y) * part->width, part->width,
                            img->pixels.data() + static_cast<size_t>(part->yOffset - top + y) * (right - left) + (part->xOffset - left));
            }
        }
        img->element.offset = img->pixels.data();
        img->element.width = static_cast<int16_t>(right - left);
        img->element.height = static_cast<int16_t>(bottom - top);
        img->element.xOffset = static_cast<int16_t>(left);
        img->element.yOffset = static_cast<int16_t>(top);
        img->element.flags = G1ElementFlags::hasTransparency;
        const auto* result = &img->element;
        _stagePictures.push_back(std::move(img));
        _byIndex.emplace(imageIndex, result);
        return result;
    }

    uint32_t loadImage(uint32_t shownImage, uint32_t emptyImage, uint32_t fullImage, uint8_t quantity, uint8_t capacity)
    {
        if (quantity == 0 || quantity >= capacity)
        {
            return shownImage;
        }
        const uint64_t key = (static_cast<uint64_t>(fullImage) << 16) | (quantity << 8) | capacity;
        {
            std::shared_lock lock(_cacheMutex);
            if (_cacheGeneration == _rangesGeneration)
            {
                if (auto it = _stageByLoad.find(key); it != _stageByLoad.end())
                {
                    return it->second != 0 ? it->second : shownImage;
                }
            }
        }
        const auto owner = ownerOf(fullImage);
        std::unique_lock lock(_cacheMutex);
        if (_cacheGeneration != _rangesGeneration)
        {
            clearCache();
            _cacheGeneration = _rangesGeneration;
        }
        if (auto it = _stageByLoad.find(key); it != _stageByLoad.end())
        {
            return it->second != 0 ? it->second : shownImage;
        }
        uint32_t number = 0; // no stages in the pack
        if (owner && kFirstStageImage + _stageImages.size() <= kLastStageImage)
        {
            auto& pack = packFor(owner->objectName);
            if (auto it = pack.stages.find(owner->localIndex); it != pack.stages.end())
            {
                // One stage per ton: the capacity in the pack is that of the object, so this is the quantity.
                const auto& stages = it->second;
                const auto tons = std::clamp((quantity * stages.capacity + capacity / 2) / capacity, 1, std::max(1, stages.capacity - 1));
                if (auto patch = stages.patches.find(static_cast<uint8_t>(tons)); patch != stages.patches.end())
                {
                    number = static_cast<uint32_t>(kFirstStageImage + _stageImages.size());
                    _stageImages.push_back({ emptyImage, fullImage, patch->second.get() });
                }
            }
        }
        _stageByLoad.emplace(key, number);
        return number != 0 ? number : shownImage;
    }

    // Caller holds the unique lock of _landMutex.
    static void checkLandGeneration()
    {
        if (const auto now = imagesGeneration(); _landGeneration != now)
        {
            _landImages.clear();
            _landFree.clear();
            _landByCorners.clear();
            _landSlopes.clear();
            _landGeneration = now;
            _changes++;
        }
    }

    // Caller holds a lock of _landMutex.
    static std::optional<uint32_t> landUnder(const LandKey& key)
    {
        const auto it = _landByCorners.find(key);
        if (it == _landByCorners.end())
        {
            return std::nullopt;
        }
        if (it->second >= kFirstLandImage)
        {
            _landUsed[it->second - kFirstLandImage] = _landRound.load();
        }
        return it->second;
    }

    static Remembered<LandKey, uint32_t, 8192, LandKeyHash>& landAnswers()
    {
        thread_local Remembered<LandKey, uint32_t, 8192, LandKeyHash> answers;
        return answers;
    }

    // The picture under this key, made if there is none. make: works it out without a lock, so that many
    // threads can do so at once; it calls keepLand(). otherwise: the number if there is no room for more.
    template<typename Make>
    static uint32_t landImage(const LandKey& key, uint32_t otherwise, Make&& make)
    {
        return landAnswers().get(key, [&]() -> uint32_t {
            {
                std::shared_lock lock(_landMutex);
                if (_landGeneration == imagesGeneration())
                {
                    if (const auto known = landUnder(key))
                    {
                        return *known;
                    }
                    if (_landFree.empty() && _landImages.size() >= kMaxLandImages)
                    {
                        return otherwise;
                    }
                }
            }
            return make();
        });
    }

    // Another thread may have made the same one in the meantime: then that one counts.
    static uint32_t keepLand(const LandKey& key, LandImage&& made, uint32_t otherwise)
    {
        std::unique_lock lock(_landMutex);
        checkLandGeneration();
        if (const auto known = landUnder(key))
        {
            return *known;
        }
        uint32_t place = static_cast<uint32_t>(_landImages.size());
        if (!_landFree.empty())
        {
            place = _landFree.back();
            _landFree.pop_back();
            _landImages[place] = std::move(made);
        }
        else if (place < kMaxLandImages)
        {
            _landImages.push_back(std::move(made));
        }
        else
        {
            return otherwise;
        }
        _landUsed[place] = _landRound.load();
        _landByCorners.emplace(key, kFirstLandImage + place);
        return kFirstLandImage + place;
    }

    // Nothing to make: the picture stays what it is.
    static uint32_t keepLand(const LandKey& key, uint32_t image)
    {
        std::unique_lock lock(_landMutex);
        checkLandGeneration();
        return _landByCorners.emplace(key, image).first->second;
    }

    // Which point of the tile each pixel of such a picture shows: u towards the left corner, v towards
    // the right one, 0..1 from the top corner.
    struct LandGrid
    {
        std::vector<std::pair<float, float>> points;
    };

    static LandGrid makeLandGrid(int w, int h, const LandHeights& height, int scale)
    {
        LandGrid grid;
        // The corners on the screen; 64 x 32 when the tile is level.
        const auto size = static_cast<float>(scale);
        const std::array<float, 4> py{ (0.0f - height[0] * 16) * size, (16.0f - height[1] * 16) * size, (32.0f - height[2] * 16) * size, (16.0f - height[3] * 16) * size };
        const auto [top, bottom] = std::minmax({ py[0], py[1], py[2], py[3] });
        const float moveX = w / 2.0f;
        const float moveY = (h - (bottom - top)) / 2.0f - top;
        constexpr float kUnknown = -1;
        grid.points.assign(static_cast<size_t>(w) * h, { kUnknown, kUnknown });
        const int kSteps = 192 * scale;
        // A corner of its own height folds the tile into two level triangles: the line between them runs
        // from left to right or from top to bottom. A curved surface would put it several pixels off.
        const bool across = height[1] == height[3] && (height[0] != height[2] || height[1] < height[0]);
        const auto heightAt = [&](float u, float v) {
            if (across)
            {
                return u + v <= 1 ? py[0] + u * (py[3] - py[0]) + v * (py[1] - py[0]) : py[2] + (1 - u) * (py[1] - py[2]) + (1 - v) * (py[3] - py[2]);
            }
            return u <= v ? py[0] + v * (py[1] - py[0]) + u * (py[2] - py[1]) : py[0] + u * (py[3] - py[0]) + v * (py[2] - py[3]);
        };
        for (int i = 0; i <= kSteps; i++)
        {
            for (int j = 0; j <= kSteps; j++)
            {
                const float u = static_cast<float>(i) / kSteps, v = static_cast<float>(j) / kSteps;
                const float x = moveX + (v - u) * 32 * size, y = moveY + heightAt(u, v);
                const int ix = std::clamp(static_cast<int>(x), 0, w - 1), iy = std::clamp(static_cast<int>(y), 0, h - 1);
                grid.points[static_cast<size_t>(iy) * w + ix] = { u, v };
            }
        }
        // The rim of the picture reaches a little farther: take the closest point known.
        const auto inside = grid.points;
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                auto& point = grid.points[static_cast<size_t>(y) * w + x];
                for (int away = 1; point.first == kUnknown && away < std::max(w, h); away++)
                {
                    for (const auto& [dx, dy] : { std::pair{ away, 0 }, { -away, 0 }, { 0, away }, { 0, -away } })
                    {
                        if (point.first == kUnknown && x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h)
                        {
                            point = inside[static_cast<size_t>(y + dy) * w + x + dx];
                        }
                    }
                }
            }
        }
        return grid;
    }

    // scale: 2 for a sharp picture. Once made it stays for good. Other locks may be held.
    static const LandGrid& landGrid(int w, int h, const LandHeights& height, int scale = 1)
    {
        static std::map<std::tuple<int, int, int, LandHeights>, LandGrid> known; // a few dozen at most
        static std::shared_mutex mutex;
        const std::tuple key{ w, h, scale, height };
        {
            std::shared_lock lock(mutex);
            if (const auto it = known.find(key); it != known.end())
            {
                return it->second;
            }
        }
        std::unique_lock lock(mutex);
        auto it = known.find(key);
        if (it == known.end())
        {
            it = known.emplace(key, makeLandGrid(w, h, height, scale)).first;
        }
        return it->second;
    }

    // The edge of the tile that is closest: 0 top right, 1 bottom right, 2 bottom left, 3 top left.
    static size_t landQuarter(float u, float v)
    {
        const std::array<float, 4> away{ u, 1 - v, 1 - u, v };
        return static_cast<size_t>(std::min_element(away.begin(), away.end()) - away.begin());
    }

    LandTone LandSlope::corner(size_t index) const
    {
        // Top lies between top left and top right, and so on round the tile.
        const auto& a = quarters[(index + 3) % 4];
        const auto& b = quarters[index];
        return { (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2 };
    }

    static const G1Element* packElement(uint32_t imageIndex);

    // The sharp picture of a piece of ground, or of the variant of it that houseImage has made.
    // Takes _cacheMutex: not while holding _landMutex.
    struct SharpGround
    {
        const G1Element* ofPack = nullptr; // stays
        SharpPicture made;

        explicit operator bool() const { return ofPack != nullptr || made; }
        const G1Element* element() const { return ofPack != nullptr ? ofPack : made.element(); }
    };
    static SharpGround sharpGround(uint32_t image)
    {
        if (!enabled())
        {
            return {};
        }
        if (image >= kFirstLandImage)
        {
            return { nullptr, sharpOfLand(image) };
        }
        return { packElement(image), {} };
    }

    static const std::array<LandSlope, kLandSlopes>& slopesOf(uint32_t firstImage, const std::array<LandHeights, kLandSlopes>& heights)
    {
        {
            std::shared_lock lock(_landMutex);
            if (_landGeneration == imagesGeneration())
            {
                if (auto it = _landSlopes.find(firstImage); it != _landSlopes.end())
                {
                    return *it->second;
                }
            }
        }
        std::array<SharpGround, kLandSlopes> grounds{}; // before the lock: _cacheMutex always comes first
        std::array<const G1Element*, kLandSlopes> sharp{};
        for (uint32_t i = 0; i < kLandSlopes; i++)
        {
            grounds[i] = sharpGround(firstImage + i);
            sharp[i] = grounds[i].element();
        }
        std::unique_lock lock(_landMutex);
        checkLandGeneration();
        auto& slot = _landSlopes[firstImage];
        if (slot != nullptr)
        {
            return *slot;
        }
        slot = std::make_unique<std::array<LandSlope, kLandSlopes>>();
        const auto palette = getRgbaPalette();
        std::vector<uint8_t> pixels;
        for (uint32_t i = 0; i < kLandSlopes; i++)
        {
            // An object image, so this does not come back here for a lock.
            const auto* element = getG1Element(firstImage + i);
            if (element == nullptr || element->offset == nullptr || element->width < 32 || element->height < 8)
            {
                continue;
            }
            element = sharp[i] != nullptr ? sharp[i] : element;
            decode(*element, pixels);
            const auto& grid = landGrid(element->width, element->height, heights[i], sharp[i] != nullptr ? 2 : 1);
            std::array<LandTone, 4> sums{};
            std::array<float, 4> counts{};
            for (size_t p = 0; p < pixels.size(); p++)
            {
                if (pixels[p] != 0)
                {
                    const auto quarter = landQuarter(grid.points[p].first, grid.points[p].second);
                    const auto& c = palette[pixels[p]];
                    sums[quarter][0] += c.r;
                    sums[quarter][1] += c.g;
                    sums[quarter][2] += c.b;
                    counts[quarter]++;
                }
            }
            // Triangles: above and below the line from the left to the right corner, or beside the one
            // from top to bottom. The corner that sticks out says which; with two of them the picture does.
            const auto& h = heights[i];
            const bool even = h[0] + h[2] == h[1] + h[3];
            const auto apart = [&](size_t a, size_t b, size_t c, size_t d) {
                return std::abs((sums[a][1] + sums[b][1]) / std::max(1.0f, counts[a] + counts[b]) - (sums[c][1] + sums[d][1]) / std::max(1.0f, counts[c] + counts[d]));
            };
            const bool across = h[1] == h[3] && (h[0] != h[2] || apart(3, 0, 1, 2) > apart(0, 1, 2, 3));
            auto& slope = (*slot)[i];
            slope.creased = !even;
            slope.across = across;
            if (!even)
            {
                // A triangle that rises towards the viewer is seen from its edge: hardly a pixel, or none.
                // It takes the colour of the other one, or the whole piece of land would stay unsmoothed.
                const std::array<size_t, 4> order = across ? std::array<size_t, 4>{ 3, 0, 1, 2 } : std::array<size_t, 4>{ 0, 1, 2, 3 };
                const float one = counts[order[0]] + counts[order[1]], two = counts[order[2]] + counts[order[3]];
                if (std::min(one, two) * 8 < std::max(one, two))
                {
                    const size_t from = one > two ? 0 : 2, to = 2 - from;
                    for (size_t k = 0; k < 2; k++)
                    {
                        sums[order[to + k]] = sums[order[from + k]];
                        counts[order[to + k]] = counts[order[from + k]];
                    }
                }
            }
            for (size_t q = 0; q < 4; q++)
            {
                // The quarters of the same triangle count together.
                LandTone sum{};
                float count = 0;
                for (size_t other = 0; other < 4; other++)
                {
                    const bool same = even || (across ? (q == 3 || q == 0) == (other == 3 || other == 0) : (q < 2) == (other < 2));
                    if (same)
                    {
                        count += counts[other];
                        for (size_t c = 0; c < 3; c++)
                        {
                            sum[c] += sums[other][c];
                        }
                    }
                }
                for (size_t c = 0; c < 3; c++)
                {
                    slope.quarters[q][c] = count > 0 ? std::max(1.0f, sum[c] / count) : 0.0f;
                }
            }
        }
        return *slot;
    }

    const std::array<LandSlope, kLandSlopes>& landSlopes(uint32_t firstImage, const std::array<LandHeights, kLandSlopes>& heights)
    {
        thread_local Remembered<uint32_t, const std::array<LandSlope, kLandSlopes>*, 256, ImageHash> known;
        return *known.get(firstImage, [&] { return &slopesOf(firstImage, heights); });
    }

    // The palette colour closest to this one. Two threads may work out the same one: both get the same.
    static uint8_t landColour(float red, float green, float blue)
    {
        static std::vector<std::atomic<uint8_t>> known(64 * 64 * 64);
        const auto six = [](float value) { return static_cast<int>(std::clamp(value, 0.0f, 255.0f)) >> 2; };
        const int r = six(red), g = six(green), b = six(blue);
        auto& place = known[(r * 64 + g) * 64 + b];
        uint8_t entry = place.load(std::memory_order_relaxed);
        if (entry == 0)
        {
            const auto palette = getRgbaPalette();
            int best = std::numeric_limits<int>::max();
            for (int i = 10; i <= 245; i++)
            {
                // A wrong hue is worse than a wrong brightness: that is a speck in the grass, this is grass.
                const int dr = palette[i].r - (r * 4 + 2), dg = palette[i].g - (g * 4 + 2), db = palette[i].b - (b * 4 + 2);
                const int light = (3 * dr + 6 * dg + db) / 10;
                if (const int distance = 4 * light * light + 4 * (dr - dg) * (dr - dg) + 2 * (dg - db) * (dg - db); distance < best)
                {
                    best = distance;
                    entry = static_cast<uint8_t>(i);
                }
            }
            place.store(entry, std::memory_order_relaxed);
        }
        return entry;
    }

    static std::unique_ptr<HdImage> makeSmoothLand(const G1Element& original, const LandSlope& own, const LandHeights& height, const std::array<LandTone, 4>& corners, int scale = 1)
    {
        auto img = std::make_unique<HdImage>();
        decode(original, img->pixels);
        const int w = original.width;
        const auto& grid = landGrid(w, original.height, height, scale);
        const auto palette = getRgbaPalette();
        for (size_t p = 0; p < img->pixels.size(); p++)
        {
            auto& pixel = img->pixels[p];
            if (pixel == 0)
            {
                continue;
            }
            const auto [u, v] = grid.points[p];
            const std::array<float, 4> share{ (1 - u) * (1 - v), (1 - u) * v, u * v, u * (1 - v) };
            auto quarter = landQuarter(u, v);
            if (own.creased && std::abs(own.across ? u + v - 1 : u - v) < (scale == 1 ? 0.22f : 0.05f)) // sharp: only the row on the line
            {
                // The pictures let the two triangles run into each other in single pixels along the crease:
                // a dark one on the light side belongs to the dark triangle, or it would stay a speck.
                const auto beyond = (quarter + 2) % 4; // always in the other triangle
                const auto apart = [&](size_t q) {
                    const auto& tone = own.quarters[q];
                    return std::abs(palette[pixel].r - tone[0]) + 2 * std::abs(palette[pixel].g - tone[1]) + std::abs(palette[pixel].b - tone[2]);
                };
                if (apart(beyond) < apart(quarter))
                {
                    quarter = beyond;
                }
            }
            const auto& here = own.quarters[quarter];
            LandTone ratio;
            float change = 0;
            for (size_t c = 0; c < 3; c++)
            {
                ratio[c] = (share[0] * corners[0][c] + share[1] * corners[1][c] + share[2] * corners[2][c] + share[3] * corners[3][c]) / here[c];
                change = std::max(change, std::abs(ratio[c] - 1));
            }
            if (change < 0.01f)
            {
                continue;
            }
            // The palette has few steps: a little unevenness, or their borders would show as lines.
            // None where nothing changes, so level ground looks as it always did.
            uint32_t dice = static_cast<uint32_t>(p % w) * 2654435761u ^ static_cast<uint32_t>(p / w) * 2246822519u;
            dice = (dice ^ dice >> 15) * 3266489917u;
            const float uneven = 1.0f + ((dice >> 16 & 0xFF) / 255.0f - 0.5f) * 0.12f * std::min(1.0f, change / 0.06f);
            const auto& c = palette[pixel];
            pixel = landColour(c.r * ratio[0] * uneven, c.g * ratio[1] * uneven, c.b * ratio[2] * uneven);
        }
        img->element = original;
        img->element.offset = img->pixels.data();
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    uint32_t smoothLandImage(uint32_t imageIndex, const LandSlope& own, const LandHeights& height, const std::array<LandTone, 4>& corners)
    {
        constexpr float kStep = 0.05f; // finer than the eye sees
        LandKey key{ imageIndex, {} };
        std::array<LandTone, 4> wanted;
        for (size_t i = 0; i < 4; i++)
        {
            const auto tone = own.corner(i);
            for (size_t c = 0; c < 3; c++)
            {
                const auto step = std::clamp(static_cast<int>(std::lround(std::log(corners[i][c] / tone[c]) / kStep)), -20, 20);
                key.steps[i * 3 + c] = static_cast<int8_t>(step);
                wanted[i][c] = tone[c] * std::exp(step * kStep);
            }
        }
        if (!own.creased && std::all_of(key.steps.begin(), key.steps.end(), [](int s) { return s == 0; }))
        {
            return imageIndex;
        }
        return landImage(key, imageIndex, [&]() -> uint32_t {
            const auto* original = getG1Element(imageIndex);
            const auto sharp = sharpGround(imageIndex);
            const auto root = objectImageOf(imageIndex);
            if (original == nullptr || original->offset == nullptr || original->width < 32)
            {
                return imageIndex;
            }
            const auto larger = [sharp, own, height, wanted] { return makeSmoothLand(*sharp.element(), own, height, wanted, 2); };
            return keepLand(key, { root, makeSmoothLand(*original, own, height, wanted), sharp ? SharpPicture::later(larger) : nullptr }, imageIndex);
        });
    }

    // 0..1, runs on from tile to tile and comes again after kPatchTiles of them. About as much of the
    // land lies below any value as that value says. u, v: in tiles.
    constexpr int kPatchTiles = 4;
    static float patches(float u, float v, uint32_t pixel)
    {
        const auto at = [](int x, int y, int cells, uint32_t seed) {
            uint32_t h = (static_cast<uint32_t>((x + cells) % cells) * 73u + static_cast<uint32_t>((y + cells) % cells) * 1009u + seed) * 2654435761u;
            h = (h ^ h >> 15) * 2246822519u;
            return (h >> 16 & 0xFF) / 255.0f;
        };
        const auto layer = [&](int cells, uint32_t seed) {
            const float x = u * cells / kPatchTiles, y = v * cells / kPatchTiles;
            const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
            const auto soft = [](float t) { return t * t * (3 - 2 * t); };
            const float fx = soft(x - cx), fy = soft(y - cy);
            return std::lerp(std::lerp(at(cx, cy, cells, seed), at(cx + 1, cy, cells, seed), fx), std::lerp(at(cx, cy + 1, cells, seed), at(cx + 1, cy + 1, cells, seed), fx), fy);
        };
        pixel = (pixel ^ pixel >> 15) * 3266489917u;
        const float value = 0.55f * layer(13, 11) + 0.45f * layer(37, 47) + ((pixel >> 16 & 0xFF) / 255.0f - 0.5f) * 0.12f;
        return std::clamp((value - 0.5f) * 1.7f + 0.5f, 0.0f, 1.0f);
    }

    // The same for a whole picture of land. In winter every piece of snowy land was worked out point by
    // point, and to move the map took three times as long as in summer. But there are only as many of these
    // as places in the pattern for each slope. Once made they stay; both locks may be held.
    static const std::vector<float>& patchesOn(const LandGrid& grid, std::array<int32_t, 2> place)
    {
        static std::map<std::tuple<const LandGrid*, int32_t, int32_t>, std::vector<float>> known;
        static std::shared_mutex mutex;
        const std::tuple key{ &grid, place[0], place[1] };
        {
            std::shared_lock lock(mutex);
            if (const auto it = known.find(key); it != known.end())
            {
                return it->second;
            }
        }
        std::vector<float> values(grid.points.size());
        for (size_t p = 0; p < values.size(); p++)
        {
            const auto [u, v] = grid.points[p];
            values[p] = patches(place[0] + u, place[1] + v, static_cast<uint32_t>(p) * 2654435761u);
        }
        std::unique_lock lock(mutex);
        return known.try_emplace(key, std::move(values)).first->second;
    }

    uint32_t snowedLandImage(uint32_t ground, uint32_t snow, const LandHeights& height, const std::array<uint8_t, 4>& covered, uint8_t full, std::array<int32_t, 2> place)
    {
        if (std::all_of(covered.begin(), covered.end(), [](int c) { return c == 0; }))
        {
            return ground;
        }
        if (std::all_of(covered.begin(), covered.end(), [full](int c) { return c >= full; }))
        {
            return snow;
        }
        // 127: no key of a smooth piece of land has such a step. Then the corners and the number of the snow.
        LandKey key{ ground, { 127, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } };
        for (size_t i = 0; i < 4; i++)
        {
            key.steps[1 + i] = static_cast<int8_t>(covered[i]);
            key.steps[5 + i] = static_cast<int8_t>(snow >> (i * 8) & 0xFF);
        }
        for (size_t i = 0; i < 2; i++)
        {
            place[i] &= kPatchTiles - 1;
            key.steps[9 + i] = static_cast<int8_t>(place[i]);
        }
        const auto otherwise = covered[0] + covered[1] + covered[2] + covered[3] >= full * 2 ? snow : ground;
        return landImage(key, otherwise, [&]() -> uint32_t {
            const auto* below = getG1Element(ground);
            const auto* above = getG1Element(snow);
            const auto sharpBelow = sharpGround(ground);
            const auto sharpAbove = sharpGround(snow);
            const auto root = objectImageOf(ground);
            if (below == nullptr || above == nullptr || below->offset == nullptr || above->offset == nullptr || below->width < 32)
            {
                return otherwise;
            }
            // scale: of the picture made; whiteScale: of the snow, which may have no sharp picture.
            const auto patched = [height, place, covered, full](const G1Element& land, const G1Element& cover, int scale, int whiteScale) {
                auto img = std::make_unique<HdImage>();
                decode(land, img->pixels);
                std::vector<uint8_t> white;
                decode(cover, white);
                const auto& grid = landGrid(land.width, land.height, height, scale);
                const auto& pattern = patchesOn(grid, place);
                for (size_t p = 0; p < img->pixels.size(); p++)
                {
                    const auto [u, v] = grid.points[p];
                    const float share = ((1 - u) * (1 - v) * covered[0] + (1 - u) * v * covered[1] + u * v * covered[2] + u * (1 - v) * covered[3]) / full;
                    if (img->pixels[p] == 0 || pattern[p] >= share)
                    {
                        continue;
                    }
                    // On slopes the two pictures are not cut to the same size.
                    const int x = std::clamp((static_cast<int>(p) % land.width + land.xOffset) * whiteScale / scale - cover.xOffset, 0, cover.width - 1);
                    const int y = std::clamp((static_cast<int>(p) / land.width + land.yOffset) * whiteScale / scale - cover.yOffset, 0, cover.height - 1);
                    if (const auto colour = white[static_cast<size_t>(y) * cover.width + x]; colour != 0)
                    {
                        img->pixels[p] = colour;
                    }
                }
                img->element = land;
                img->element.offset = img->pixels.data();
                img->element.flags = G1ElementFlags::hasTransparency;
                return img;
            };
            auto img = patched(*below, *above, 1, 1);
            SharpPicture sharp;
            if (sharpBelow && (sharpAbove || snow < kFirstLandImage)) // a picture of the list may be gone by then
            {
                sharp = SharpPicture::later([patched, sharpBelow, sharpAbove, above] { return sharpAbove ? patched(*sharpBelow.element(), *sharpAbove.element(), 2, 2) : patched(*sharpBelow.element(), *above, 2, 1); });
            }
            else if (sharpBelow)
            {
                sharp = patched(*sharpBelow.element(), *above, 2, 1);
            }
            return keepLand(key, { root, std::move(img), std::move(sharp) }, otherwise);
        });
    }

    // Where the snow lies, for buildings whose picture does not tell by itself. Read off by hand.
    enum class Roof : uint8_t
    {
        byColour,  // roofOf finds out alone
        aboveWall, // flat roofs have the colours of their walls: all above so many rows of wall ...
        caps,      // machines: only on the upper edges, so many rows deep
        none,      // hot (chimneys, cooling towers), kept clear (landing pads), or made of glass
    };
    struct RoofHint
    {
        std::string_view name;
        int part; // number of the picture in the object / 4 (without the one for the menu), -1 = all
        Roof roof;
        int rows = 0;
        int red = 0; // ... but on no brick redder than this (the chimneys of a slate roof), or if negative, only on redder things
    };
    static constexpr auto kRoofHints = std::to_array<RoofHint>({
        { "BLDCTY11", -1, Roof::aboveWall, 13 },
        { "BLDCTY12", -1, Roof::aboveWall, 9 },
        { "BLDCTY14", -1, Roof::aboveWall, 12 },
        { "BLDCTY17", -1, Roof::aboveWall, 8 },
        { "BLDCTY18", -1, Roof::aboveWall, 10 },
        { "BLDCTY2", -1, Roof::aboveWall, 14 },
        { "BLDCTY20", -1, Roof::aboveWall, 8 },
        { "BLDCTY21", -1, Roof::aboveWall, 15 },
        { "BLDCTY28", -1, Roof::aboveWall, 16 },
        { "BLDCTY29", -1, Roof::aboveWall, 33 },
        { "BLDCTY3", -1, Roof::aboveWall, 22 },
        { "BLDCTY4", -1, Roof::aboveWall, 13 },
        { "BLDCTY5", -1, Roof::aboveWall, 5 },
        { "BLDCTY6", -1, Roof::aboveWall, 0, 45 },
        { "BLDCTY7", -1, Roof::aboveWall, 0, 75 },
        { "BLDCTY13", 0, Roof::aboveWall, 0 },
        { "BLDHOU10", 1, Roof::aboveWall, 10 },
        { "BLDHOU17", 1, Roof::aboveWall, 10, 45 },
        { "BLDHOU17", 3, Roof::aboveWall, 0, 60 },
        { "BLDHOU18", -1, Roof::aboveWall, 0 },
        { "BLDHOU19", 6, Roof::aboveWall, 0 },
        { "BLDHOUS3", 3, Roof::aboveWall, 0, 60 },
        { "BLDHOUS4", 2, Roof::aboveWall, 0, 60 },
        { "BLDHOUS6", -1, Roof::aboveWall, 0 },
        { "BLDHOUS7", -1, Roof::aboveWall, 0 },
        { "BLDHOUS8", 2, Roof::aboveWall, 0 },
        { "BLDHOUS9", 2, Roof::aboveWall, 0 },
        { "BLDOFF1", -1, Roof::aboveWall, 10 },
        { "BLDFOUNT", -1, Roof::none },
        { "BLDLIGHT", -1, Roof::none },
        { "BLDPYLON", -1, Roof::none },
        { "BLDTRANS", -1, Roof::none },
        { "CHEMWORK", 1, Roof::caps, 9 },
        { "CHEMWORK", 3, Roof::aboveWall, 20, 45 },
        { "CHEMWORK", 7, Roof::caps, 9 },
        { "COALMINE", 8, Roof::caps, 13 },
        { "COALPS", 1, Roof::none },
        { "COALPS", 5, Roof::aboveWall, 27 },
        { "COALPS", 6, Roof::none },
        { "FACTORY", 1, Roof::caps, 18 },
        { "FACTORY", 3, Roof::caps, 8 },
        { "OILREFIN", 1, Roof::byColour },
        { "OILREFIN", 3, Roof::aboveWall, 72 },
        { "OILREFIN", 5, Roof::aboveWall, 60 },
        { "OILREFIN", 7, Roof::byColour },
        { "OILWELL", 18, Roof::caps, 13 },
        { "OILWELL", 20, Roof::none },
        { "OREMINE", 1, Roof::caps, 7 },
        { "OREMINE", 3, Roof::aboveWall, 8, -45 },
        { "OREMINE", 5, Roof::aboveWall, 12, -30 },
        { "OREMINE", 7, Roof::none },
        { "OREMINE", 9, Roof::aboveWall, 8 },
        { "OREMINE", 11, Roof::byColour },
        { "OREMINE", 13, Roof::caps, 10 },
        { "PAPERMIL", 1, Roof::aboveWall, 22 },
        { "PAPERMIL", 3, Roof::caps, 8 },
        { "PRINTWRK", -1, Roof::byColour },
        { "SAWMILL", -1, Roof::byColour },
        { "STEELMIL", 1, Roof::none },
        { "STEELMIL", 3, Roof::none },
        { "STEELMIL", 7, Roof::none },
        { "STEELMIL", 8, Roof::aboveWall, 11 },
        { "STEELMIL", 10, Roof::none },
        { "STEELMIL", 11, Roof::none },
        { "STEELMIL", 12, Roof::none },
        { "STEELMIL", 13, Roof::none },
        { "STEELMIL", 14, Roof::none },
        { "STEELMIL", 15, Roof::none },
        { "STEELMIL", 16, Roof::none },
        { "BREWERY", 1, Roof::aboveWall, 0, 20 },
        { "FOODPROC", 1, Roof::aboveWall, 0, 12 },
        { "SHIPST1", 1, Roof::aboveWall, 26 },
        { "HPORT1", -1, Roof::none },
        { "AIRPORT1", 4, Roof::aboveWall, 14 },
        { "AIRPORT1", 7, Roof::aboveWall, 10 },
        { "AIRPORT1", 8, Roof::byColour },
        { "AIRPORT1", 10, Roof::byColour },
        { "AIRPORT1", 11, Roof::aboveWall, 12 },
        { "AIRPORT2", 2, Roof::caps, 18 },
        { "AIRPORT2", 3, Roof::caps, 14 },
        { "AIRPORT2", 4, Roof::caps, 14 },
        { "AIRPORT3", 5, Roof::caps, 22 },
        { "TRSTAT1", -1, Roof::none },
        { "TRSTAT4", -1, Roof::none },
        { "RDSTAT3", -1, Roof::none },
        { "RDSTATL3", -1, Roof::none },
    });

    // Sums over the square of (2 * reach + 1) pixels around each pixel.
    static std::vector<float> sumsAround(const std::vector<float>& values, int width, int height, int reach)
    {
        std::vector<float> sums(static_cast<size_t>(width + 1) * (height + 1));
        const auto at = [&](int x, int y) -> float& { return sums[static_cast<size_t>(y) * (width + 1) + x]; };
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                at(x + 1, y + 1) = values[static_cast<size_t>(y) * width + x] + at(x, y + 1) + at(x + 1, y) - at(x, y);
            }
        }
        std::vector<float> out(values.size());
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                const int x0 = std::max(0, x - reach), x1 = std::min(width, x + reach + 1);
                const int y0 = std::max(0, y - reach), y1 = std::min(height, y + reach + 1);
                out[static_cast<size_t>(y) * width + x] = at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0);
            }
        }
        return out;
    }

    // Which pixels of the last part of a house are roof. There is only the picture to go by: the colours
    // (ramps of the palette) that are common at the top of the columns and not more so at their foot
    // are roof, the others wall. Tried on all houses of the game (28.12.2026).
    static std::vector<float> roofOf(const std::vector<uint8_t>& pixels, int width, int height, const RoofHint& hint)
    {
        const auto palette = getRgbaPalette();
        std::vector<float> solid(pixels.size());
        std::vector<int> top(width, height), bottom(width, -1);
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                if (const auto p = static_cast<size_t>(y) * width + x; pixels[p] != 0)
                {
                    solid[p] = 1;
                    top[x] = std::min(top[x], y);
                    bottom[x] = y;
                }
            }
        }
        std::vector<float> roof(pixels.size());
        int wall = 0;
        if (hint.roof == Roof::aboveWall)
        {
            wall = hint.rows;
            for (size_t p = 0; p < pixels.size(); p++)
            {
                const auto& c = palette[pixels[p]];
                roof[p] = pixels[p] != 0 && (hint.red == 0 || (hint.red > 0 ? c.r - c.b <= hint.red : c.r - c.b > -hint.red)) ? 1.0f : 0.0f;
            }
        }
        else if (hint.roof == Roof::caps)
        {
            for (size_t p = 0; p < pixels.size(); p++)
            {
                roof[p] = pixels[p] != 0 && static_cast<int>(p / width) - top[p % width] < hint.rows ? 1.0f : 0.0f;
            }
            return roof;
        }
        else
        {
            const auto rampOf = [](uint8_t colour) { return (colour + 2) / 12; };
            std::array<float, 32> above{}, below{};
            float allAbove = 0, allBelow = 0;
            for (int x = 0; x < width; x++)
            {
                const int tall = bottom[x] - top[x] + 1;
                for (int y = top[x]; y <= bottom[x]; y++)
                {
                    const auto colour = pixels[static_cast<size_t>(y) * width + x];
                    if (colour == 0)
                    {
                        continue;
                    }
                    if (y - top[x] < tall * 0.4f)
                    {
                        above[rampOf(colour)]++;
                        allAbove++;
                    }
                    if (bottom[x] - y < std::min(tall * 0.4f, 9.0f))
                    {
                        below[rampOf(colour)]++;
                        allBelow++;
                    }
                }
            }
            for (size_t p = 0; p < pixels.size(); p++)
            {
                const auto ramp = rampOf(pixels[p]);
                const float share = above[ramp] / std::max(1.0f, allAbove);
                roof[p] = pixels[p] != 0 && share > 0.1f && share >= 0.75f * below[ramp] / std::max(1.0f, allBelow) ? 1.0f : 0.0f;
            }
            // The wall at the foot of the columns is about the same height everywhere.
            std::vector<int> walls;
            for (int x = 0; x < width; x++)
            {
                if (bottom[x] - top[x] + 1 < 10)
                {
                    continue;
                }
                int rows = 0;
                for (int y = bottom[x]; y >= top[x]; y--)
                {
                    float sum = 0;
                    int count = 0;
                    for (int i = y; i > y - 5 && i >= top[x]; i--, count++)
                    {
                        sum += roof[static_cast<size_t>(i) * width + x];
                    }
                    if (sum >= 0.8f * count)
                    {
                        rows = bottom[x] - y;
                        break;
                    }
                }
                walls.push_back(rows);
            }
            if (!walls.empty())
            {
                std::nth_element(walls.begin(), walls.begin() + walls.size() / 2, walls.end());
                wall = walls[walls.size() / 2];
            }
        }
        const auto isAboveWall = [&](size_t p) { return bottom[p % width] - static_cast<int>(p / width) >= wall; };
        for (size_t p = 0; p < pixels.size(); p++)
        {
            roof[p] = isAboveWall(p) ? roof[p] : 0.0f;
        }
        // Calm areas: the majority around decides.
        const auto roofAround = sumsAround(roof, width, height, 2);
        const auto solidAround = sumsAround(solid, width, height, 2);
        for (size_t p = 0; p < pixels.size(); p++)
        {
            roof[p] = solid[p] != 0 && isAboveWall(p) && roofAround[p] >= 0.55f * solidAround[p] ? 1.0f : 0.0f;
        }
        return roof;
    }

    // Smooth noise that repeats every kPuddleWidth x kPuddleHeight pixels, 0..1.
    constexpr int kPuddleWidth = 128;
    constexpr int kPuddleHeight = 64;
    static float puddleNoise(int x, int y)
    {
        const auto layer = [&](int cellWidth, int cellHeight, uint32_t seed) {
            const int columns = kPuddleWidth / cellWidth;
            const int rows = kPuddleHeight / cellHeight;
            const auto corner = [&](int cx, int cy) {
                uint32_t h = static_cast<uint32_t>((cx % columns) + (cy % rows) * columns) * 2654435761u + seed;
                h = (h ^ h >> 15) * 2246822519u;
                h = (h ^ h >> 13) * 3266489917u;
                return ((h ^ h >> 16) & 0xFFFF) / 65535.0f;
            };
            const int cx = x / cellWidth, cy = y / cellHeight;
            float fx = static_cast<float>(x % cellWidth) / cellWidth, fy = static_cast<float>(y % cellHeight) / cellHeight;
            fx = fx * fx * (3 - 2 * fx);
            fy = fy * fy * (3 - 2 * fy);
            return (corner(cx, cy) * (1 - fx) + corner(cx + 1, cy) * fx) * (1 - fy) + (corner(cx, cy + 1) * (1 - fx) + corner(cx + 1, cy + 1) * fx) * fy;
        };
        return 0.7f * layer(16, 8, 7) + 0.3f * layer(8, 4, 91);
    }

    // The picture of an object image in the pack; nullptr: there is none, the game doubles the original.
    // Stays until the objects or the pack folder change, like everything hdElement() returns.
    static const G1Element* packElement(uint32_t imageIndex)
    {
        const auto owner = ownerOf(imageIndex);
        if (!owner)
        {
            return nullptr;
        }
        const auto& pack = packOf(owner->objectName);
        const auto it = pack.images.find(owner->localIndex);
        return it != pack.images.end() ? &it->second->element : nullptr;
    }

    // The road picture with a wet surface; scale 2 for the one of the sharp world.
    static std::unique_ptr<HdImage> wetted(const G1Element& road, int scale, uint8_t wet, int32_t posX, int32_t posY)
    {
        auto img = std::make_unique<HdImage>();
        decode(road, img->pixels);
        const auto palette = getRgbaPalette();
        const float soaked = static_cast<float>(wet) / 3.0f;
        const float edge = 0.72f - 0.14f * soaked;
        const auto noiseAt = [](int x, int y) { return puddleNoise(x % kPuddleWidth, y % kPuddleHeight); };
        for (size_t p = 0; p < img->pixels.size(); p++)
        {
            const auto& c = palette[img->pixels[p]];
            // Asphalt and paving; not the white lines, the grass beside it or what is painted.
            if (img->pixels[p] == 0 || std::max({ c.r, c.g, c.b }) - std::min({ c.r, c.g, c.b }) > 40 || c.g > 165)
            {
                continue;
            }
            const int x = (posX + kPuddleWidth * 8) * scale + road.xOffset + static_cast<int>(p) % road.width;
            const int y = (posY + kPuddleHeight * 8) * scale + road.yOffset + static_cast<int>(p) / road.width;
            float noise = noiseAt(x / scale, y / scale);
            if (scale == 2)
            {
                const float across = (x & 1) * 0.5f, down = (y & 1) * 0.5f;
                noise = (noise * (1 - across) + noiseAt(x / 2 + 1, y / 2) * across) * (1 - down)
                    + (noiseAt(x / 2, y / 2 + 1) * (1 - across) + noiseAt(x / 2 + 1, y / 2 + 1) * across) * down;
            }
            const float puddle = std::clamp((noise - edge) * 9.0f, 0.0f, 1.0f) * (0.35f + 0.25f * soaked);
            const float dark = 1.0f - 0.24f * soaked;
            const auto mix = [&](float under, float sky) { return under * dark * (1 - puddle) + sky * puddle; };
            img->pixels[p] = landColour(mix(c.r * 0.94f, 150), mix(c.g, 172), mix(c.b * 1.04f, 182));
        }
        img->element = road;
        img->element.offset = img->pixels.data();
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    // Barriers and lamps are drawn with the road, but no puddle lies on them.
    static bool standsOnRoad(uint32_t image)
    {
        const auto owner = ownerOf(image);
        const auto isOneOf = [&](ObjectType type) {
            for (LoadedObjectId i = 0; i < ObjectManager::getMaxObjects(type); i++)
            {
                const LoadedObjectHandle handle{ type, i };
                if (ObjectManager::getAny(handle) != nullptr && trimmed(ObjectManager::getHeader(handle).getName()) == owner->objectName)
                {
                    return true;
                }
            }
            return false;
        };
        return owner.has_value() && (isOneOf(ObjectType::levelCrossing) || isOneOf(ObjectType::streetLight));
    }

    uint32_t wetRoadImage(uint32_t image, uint8_t wet, int32_t posX, int32_t posY)
    {
        posX = ((posX % kPuddleWidth) + kPuddleWidth) % kPuddleWidth;
        posY = ((posY % kPuddleHeight) + kPuddleHeight) % kPuddleHeight;
        // 125: neither land nor houses.
        const LandKey key{ image, { 125, static_cast<int8_t>(wet), static_cast<int8_t>(posX), static_cast<int8_t>(posY), static_cast<int8_t>(enabled() ? 1 : 0), 0, 0, 0, 0, 0, 0, 0 } };
        return landImage(key, image, [&]() -> uint32_t {
            const auto* original = shownElement(image);
            const bool dry = standsOnRoad(image);
            const auto* sharp = enabled() && !dry ? packElement(image) : nullptr;
            if (dry)
            {
                return keepLand(key, image);
            }
            if (original == nullptr || original->offset == nullptr || original->width <= 0 || original->height <= 0)
            {
                return image;
            }
            const auto larger = [sharp, wet, posX, posY] { return wetted(*sharp, 2, wet, posX, posY); }; // the pack stays
            return keepLand(key, { image, wetted(*original, 1, wet, posX, posY), sharp != nullptr ? SharpPicture::later(larger) : nullptr }, image);
        });
    }

    // The picture with snow where it is open to the sky (open: 0 or 1 per pixel); scale 2 for the one of
    // the sharp world. nullptr if nothing of it is.
    static std::unique_ptr<HdImage> snowed(const G1Element& house, const std::vector<float>& open, int scale, uint8_t depth)
    {
        const int width = house.width;
        const int height = house.height;
        auto img = std::make_unique<HdImage>();
        decode(house, img->pixels);
        auto& pixels = img->pixels;
        // The snow keeps light and shade of what is under it, not its tiles and slates.
        const auto palette = getRgbaPalette();
        std::vector<float> light(pixels.size());
        for (size_t p = 0; p < pixels.size(); p++)
        {
            const auto& c = palette[pixels[p]];
            light[p] = open[p] * (0.3f * c.r + 0.6f * c.g + 0.1f * c.b);
        }
        const auto lightAround = sumsAround(light, width, height, 2 * scale);
        const auto openAround = sumsAround(open, width, height, 2 * scale);
        std::vector<float> sorted;
        for (size_t p = 0; p < pixels.size(); p++)
        {
            if (open[p] != 0)
            {
                sorted.push_back(lightAround[p] / openAround[p]);
            }
        }
        if (sorted.empty())
        {
            return nullptr;
        }
        // Without the darkest and the brightest twentieth.
        const auto atPlace = [&](size_t place) {
            std::nth_element(sorted.begin(), sorted.begin() + static_cast<ptrdiff_t>(place), sorted.end());
            return sorted[place];
        };
        const float darkest = atPlace(sorted.size() / 20);
        const float span = std::max(12.0f, atPlace(sorted.size() - 1 - sorted.size() / 20) - darkest);
        const float share = depth >= kDeepRoofSnow ? 2.0f : static_cast<float>(depth) / kDeepRoofSnow;
        for (size_t p = 0; p < pixels.size(); p++)
        {
            const float x = static_cast<float>(static_cast<int>(p % width) + house.xOffset) / scale + 512;
            const float y = static_cast<float>(static_cast<int>(p / width) + house.yOffset) / scale + 512;
            if (open[p] == 0 || (share <= 1 && patches(x / 32, y / 16, static_cast<uint32_t>(p) * 2654435761u) >= share))
            {
                continue;
            }
            const float value = 178 + 62 * std::clamp((lightAround[p] / openAround[p] - darkest) / span, 0.0f, 1.0f);
            pixels[p] = landColour(value * 0.95f, value * 0.985f, value);
        }
        img->element = house;
        img->element.offset = pixels.data();
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    static std::unique_ptr<HdImage> halved(const G1Element& sharp);

    uint32_t snowedHouseImage(uint32_t image, uint8_t depth, SnowOn on)
    {
        if (depth == 0)
        {
            return image;
        }
        // 126: neither smooth nor snowed land.
        const LandKey key{ image, { 126, static_cast<int8_t>(depth), static_cast<int8_t>(on), 0, 0, 0, 0, 0, 0, 0, 0, 0 } };
        return landImage(key, image, [&]() -> uint32_t {
            const auto* original = getG1Element(image);
            const auto owner = ownerOf(image);
            // Another house of the pack (houseImage): it is a picture of this list itself.
            const G1Element* ownSharp = nullptr;
            SharpPicture own;
            uint32_t variant = 0;
            if (image >= kFirstLandImage)
            {
                const auto facts = landFacts(image);
                variant = facts.variant;
                own = sharpOfLand(image);
                ownSharp = own.element();
            }
            const auto objectImage = objectImageOf(image);
            const auto* sharp = !enabled() ? nullptr : ownSharp != nullptr ? ownSharp : packElement(image);
            const auto* sky = sharp != nullptr ? maskFrom(".hds", _skyByIndex, image) : nullptr;
            if (original == nullptr || original->offset == nullptr || original->width <= 0 || original->height <= 0)
            {
                return image;
            }
            const auto known = std::find_if(kRoofHints.begin(), kRoofHints.end(), [&](const RoofHint& h) {
                return owner.has_value() && owner->objectName == h.name && (h.part < 0 || h.part == static_cast<int>((owner->localIndex - (on == SnowOn::port ? 1 : 0)) / 4));
            });
            const auto hint = known != kRoofHints.end() ? *known : RoofHint{ {}, -1, on == SnowOn::works || on == SnowOn::port ? Roof::caps : Roof::byColour, 4 };
            if (hint.roof == Roof::none)
            {
                return keepLand(key, image);
            }
            // What faces the sky, as the pack says it.
            const auto openBySky = [sharp, sky]() {
                std::vector<float> open(static_cast<size_t>(sharp->width) * sharp->height);
                for (const auto& run : sky->panes)
                {
                    const int x = run.x - sharp->xOffset;
                    const int y = run.y - sharp->yOffset;
                    if (x >= 0 && y >= 0 && x + run.length <= sharp->width && y < sharp->height)
                    {
                        std::fill_n(open.begin() + static_cast<ptrdiff_t>(y) * sharp->width + x, run.length, 1.0f);
                    }
                }
                return open;
            };
            if (ownSharp != nullptr)
            {
                auto white = sky != nullptr && !sky->panes.empty() ? snowed(*sharp, openBySky(), 2, depth) : nullptr;
                if (white == nullptr)
                {
                    return keepLand(key, image);
                }
                auto small = halved(white->element);
                return keepLand(key, { objectImage, std::move(small), std::move(white), false, variant }, image);
            }
            // The new picture says itself what faces the sky, the old one has to be asked at length.
            if (sky != nullptr && !sky->panes.empty())
            {
                if (auto white = snowed(*sharp, openBySky(), 2, depth); white != nullptr)
                {
                    auto small = halved(white->element); // the new house from farther away as well
                    return keepLand(key, { image, std::move(small), std::move(white) }, image);
                }
            }
            // Nothing of the new picture faces the sky: a flame, smoke. The old one would come back otherwise.
            if (sky != nullptr && on != SnowOn::ground)
            {
                return keepLand(key, image);
            }
            const int width = original->width;
            const int height = original->height;
            std::vector<uint8_t> pixels;
            decode(*original, pixels);
            std::vector<float> open(pixels.size());
            // The castle is all in one part: too high for a garden.
            if (on == SnowOn::ground && height < width * 0.6f)
            {
                std::transform(pixels.begin(), pixels.end(), open.begin(), [](uint8_t colour) { return colour != 0 ? 1.0f : 0.0f; });
            }
            else
            {
                open = roofOf(pixels, width, height, hint);
            }
            auto img = snowed(*original, open, 1, depth);
            if (img == nullptr)
            {
                return keepLand(key, image);
            }
            return keepLand(key, { image, std::move(img), nullptr }, image);
        });
    }

    static std::unique_ptr<HdImage> copyOf(const G1Element& element)
    {
        auto img = std::make_unique<HdImage>();
        decode(element, img->pixels);
        img->element = element;
        img->element.offset = img->pixels.data();
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    // The picture for the ordinary world, from the one twice as large: of four pixels the one nearest to
    // what they are together, so that nothing gets blurred.
    static std::unique_ptr<HdImage> halved(const G1Element& sharp)
    {
        std::vector<uint8_t> pixels;
        decode(sharp, pixels);
        const auto down = [](int v) { return v >= 0 ? v / 2 : -((1 - v) / 2); };
        const int left = down(sharp.xOffset);
        const int top = down(sharp.yOffset);
        const int width = down(sharp.xOffset + sharp.width - 1) - left + 1;
        const int height = down(sharp.yOffset + sharp.height - 1) - top + 1;
        const auto palette = getRgbaPalette();
        auto img = std::make_unique<HdImage>();
        img->pixels.assign(static_cast<size_t>(width) * height, 0);
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                std::array<uint8_t, 4> found{};
                int count = 0;
                float r = 0, g = 0, b = 0;
                for (int i = 0; i < 4; i++)
                {
                    const int sx = 2 * (left + x) + (i & 1) - sharp.xOffset;
                    const int sy = 2 * (top + y) + (i >> 1) - sharp.yOffset;
                    if (sx < 0 || sy < 0 || sx >= sharp.width || sy >= sharp.height)
                    {
                        continue;
                    }
                    if (const auto colour = pixels[static_cast<size_t>(sy) * sharp.width + sx]; colour != 0)
                    {
                        found[count++] = colour;
                        r += palette[colour].r;
                        g += palette[colour].g;
                        b += palette[colour].b;
                    }
                }
                if (count < 2)
                {
                    continue;
                }
                float nearest = std::numeric_limits<float>::max();
                for (int i = 0; i < count; i++)
                {
                    const float dr = palette[found[i]].r - r / count;
                    const float dg = palette[found[i]].g - g / count;
                    const float db = palette[found[i]].b - b / count;
                    if (const float far = dr * dr + dg * dg + db * db; far < nearest)
                    {
                        nearest = far;
                        img->pixels[static_cast<size_t>(y) * width + x] = found[i];
                    }
                }
            }
        }
        img->element = sharp;
        img->element.offset = img->pixels.data();
        img->element.width = static_cast<int16_t>(width);
        img->element.height = static_cast<int16_t>(height);
        img->element.xOffset = static_cast<int16_t>(left);
        img->element.yOffset = static_cast<int16_t>(top);
        img->element.flags = G1ElementFlags::hasTransparency;
        return img;
    }

    static std::shared_mutex _smallMutex; // taken last, never held while asking for a picture
    static std::array<std::unordered_map<uint32_t, std::unique_ptr<HdImage>>, 4> _small; // by zoom level; empty: the original
    static uint64_t _smallGeneration = 0;

    static void forgetImages(uint32_t first, uint32_t end)
    {
        {
            std::scoped_lock locks(_cacheMutex, _lightMutex);
            for (auto image = first; image < end; image++)
            {
                _byIndex.erase(image);
                _doubled.erase(getG1Element(image));
                _lightByIndex.erase(image);
                _skyByIndex.erase(image);
            }
        }
        std::unique_lock lock(_smallMutex);
        for (auto& level : _small)
        {
            for (auto image = first; image < end; image++)
            {
                level.erase(image);
            }
        }
    }

    static const G1Element* smallOne(uint32_t imageIndex, uint8_t zoomLevel)
    {
        const auto generation = imagesGeneration();
        {
            std::shared_lock lock(_smallMutex);
            if (_smallGeneration == generation)
            {
                if (const auto it = _small[zoomLevel].find(imageIndex); it != _small[zoomLevel].end())
                {
                    return it->second != nullptr ? &it->second->element : nullptr;
                }
            }
        }
        const G1Element* larger = nullptr;
        if (zoomLevel == 0)
        {
            larger = isGround(imageIndex) ? nullptr : packElement(imageIndex);
        }
        else if (const auto* original = getG1Element(imageIndex); original != nullptr && !original->hasFlags(G1ElementFlags::noZoomDraw))
        {
            larger = smallElement(imageIndex, zoomLevel - 1);
        }
        auto made = larger != nullptr ? halved(*larger) : nullptr;
        std::unique_lock lock(_smallMutex);
        if (_smallGeneration != generation)
        {
            for (auto& level : _small)
            {
                level.clear();
            }
            _smallGeneration = generation;
            _changes++;
        }
        const auto& kept = _small[zoomLevel].try_emplace(imageIndex, std::move(made)).first->second;
        return kept != nullptr ? &kept->element : nullptr;
    }

    static thread_local int _originalsWanted = 0;

    OriginalPictures::OriginalPictures()
    {
        _originalsWanted++;
    }

    OriginalPictures::~OriginalPictures()
    {
        _originalsWanted--;
    }

    const G1Element* smallElement(uint32_t imageIndex, uint8_t zoomLevel)
    {
        if (_originalsWanted != 0 || imageIndex < G1ExpectedCount::kDisc || imageIndex >= kFirstStageImage || zoomLevel >= _small.size() || !enabled())
        {
            return nullptr;
        }
        thread_local std::array<Remembered<uint32_t, const G1Element*, 4096, ImageHash>, 4> known;
        return known[zoomLevel].get(imageIndex, [&] { return smallOne(imageIndex, zoomLevel); });
    }

    const G1Element* shownElement(uint32_t imageIndex)
    {
        const auto* small = smallElement(imageIndex, 0);
        return small != nullptr ? small : getG1Element(imageIndex);
    }

    const G1Element* newElement(uint32_t imageIndex)
    {
        return enabled() ? packElement(objectImageOf(imageIndex)) : nullptr;
    }

    constexpr uint32_t kDesignStep = 10000;

    HouseDesigns houseDesigns(uint32_t firstImage)
    {
        if (!enabled())
        {
            return {};
        }
        thread_local Remembered<uint32_t, HouseDesigns, 256, ImageHash> known;
        return known.get(firstImage, [&] {
            HouseDesigns designs;
            if (const auto owner = ownerOf(firstImage))
            {
                const auto& images = packOf(owner->objectName).images;
                const auto has = [&](uint32_t design) { return images.contains(owner->localIndex + kDesignStep * design); };
                while (designs.common + 1U < kFirstLandmark && has(designs.common + 1U))
                {
                    designs.common++;
                }
                while (designs.landmarks < 50 && has(kFirstLandmark + designs.landmarks))
                {
                    designs.landmarks++;
                }
            }
            return designs;
        });
    }

    static uint32_t makeHouseImage(uint32_t image, std::optional<uint32_t> ownDesign, uint32_t storey)
    {
        constexpr uint32_t kStep = 1000;
        const uint32_t design = ownDesign.value_or(0);
        const auto owner = ownerOf(image);
        if (!owner)
        {
            return image;
        }
        const auto& images = packOf(owner->objectName).images;
        const uint32_t first = owner->localIndex + kDesignStep * design;
        if (ownDesign.has_value() && !images.contains(first))
        {
            return image;
        }
        uint32_t others = 0;
        while (storey != 0 && others < 9 && images.contains(first + kStep * (others + 1)))
        {
            others++;
        }
        // Never the same picture twice in a row, and no period of others + 1.
        const uint32_t turn = others < 2 ? storey % (others + 1) : (storey + storey / (others + 1)) % (others + 1);
        if (turn == 0 && !ownDesign.has_value())
        {
            return image;
        }
        LandKey key{ image, { 125 } };
        key.steps[1] = static_cast<int8_t>(turn);
        key.steps[2] = static_cast<int8_t>(design);
        key.steps[3] = static_cast<int8_t>(ownDesign.has_value());
        return landImage(key, image, [&]() -> uint32_t {
            const auto& sharp = images.at(first + kStep * turn)->element;
            const auto* original = getG1Element(image);
            if (original == nullptr || original->offset == nullptr || original->width <= 0 || original->height <= 0)
            {
                return image;
            }
            return keepLand(key, { image, ownDesign.has_value() || !isGround(image) ? halved(sharp) : copyOf(*original), SharpPicture::later([&sharp] { return copyOf(sharp); }), false, kDesignStep * design + kStep * turn }, image);
        });
    }

    uint32_t houseImage(uint32_t image, std::optional<uint32_t> ownDesign, uint32_t storey)
    {
        if ((storey == 0 && !ownDesign.has_value()) || !enabled())
        {
            return image;
        }
        struct House
        {
            uint32_t image, design, storey;

            bool operator==(const House&) const = default;
        };
        struct HouseHash
        {
            size_t operator()(const House& house) const { return static_cast<size_t>((house.image * 0x9E3779B1U ^ house.design * 0x85EBCA6BU ^ house.storey * 0xC2B2AE35U) >> 7); }
        };
        thread_local Remembered<House, uint32_t, 8192, HouseHash> known;
        return known.get({ image, ownDesign.value_or(0xFFFF), storey }, [&] { return makeHouseImage(image, ownDesign, storey); });
    }

    constexpr uint8_t kSignBackground = kSignShades[0];

    // The figures 0..9 as lines, x 0..1 and y 0..2 downwards; a pen going up starts a new line.
    struct PenPoint
    {
        float x, y;
        bool draw;
    };
    static const std::array<std::vector<PenPoint>, 10> kFigures{ {
        { { 0, 0, false }, { 1, 0, true }, { 1, 2, true }, { 0, 2, true }, { 0, 0, true } },
        { { 0.15f, 0.4f, false }, { 0.6f, 0, true }, { 0.6f, 2, true } },
        { { 0, 0, false }, { 1, 0, true }, { 1, 0.95f, true }, { 0, 1.05f, true }, { 0, 2, true }, { 1, 2, true } },
        { { 0, 0, false }, { 1, 0, true }, { 1, 2, true }, { 0, 2, true }, { 0.2f, 1, false }, { 1, 1, true } },
        { { 0.1f, 0, false }, { 0, 1.2f, true }, { 1, 1.2f, true }, { 0.85f, 0.5f, false }, { 0.85f, 2, true } },
        { { 1, 0, false }, { 0, 0, true }, { 0, 0.95f, true }, { 1, 1.05f, true }, { 1, 2, true }, { 0, 2, true } },
        { { 1, 0, false }, { 0, 0, true }, { 0, 2, true }, { 1, 2, true }, { 1, 1, true }, { 0, 1, true } },
        { { 0, 0, false }, { 1, 0, true }, { 0.4f, 2, true } },
        { { 0, 0, false }, { 1, 0, true }, { 1, 2, true }, { 0, 2, true }, { 0, 0, true }, { 0, 1, false }, { 1, 1, true } },
        { { 1, 1, false }, { 0, 1, true }, { 0, 0, true }, { 1, 0, true }, { 1, 2, true }, { 0, 2, true } },
    } };

    static bool isOnFigure(char figure, float x, float y, float width, float height, float stroke)
    {
        const auto& points = kFigures[figure - '0'];
        const auto place = [&](const PenPoint& p) { return std::pair{ stroke / 2 + p.x * (width - stroke), stroke / 2 + p.y / 2 * (height - stroke) }; };
        for (size_t i = 1; i < points.size(); i++)
        {
            if (!points[i].draw)
            {
                continue;
            }
            const auto [ax, ay] = place(points[i - 1]);
            const auto [bx, by] = place(points[i]);
            const float dx = bx - ax, dy = by - ay;
            const float t = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
            if (std::hypot(x - ax - dx * t, y - ay - dy * t) < stroke / 2)
            {
                return true;
            }
        }
        return false;
    }

    uint32_t signImage(uint16_t number, int8_t turn, int8_t rise, uint8_t half, const SignBoard& board)
    {
        const auto tenths = [](float value) { return static_cast<int8_t>(std::lround(value * 10)); };
        // 124: neither land nor houses nor roads.
        const LandKey key{ number, { 124, turn, static_cast<int8_t>(half), 0, tenths(board.width), tenths(board.height), rise, 0, 0, 0, 0, 0 } };
        return landImage(key, 0, [&]() -> uint32_t {
            const auto text = number != 0 ? std::to_string(number) : std::string{};
            // One unit across the board and one unit down on it, in pixels of the sharp world.
            const float angle = turn * 2 * 3.14159265f / 180;
            const float acrossX = 2.828427f * std::cos(angle), acrossY = -1.414214f * std::sin(angle);
            const float sine = rise / 100.0f;
            const float downX = 2.828427f * std::sin(angle) * sine, downY = 1.414214f * std::cos(angle) * sine + 2 * std::sqrt(1 - sine * sine);
            const float area = acrossX * downY - acrossY * downX;
            const auto onBoard = [&](float x, float y) { return std::pair{ (x * downY - y * downX) / area, (y * acrossX - x * acrossY) / area }; };
            // Units: as small as a number can be and still be told.
            const bool isLong = text.size() > 2;
            const float figureHeight = 1.95f, figureWidth = isLong ? 1.05f : 1.35f, stroke = isLong ? 0.27f : 0.30f, gap = isLong ? 0.45f : 0.62f;
            const float textWidth = text.size() * (figureWidth + gap) - gap;
            const float reach = std::max(board.width, textWidth) / 2;
            // Even ends, so that the small picture covers the same place.
            const float reachDown = std::max(board.height, figureHeight) / 2;
            const int reachX = (static_cast<int>(std::ceil(reach * acrossX + reachDown * std::abs(downX))) + 3) & ~1;
            const int reachY = (static_cast<int>(std::ceil(reach * std::abs(acrossY) + reachDown * downY)) + 3) & ~1;
            const int left = -reachX, top = -reachY, width = reachX * 2, height = reachY * 2;
            const int halfX = half & 1, halfY = half >> 1 & 1;
            // How much of a pixel shines, with the figures moved by a part of a pixel.
            const auto litShare = [&](int x, int y, float shiftX, float shiftY, int samples) {
                int lit = 0;
                for (int i = 0; i < samples * samples; i++)
                {
                    const auto [across, down] = onBoard(x + left - halfX - shiftX + (i % samples + 0.5f) / samples, y + top - halfY - shiftY + (i / samples + 0.5f) / samples);
                    const float along = across + textWidth / 2;
                    const auto k = static_cast<int>(std::floor(along / (figureWidth + gap)));
                    if (std::abs(down) <= figureHeight / 2 && k >= 0 && k < static_cast<int>(text.size()))
                    {
                        lit += isOnFigure(text[k], along - k * (figureWidth + gap), down + figureHeight / 2, figureWidth, figureHeight, stroke) ? 1 : 0;
                    }
                }
                return lit / static_cast<float>(samples * samples);
            };
            // The lines are as thin as a pixel: of 16 places next to each other, the one where they are clearest.
            float shiftX = 0, shiftY = 0, clearest = -1;
            for (int place = 0; place < 16 && !text.empty(); place++)
            {
                const float tryX = place % 4 * 0.25f - 0.5f, tryY = place / 4 * 0.25f - 0.5f;
                float clear = 0;
                for (int i = 0; i < width * height; i++)
                {
                    const float share = litShare(i % width, i / width, tryX, tryY, 4);
                    clear += share * share;
                }
                if (clear > clearest)
                {
                    clearest = clear;
                    shiftX = tryX;
                    shiftY = tryY;
                }
            }
            auto sharp = std::make_unique<HdImage>();
            sharp->pixels.assign(static_cast<size_t>(width) * height, 0);
            constexpr int kSamples = 8;
            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    int inside = 0;
                    for (int i = 0; i < kSamples * kSamples; i++)
                    {
                        const auto [across, down] = onBoard(x + left - halfX + (i % kSamples + 0.5f) / kSamples, y + top - halfY + (i / kSamples + 0.5f) / kSamples);
                        inside += std::abs(across) <= board.width / 2 && std::abs(down) <= board.height / 2 ? 1 : 0;
                    }
                    // Harder than the plain share, or the figures would drown in their edges.
                    const float share = std::pow(std::clamp((litShare(x, y, shiftX, shiftY, kSamples) - 0.2f) / 0.45f, 0.0f, 1.0f), 1.4f);
                    const auto shade = static_cast<size_t>(std::lround(share * (kSignShades.size() - 1)));
                    if (shade > 0 || inside * 2 > kSamples * kSamples)
                    {
                        sharp->pixels[static_cast<size_t>(y) * width + x] = kSignShades[shade];
                    }
                }
            }
            sharp->element = {};
            sharp->element.offset = sharp->pixels.data();
            sharp->element.width = static_cast<int16_t>(width);
            sharp->element.height = static_cast<int16_t>(height);
            sharp->element.xOffset = static_cast<int16_t>(left);
            sharp->element.yOffset = static_cast<int16_t>(top);
            sharp->element.flags = G1ElementFlags::hasTransparency;
            // The small one is only asked for its size.
            auto img = std::make_unique<HdImage>();
            img->pixels.resize(static_cast<size_t>(width / 2) * (height / 2));
            for (int y = 0; y < height / 2; y++)
            {
                for (int x = 0; x < width / 2; x++)
                {
                    img->pixels[static_cast<size_t>(y) * (width / 2) + x] = sharp->pixels[static_cast<size_t>(y) * 2 * width + x * 2];
                }
            }
            img->element = sharp->element;
            img->element.offset = img->pixels.data();
            img->element.width /= 2;
            img->element.height /= 2;
            img->element.xOffset /= 2;
            img->element.yOffset /= 2;
            return keepLand(key, { 0, std::move(img), std::move(sharp), true }, 0);
        });
    }

    std::optional<uint8_t> signBackground(uint32_t imageIndex)
    {
        if (imageIndex < kFirstLandImage)
        {
            return std::nullopt;
        }
        return landFacts(imageIndex).isSign ? std::optional(kSignBackground) : std::nullopt;
    }

    // Caller holds the unique locks of _cacheMutex, _lightMutex and _landMutex. Forgets what is known by the
    // numbers of these pictures: they will be given to others.
    template<typename Gone>
    static void forgetLand(Gone&& gone)
    {
        const auto isGone = [&](uint32_t image) { return image >= kFirstLandImage && gone(image); };
        std::erase_if(_byIndex, [&](const auto& entry) { return isGone(entry.first); });
        std::erase_if(_landDoubled, [&](const auto& entry) { return isGone(entry.first); });
        std::erase_if(_lightByIndex, [&](const auto& entry) { return isGone(entry.first); });
        std::erase_if(_skyByIndex, [&](const auto& entry) { return isGone(entry.first); });
        std::erase_if(_landByCorners, [&](const auto& entry) {
            const auto& [key, image] = entry;
            uint32_t snow = 0;
            for (size_t i = 0; key.steps[0] == 127 && i < 4; i++) // see snowedLandImage()
            {
                snow |= static_cast<uint32_t>(static_cast<uint8_t>(key.steps[5 + i])) << (i * 8);
            }
            return isGone(image) || isGone(key.image) || isGone(snow);
        });
        _changes++;
    }

    bool trimLandImages()
    {
        // To throw them all away meant to make thousands anew at once, and the game stood still. So when there
        // are many a new round begins, and some pictures later those nobody has asked for in it are thrown away.
        constexpr int kRoundLength = 200; // pictures, or parts of them
        constexpr size_t kRoom = 0x1000;  // new ones at least, before the next round
        constexpr size_t kManyStages = 0x6000; // more than a third of the numbers, and more than 100 MB
        {
            // Half loaded vehicles, one picture per ton and direction: they add up over the years.
            std::shared_lock lock(_cacheMutex);
            if (_stageImages.size() >= kManyStages && _cacheGeneration == _rangesGeneration)
            {
                _rangesGeneration++;
                _changes++;
            }
        }
        static int left = 0;
        static size_t many = kManyLandImages;
        const auto count = landImageCount();
        if (count != 0 && _landGeneration != imagesGeneration())
        {
            std::scoped_lock locks(_cacheMutex, _lightMutex, _landMutex);
            forgetLand([](uint32_t) { return true; });
            checkLandGeneration();
            left = 0;
            many = kManyLandImages;
            return true;
        }
        if (left == 0)
        {
            if (count >= many)
            {
                _landRound++;
                _changes++; // the threads ask again
                left = kRoundLength;
            }
            return false;
        }
        if (--left != 0 && count < kMaxLandImages - 0x800)
        {
            return false;
        }
        left = 0;
        std::scoped_lock locks(_cacheMutex, _lightMutex, _landMutex);
        const auto round = _landRound.load();
        const auto isOld = [&](uint32_t image) { return _landUsed[image - kFirstLandImage] != round; };
        forgetLand(isOld);
        _landFree.clear();
        for (uint32_t place = 0; place < _landImages.size(); place++)
        {
            if (isOld(kFirstLandImage + place))
            {
                _landImages[place] = {};
                _landFree.push_back(place);
            }
        }
        many = std::min<size_t>(std::max<size_t>(kManyLandImages, _landImages.size() - _landFree.size() + kRoom), kMaxLandImages - 0x1000);
        return true;
    }

    bool isLandImage(uint32_t imageIndex)
    {
        return imageIndex >= kFirstLandImage;
    }

    size_t landImageCount()
    {
        std::shared_lock lock(_landMutex);
        return _landImages.size() - _landFree.size();
    }

    const G1Element* landElement(uint32_t imageIndex)
    {
        if (imageIndex < kFirstLandImage)
        {
            return nullptr;
        }
        return landFacts(imageIndex).element;
    }

    // Caller holds the unique lock of _cacheMutex.
    static const G1Element* doubledLand(uint32_t imageIndex)
    {
        const auto* land = landElement(imageIndex);
        if (land == nullptr)
        {
            return nullptr;
        }
        // Shared, not moved: light and snow on this piece of land are still worked out from it.
        auto sharp = sharpOfLand(imageIndex);
        auto& kept = _landDoubled[imageIndex];
        kept = sharp.element() != nullptr ? std::move(sharp) : SharpPicture(makeDoubled(*land));
        const auto* result = kept.element();
        _byIndex.emplace(imageIndex, result);
        return result;
    }

    uint32_t objectImageOf(uint32_t imageIndex)
    {
        if (imageIndex < kFirstStageImage)
        {
            return imageIndex;
        }
        if (imageIndex >= kFirstLandImage)
        {
            return landFacts(imageIndex).original;
        }
        std::shared_lock lock(_cacheMutex);
        const auto slot = imageIndex - kFirstStageImage;
        return slot < _stageImages.size() ? _stageImages[slot].fullImage : imageIndex;
    }

    static const G1Element* sharpOne(uint32_t imageIndex)
    {
        {
            std::shared_lock lock(_cacheMutex);
            if (_cacheGeneration == _rangesGeneration)
            {
                if (auto it = _byIndex.find(imageIndex); it != _byIndex.end())
                {
                    return it->second;
                }
            }
        }
        if (imageIndex >= kFirstLandImage)
        {
            sharpOfLand(imageIndex).element(); // made here, before the lock, so that the threads do not wait for each other
        }
        std::unique_lock lock(_cacheMutex);
        if (_cacheGeneration != _rangesGeneration)
        {
            // Objects were (re)loaded: image numbers mean something else now.
            clearCache();
            _cacheGeneration = _rangesGeneration;
        }
        if (auto it = _byIndex.find(imageIndex); it != _byIndex.end())
        {
            return it->second;
        }
        if (imageIndex >= kFirstLandImage)
        {
            return doubledLand(imageIndex);
        }
        return imageIndex >= kFirstStageImage ? stagePicture(imageIndex) : pictureOf(imageIndex);
    }

    const G1Element* hdElement(uint32_t imageIndex)
    {
        thread_local Remembered<uint32_t, const G1Element*, 8192, ImageHash> known;
        return known.get(imageIndex, [&] { return sharpOne(imageIndex); });
    }

    const G1Element* hdElementOf(const G1Element* original)
    {
        if (original == nullptr)
        {
            return nullptr;
        }
        std::unique_lock lock(_cacheMutex);
        auto& slot = _doubled[original];
        if (!slot)
        {
            slot = makeDoubled(*original);
        }
        return &slot->element;
    }

    int32_t entityMargin()
    {
        return enabled() ? 4 : 0;
    }

    // Without packs the sharp world would only show every old picture doubled, at the price of a
    // slower game. Looked up once: packs are put there while the game is not running.
    bool packsInstalled()
    {
        static const bool installed = []() {
            std::error_code ec;
            for (const auto& entry : fs::directory_iterator(packFolder(), ec))
            {
                if (entry.path().extension() == ".hdp")
                {
                    return true;
                }
            }
            return false;
        }();
        return installed;
    }

    bool enabled()
    {
        static int envState = -2;
        if (envState == -2)
        {
            const char* env = std::getenv("OPENLOCO_HD");
            envState = env == nullptr ? -1 : (*env == '1' ? 1 : 0);
        }
        if (envState >= 0)
        {
            return envState == 1;
        }
        return Config::get().hdWorld && packsInstalled();
    }

    std::pair<uint32_t, uint32_t> counts()
    {
        std::shared_lock lock(_cacheMutex);
        return { _fromPack, _fromDoubling };
    }

    static bool _dumpDone = false;

    // One sprite as it is stored: raw palette indices (company colour slots untouched), 0 is
    // transparent.
    static void dumpImage(uint32_t imageIndex, const fs::path& file, std::ostream& meta, uint32_t localIndex)
    {
        const auto* element = getG1Element(imageIndex);
        if (element == nullptr || element->width <= 0 || element->height <= 0 || element->width > 2048 || element->height > 2048)
        {
            return;
        }
        std::vector<uint8_t> bits(static_cast<size_t>(element->width) * element->height, 0);
        RenderTarget rt{};
        rt.bits = bits.data();
        rt.width = element->width;
        rt.height = element->height;
        auto& ctx = getDrawingEngine().getDrawingContext();
        ctx.pushRenderTarget(rt);
        ctx.drawImage(Ui::Point(-element->xOffset, -element->yOffset), ImageId(imageIndex));
        ctx.popRenderTarget();
        Ui::saveRenderTargetTo(rt, file.u8string());
        meta << fmt::format("{} {} {} {} {} {}\n", localIndex, element->width, element->height, element->xOffset, element->yOffset, static_cast<uint32_t>(element->flags));
    }

    void dumpIfRequested()
    {
        if (_dumpDone || SceneManager::isTitleMode())
        {
            return;
        }
        _dumpDone = true;
        const char* namesEnv = std::getenv("OPENLOCO_SPRITEDUMP");
        if (namesEnv == nullptr || *namesEnv == '\0')
        {
            return;
        }
        const char* dirEnv = std::getenv("OPENLOCO_SPRITEDUMP_DIR");
        const fs::path root = dirEnv != nullptr && *dirEnv != '\0' ? fs::u8path(dirEnv) : Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "spritedump";

        std::vector<std::string> wanted;
        std::stringstream list(namesEnv);
        for (std::string item; std::getline(list, item, ',');)
        {
            if (!item.empty())
            {
                wanted.push_back(item);
            }
        }

        // Vehicles the save does not use (wagons, aircraft, ships) are loaded for the dump;
        // the dump run is a tool start and is never saved afterwards.
        {
            std::vector<std::string> missing;
            {
                std::shared_lock lock(_rangesMutex);
                for (const auto& name : wanted)
                {
                    const bool loaded = name == "G1" || std::any_of(_ranges.begin(), _ranges.end(), [&](const auto& r) { return r.second.name == name; });
                    if (!loaded)
                    {
                        missing.push_back(name);
                    }
                }
            }
            bool any = false;
            for (const auto& pair : ObjectManager::getAvailableObjects(ObjectType::vehicle))
            {
                auto n = pair.object._header.getName();
                while (!n.empty() && (n.back() == ' ' || n.back() == 0))
                {
                    n.remove_suffix(1);
                }
                if (std::find(missing.begin(), missing.end(), std::string(n)) == missing.end())
                {
                    continue;
                }
                if (ObjectManager::load(pair.object._header))
                {
                    any = true;
                }
                else
                {
                    Logging::info("SPRITEDUMP: could not load {}", n);
                }
            }
            if (any)
            {
                ObjectManager::reloadAll();
            }
        }

        std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> jobs;
        {
            std::shared_lock lock(_rangesMutex);
            // Always a list of what is loaded, to find the names.
            fs::create_directories(root);
            std::ofstream index(root / "objects.txt");
            for (const auto& [first, range] : _ranges)
            {
                index << fmt::format("{} {} {}\n", range.name, first, range.count);
            }
            for (const auto& name : wanted)
            {
                if (name == "G1")
                {
                    jobs.push_back({ name, { 0, G1ExpectedCount::kDisc } });
                    continue;
                }
                bool found = false;
                for (const auto& [first, range] : _ranges)
                {
                    if (range.name == name)
                    {
                        jobs.push_back({ name, { first, range.count } });
                        found = true;
                        break;
                    }
                }
                if (!found)
                {
                    Logging::info("SPRITEDUMP: {} is not loaded", name);
                }
            }
        }
        for (const auto& [name, span] : jobs)
        {
            const auto folder = root / name;
            fs::create_directories(folder);
            std::ofstream meta(folder / "meta.txt");
            meta << "# index width height xOffset yOffset flags\n";
            for (uint32_t i = 0; i < span.second; i++)
            {
                dumpImage(span.first + i, folder / fmt::format("{:05}.png", i), meta, i);
            }
            Logging::info("SPRITEDUMP: {} images of {} in {}", span.second, name, folder.u8string());
        }
    }
}
