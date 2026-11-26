#include "FoodBrands.h"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Logging.h"
#include "Map/IndustryElement.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Objects/IndustryObject.h"
#include "Objects/ObjectManager.h"
#include "World/Industry.h"
#include "World/IndustryManager.h"
#include "World/TownManager.h"
#include <array>
#include <cstring>
#include <fmt/format.h>
#include <string>

namespace OpenLoco::FoodBrands
{
    using namespace OpenLoco::Diagnostics;

    struct Brand
    {
        const char* name;
        Colour colour;
    };

    // Look-alike names on purpose (the players asked for "Lidl, Kaufland and co" in spirit,
    // not for the trademarks). The order is the order in which a fresh map hands them out.
    static constexpr std::array<Brand, 7> kBrands = { {
        { "Lidel", Colour::blue },
        { "Kaufmann", Colour::red },
        { "Aldo", Colour::orange },
        { "Rewo", Colour::darkRed },
        { "Edeca", Colour::yellow },
        { "Netta", Colour::darkYellow },
        { "Pennie", Colour::mutedRed },
    } };

    // The original "Food Processing Plant" industry object.
    static constexpr std::string_view kFoodPlantObject = "FOODPROC";

    bool isFoodPlant(uint8_t industryObjectId)
    {
        if (ObjectManager::get<IndustryObject>(industryObjectId) == nullptr)
        {
            return false;
        }
        const auto& header = ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::industry, industryObjectId });
        return header.getName() == kFoodPlantObject;
    }

    Colour colourOf(uint8_t brand)
    {
        return kBrands[brand % kBrands.size()].colour;
    }

    std::optional<uint8_t> brandOf(const Industry& industry)
    {
        if (!StringManager::isUserString(industry.name))
        {
            return std::nullopt;
        }
        const std::string_view text = StringManager::getUserString(industry.name - StringManager::kUserStringsStart);
        for (uint8_t i = 0; i < kBrands.size(); i++)
        {
            const std::string_view brand = kBrands[i].name;
            if (text.size() > brand.size() && text.substr(0, brand.size()) == brand && text[brand.size()] == ' ')
            {
                return i;
            }
        }
        return std::nullopt;
    }

    uint8_t chooseBrand()
    {
        std::array<uint32_t, kBrands.size()> counts{};
        for (const auto& industry : IndustryManager::industries())
        {
            if ((industry.flags & IndustryFlags::isGhost) != IndustryFlags::none || !isFoodPlant(industry.objectId))
            {
                continue;
            }
            if (const auto brand = brandOf(industry))
            {
                counts[*brand]++;
            }
        }
        uint8_t best = 0;
        for (uint8_t i = 1; i < kBrands.size(); i++)
        {
            if (counts[i] < counts[best])
            {
                best = i;
            }
        }
        return best;
    }

    static void recolour(const Industry& industry, Colour colour)
    {
        const auto id = industry.id();
        for (auto i = 0; i < industry.numTiles && i < static_cast<int>(std::size(industry.tiles)); i++)
        {
            const auto& tile = industry.tiles[i];
            const bool isMultiTile = (tile.z & 0x8000) != 0;
            const auto base = World::Pos2(tile.x, tile.y);
            for (auto j = 0; j < (isMultiTile ? 4 : 1); j++)
            {
                const auto pos = base + World::kOffsets[j];
                if (!World::validCoords(pos))
                {
                    continue;
                }
                for (auto& el : World::TileManager::get(pos))
                {
                    auto* elIndustry = el.as<World::IndustryElement>();
                    if (elIndustry != nullptr && elIndustry->industryId() == id)
                    {
                        elIndustry->setColour(colour);
                    }
                }
            }
        }
    }

    void applyBrand(Industry& industry, uint8_t brand)
    {
        brand = static_cast<uint8_t>(brand % kBrands.size());

        char townName[256]{};
        if (const auto* town = TownManager::get(industry.town); town != nullptr)
        {
            StringManager::formatString(townName, sizeof(townName), town->name);
        }

        // Free the old name first: it may be a user string itself ("... 2" for the second plant
        // in a town), and its slot is as good as any for the new one.
        if (StringManager::isUserString(industry.name))
        {
            StringManager::emptyUserString(industry.name);
        }

        StringId newName = StringIds::empty;
        for (int n = 1; n < 100 && newName == StringIds::empty; n++)
        {
            auto text = n == 1 ? fmt::format("{} {}", kBrands[brand].name, townName)
                               : fmt::format("{} {} {}", kBrands[brand].name, townName, n);
            newName = StringManager::userStringAllocate(text.data(), true);
        }
        if (newName == StringIds::empty)
        {
            // Every user string slot is taken: keep the object's own name rather than none.
            industry.name = industry.getObject()->var_02;
            Logging::warn("FOOD-BRAND: no free name for industry {}, keeping the plain name", enumValue(industry.id()));
            return;
        }
        industry.name = newName;
        recolour(industry, kBrands[brand].colour);
    }

    void applyToExistingIndustries()
    {
        uint32_t branded = 0;
        for (auto& industry : IndustryManager::industries())
        {
            if ((industry.flags & IndustryFlags::isGhost) != IndustryFlags::none || !isFoodPlant(industry.objectId) || brandOf(industry))
            {
                continue;
            }
            applyBrand(industry, chooseBrand());
            branded++;
        }
        if (branded != 0)
        {
            Logging::info("FOOD-BRAND: {} food processing plants of an older world got a brand", branded);
        }
    }
}
