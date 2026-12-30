#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace OpenLoco::Gfx::Hd
{
    // Changes whenever an answer of the functions in HdSprites.h may have become wrong: objects or the pack
    // folder are new, pictures were thrown away, the sharp world was switched. Cheap, takes no lock.
    uint64_t answersVersion();

    // The painting threads ask the same few things for every sprite of every picture. With a lock around
    // each answer they mostly waited for each other (29.12.2026: 82 ms for a picture at night, zoomed out),
    // so every thread keeps the answers it got: use it thread_local. A new one replaces another in its place.
    template<typename Key, typename Value, size_t kPlaces, typename Hash = std::hash<Key>>
    class Remembered
    {
        static_assert((kPlaces & (kPlaces - 1)) == 0);

        struct Entry
        {
            uint64_t version = 0;
            Key key{};
            Value value{};
        };
        std::vector<Entry> _entries = std::vector<Entry>(kPlaces);

    public:
        template<typename Ask>
        Value get(const Key& key, Ask&& ask)
        {
            const auto version = answersVersion(); // before asking: if it changes meanwhile, the answer does not count
            auto& entry = _entries[Hash{}(key) & (kPlaces - 1)];
            if (entry.version == version && entry.key == key)
            {
                return entry.value;
            }
            const Value value = ask();
            entry = Entry{ version, key, value };
            return value;
        }
    };

    struct ImageHash
    {
        size_t operator()(uint32_t image) const { return image ^ image >> 12; }
    };
}
