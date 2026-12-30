#pragma once

#include <cstdint>

namespace OpenLoco::World
{
    struct BuildingElement;
}
namespace OpenLoco::Paint
{
    struct PaintSession;

    // How deep the snow lies on the buildings of the tile being drawn, see Hd::snowedHouseImage.
    uint8_t snowOnBuildingsHere(const PaintSession& session);
    void paintBuilding(PaintSession& session, const World::BuildingElement& elBuilding);
}
