#pragma once

#include "Graphics/Colour.h"
#include "Types.hpp"
#include <cstdint>
#include <optional>

namespace OpenLoco
{
    struct Industry;
}

// Multiplayer edition: grocery brands for the food processing plant.
//
// Every food processing plant (object FOODPROC) becomes a branch of one of a handful of
// made-up grocery chains, with the chain's name and colour - "Kaufmann Bergstadt" in red,
// "Lidel Talheim" in blue. They all work exactly like the original plant; only the name and
// the colour of the buildings differ.
//
// The name is a user string, the same mechanism the game already uses to tell two plants in
// one town apart: a user string carries the whole finished name, so every window, the map and
// the news show it without any change there. Name and colour are chosen inside the simulation
// from shared state only (which brands the existing plants carry), so both machines agree.
namespace OpenLoco::FoodBrands
{
    bool isFoodPlant(uint8_t industryObjectId);

    // The brand the next new plant gets: the one fewest existing plants carry.
    uint8_t chooseBrand();

    Colour colourOf(uint8_t brand);

    std::optional<uint8_t> brandOf(const Industry& industry);

    // Gives the industry its brand name (frees a previous user string name) and repaints it.
    void applyBrand(Industry& industry, uint8_t brand);

    // After loading a world: brands every food processing plant that has none yet, so games
    // started before v4.0 get them too. Does nothing on a world that is already branded, which
    // is what the client receives from the host.
    void applyToExistingIndustries();
}
