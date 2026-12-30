#include "PaintBuilding.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Graphics/HdSprites.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/Weather.h"
#include "Map/BuildingElement.h"
#include "Map/SurfaceElement.h"
#include "Objects/BuildingObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/ScaffoldingObject.h"
#include "Paint.h"
#include "Scenario/ScenarioManager.h"
#include "Ui/ViewportInteraction.h"
#include "World/Industry.h"
#include "World/TownManager.h"
#include <algorithm>
#include <array>

namespace OpenLoco::Paint
{
    uint8_t snowOnBuildingsHere(const PaintSession& session)
    {
        const auto pos = session.getUnkPosition();
        const auto* surface = World::TileManager::get(pos).surface();
        return Weather::snowOnHouse(surface != nullptr ? surface->snowCoverage() : 0, pos.x, pos.y);
    }

    // TODO: Docks, Airport, Building, Industry all have very similar code...

    constexpr World::Pos3 kImageOffsetBase1x1 = { 16, 16, 0 };
    constexpr World::Pos3 kImageOffsetBase2x2 = { 0, 0, 0 };
    constexpr World::Pos3 kBBOffsetBase1x1 = { 3, 3, 0 };
    constexpr World::Pos3 kBBOffsetBase2x2 = { -8, -8, 0 };
    constexpr World::Pos3 kBBSizeBase1x1 = { 26, 26, 0 };
    constexpr World::Pos3 kBBSizeBase2x2 = { 38, 38, 0 };

    // 28.12.2026: the HD pack may hold several houses for one object, so that a village is not the same
    // house again and again. Every town has a choice of them that is its own, the same house comes again
    // only some way off, and eye-catchers are rare. It depends on the place alone and is only paint: the
    // map, saves and the network know nothing of it.
    static std::optional<uint32_t> houseDesignHere(const World::TilePos2 pos, const BuildingObject& buildingObj)
    {
        constexpr uint32_t kMost = 50;
        constexpr uint32_t kFewest = 8, kSeveral = 14; // so many of them a town has, more if there are more to choose from
        constexpr uint32_t kLandmarkEvery = 29;        // plots
        const auto known = Gfx::Hd::houseDesigns(buildingObj.image);
        if (known.common == 0 && known.landmarks == 0)
        {
            return std::nullopt;
        }
        // x + step * y, modulo n, gives every number once in n plots. The step that keeps the same number
        // as far apart as possible, for each n.
        static const auto kSteps = [] {
            std::array<uint8_t, kMost + 1> steps{};
            for (int n = 2; n <= static_cast<int>(kMost); n++)
            {
                int widest = 0;
                for (int step = 1; step < n; step++)
                {
                    int nearest = n * n;
                    for (int y = 0; y <= 8; y++)
                    {
                        for (int x = -8; x <= 8; x++)
                        {
                            if ((x != 0 || y != 0) && (x + step * y) % n == 0)
                            {
                                nearest = std::min(nearest, x * x + y * y);
                            }
                        }
                    }
                    if (nearest > widest)
                    {
                        widest = nearest;
                        steps[n] = static_cast<uint8_t>(step);
                    }
                }
            }
            return steps;
        }();
        const auto mixed = [](uint32_t a, uint32_t b) {
            uint32_t h = a * 0x9E3779B1U ^ (b + 0x7F4A7C15U) * 0x85EBCA6BU;
            h = (h ^ h >> 15) * 0x2C1B3C6DU;
            return h ^ h >> 13;
        };
        const auto nearestTown = TownManager::getClosestTownAndDensity(World::toWorldSpace(pos));
        const uint32_t town = nearestTown.has_value() ? enumValue(nearestTown->first) + 1 : 0;
        const auto slotOf = [&](uint32_t n) { return (pos.x + kSteps[n] * pos.y + mixed(town, n)) % n; };
        if (known.landmarks != 0 && slotOf(kLandmarkEvery) == 0)
        {
            return Gfx::Hd::kFirstLandmark + mixed(town, pos.x * 3 + pos.y) % known.landmarks;
        }
        const uint32_t count = std::min(known.common + 1U, kMost);
        std::array<uint8_t, kMost> designs{};
        for (uint32_t i = 0; i < count; i++)
        {
            designs[i] = static_cast<uint8_t>(i);
        }
        const uint32_t few = std::clamp(count * 3 / 5, std::min(count, kFewest), kSeveral);
        for (uint32_t i = 0; i < few; i++)
        {
            std::swap(designs[i], designs[i + mixed(town, i) % (count - i)]);
        }
        return designs[few > 1 ? slotOf(few) : 0];
    }

    static void paintBuildingBuilding(PaintSession& session, const World::BuildingElement& elBuilding, const BuildingObject& buildingObj, const World::Pos3& imageOffset, const World::Pos3& bbOffset, const World::Pos3& bbSize, const ImageId& baseColour, const uint8_t rotation, const bool isMultiTile)
    {
        // 0xE0C3A0
        auto ticks = ScenarioManager::getScenarioTicks();
        uint8_t numSections = 0xF0; // 0xF0 represents all sections completed
        // Only used when under construction
        uint8_t sectionProgress = 0;
        if (!elBuilding.isConstructed())
        {
            ticks = 0;
            numSections = elBuilding.age();
            sectionProgress = elBuilding.unk5u();
        }

        uint32_t variation = elBuilding.variation();
        const auto parts = buildingObj.getBuildingParts(variation);

        // 0x00525D4F
        uint8_t totalSectionHeight = 0;
        if (numSections != 0xF0)
        {
            int8_t sectionCount = numSections;
            const auto partHeights = buildingObj.getBuildingPartHeights();
            for (const auto part : parts)
            {
                totalSectionHeight += partHeights[part];
                sectionCount--;
                if (sectionCount == -1)
                {
                    totalSectionHeight = std::max<uint8_t>(1, totalSectionHeight);
                    break;
                }
            }
        }
        // 0x00525D30 (note this should be combined with a applyGhostToImage)
        const auto scaffoldingColour = buildingObj.scaffoldingColour;

        const auto scaffSegType = buildingObj.scaffoldingSegmentType;
        if (totalSectionHeight != 0 && scaffSegType != 0xFF)
        {
            const auto* scaffObj = ObjectManager::get<ScaffoldingObject>();
            const auto segmentHeight = scaffObj->segmentHeights[scaffSegType];
            const auto& scaffImages = isMultiTile ? getScaffoldingImages(scaffSegType).get2x2() : getScaffoldingImages(scaffSegType).get1x1();
            uint32_t baseScaffImageIdx = scaffObj->image;
            ImageId baseScaffImage{};
            if (elBuilding.isGhost())
            {
                baseScaffImage = Gfx::applyGhostToImage(baseScaffImageIdx);
                // TODO: apply company colour if playerCompanyID != elTrack.owner()?
            }
            else
            {
                baseScaffImage = ImageId(baseScaffImageIdx, scaffoldingColour);
            }
            ImageId scaffImage = baseScaffImage.withIndexOffset(scaffImages.back);
            auto segmentImageOffset = imageOffset;
            for (coord_t remainingHeight = totalSectionHeight; remainingHeight > 0; remainingHeight -= segmentHeight, segmentImageOffset.z += segmentHeight)
            {
                session.addToPlotListAsChild(scaffImage, segmentImageOffset, bbOffset, bbSize);
            }
        }

        int8_t sectionCount = numSections;
        auto sectionImageOffset = imageOffset;
        const auto partHeights = buildingObj.getBuildingPartHeights();
        const auto partAnimations = buildingObj.getBuildingPartAnimations();
        // 28.12.2026: snow on the ground lies on roofs and in gardens as well.
        const uint8_t snow = elBuilding.isGhost() ? 0 : snowOnBuildingsHere(session);
        const bool isPlain = !elBuilding.isGhost() && buildingObj.numElevatorSequences == 0 && !buildingObj.hasFlags(BuildingObjectFlags::isHeadquarters);
        const auto origin = World::toTileSpace(session.getUnkPosition() - getBuildingTileOffsets(isMultiTile)[elBuilding.sequenceIndex()].pos);
        const auto design = isPlain ? houseDesignHere(origin, buildingObj) : std::nullopt;
        size_t partNumber = 0;
        for (const auto part : parts)
        {
            const bool isGround = partNumber == 0;
            const bool isRoof = ++partNumber == parts.size();
            if (sectionCount == -1)
            {
                break;
            }
            const auto partAnimation = partAnimations[part];
            auto adjustedPart = part;

            auto frameMask = partAnimation.numFrames - 1;
            auto cl = partAnimation.animationSpeed & 0x7F;
            auto tickThing = ticks >> cl;
            if (partAnimation.animationSpeed & (1 << 7))
            {
                auto pos = World::toTileSpace(session.getUnkPosition());
                tickThing += pos.x * 5;
                tickThing += pos.y * 3;
            }
            adjustedPart += frameMask & tickThing;

            const auto sectionHeight = partHeights[adjustedPart];
            uint32_t imageIdx = adjustedPart * 4 + buildingObj.image + rotation;
            if (!elBuilding.isGhost())
            {
                // The same storey once more: another picture of it, if there is one.
                const auto sameBelow = isGround || isRoof ? 0 : std::count(parts.begin(), parts.begin() + (partNumber - 1), part);
                imageIdx = Gfx::Hd::houseImage(imageIdx, design, static_cast<uint32_t>(sameBelow));
            }
            ImageId image = baseColour.withIndex(snow != 0 && (isGround || isRoof) ? Gfx::Hd::snowedHouseImage(imageIdx, snow, isGround ? Gfx::Hd::SnowOn::ground : Gfx::Hd::SnowOn::roof) : imageIdx);
            if (sectionCount == 0 && !baseColour.isBlended())
            {
                image = image.withNoiseMask((sectionProgress + 1) & 0x7);
            }
            session.addToPlotListAsChild(image, sectionImageOffset, bbOffset, bbSize);
            sectionImageOffset.z += sectionHeight;
            sectionCount--;
        }
        if (totalSectionHeight != 0 && scaffSegType != 0xFF)
        {
            const auto* scaffObj = ObjectManager::get<ScaffoldingObject>();
            const auto segmentHeight = scaffObj->segmentHeights[scaffSegType];
            const auto& scaffImages = isMultiTile ? getScaffoldingImages(scaffSegType).get2x2() : getScaffoldingImages(scaffSegType).get1x1();
            uint32_t baseScaffImageIdx = scaffObj->image;
            ImageId baseScaffImage{};
            if (elBuilding.isGhost())
            {
                baseScaffImage = Gfx::applyGhostToImage(baseScaffImageIdx);
            }
            else
            {
                baseScaffImage = ImageId(baseScaffImageIdx, scaffoldingColour);
            }
            auto scaffImage = baseScaffImage.withIndexOffset(scaffImages.front);
            auto segmentImageOffset = imageOffset;
            for (coord_t remainingHeight = totalSectionHeight; remainingHeight > 0; remainingHeight -= segmentHeight, segmentImageOffset.z += segmentHeight)
            {
                session.addToPlotListAsChild(scaffImage, segmentImageOffset, bbOffset, bbSize);
            }
            scaffImage = baseScaffImage.withIndexOffset(scaffImages.getRoof(rotation));
            session.addToPlotListAsChild(scaffImage, segmentImageOffset, bbOffset, bbSize);
        }

        if (totalSectionHeight == 0)
        {
            for (auto animIdx = 0; animIdx < buildingObj.numElevatorSequences; ++animIdx)
            {
                auto sequence = buildingObj.getElevatorHeightSequence(animIdx);
                auto tickThing = ScenarioManager::getScenarioTicks() / 2;
                auto pos = World::toTileSpace(session.getUnkPosition());
                tickThing += pos.x * 8;
                tickThing += pos.y * 8;
                // Sequence is always a power of 2 so (& -1) is like modulo
                const auto seqIdx = tickThing & (sequence.size() - 1);
                const auto elevatorHeight = sequence[seqIdx];

                const auto image = baseColour.withIndex(buildingObj.image + buildingObj.numParts * 4 + animIdx * 4 + rotation);

                const auto offset = imageOffset + World::Pos3(0, 0, elevatorHeight);
                session.addToPlotListAsChild(image, offset, bbOffset, bbSize);
            }
        }
    }

    // 0x0042C6C4
    void paintBuilding(PaintSession& session, const World::BuildingElement& elBuilding)
    {
        session.setItemType(Ui::ViewportInteraction::InteractionItem::building);
        auto* buildingObj = elBuilding.getObject();
        if (buildingObj->hasFlags(BuildingObjectFlags::isHeadquarters))
        {
            session.setItemType(Ui::ViewportInteraction::InteractionItem::headquarterBuilding);
        }

        ImageId baseColour(0, elBuilding.colour());
        if (elBuilding.isGhost())
        {
            session.setItemType(Ui::ViewportInteraction::InteractionItem::noInteraction);
            baseColour = Gfx::applyGhostToImage(0);
        }
        // Combine this with any imageId
        const uint8_t rotation = (session.getRotation() + elBuilding.rotation()) & 0x3;

        // 0x00525D4E
        const int16_t bbLengthZ = std::min(elBuilding.clearHeight() - elBuilding.baseHeight(), 128) - 2;

        // 0x00525D18
        const auto variation = elBuilding.variation();

        const auto baseHeight = elBuilding.baseHeight();

        bool isMultiTile = buildingObj->hasFlags(BuildingObjectFlags::largeTile);

        // Note: Image offsets will change as you move up the building but bboffset/size does not
        const World::Pos3 imageOffset = (isMultiTile ? kImageOffsetBase2x2 : kImageOffsetBase1x1) + World::Pos3{ 0, 0, baseHeight };
        const World::Pos3 bbOffset = (isMultiTile ? kBBOffsetBase2x2 : kBBOffsetBase1x1) + World::Pos3{ 0, 0, baseHeight };
        const World::Pos3 bbSize = (isMultiTile ? kBBSizeBase2x2 : kBBSizeBase1x1) + World::Pos3{ 0, 0, bbLengthZ };

        session.resetLastPS(); // Odd...
        if (buildingObj->hasFlags(BuildingObjectFlags::hasShadows))
        {
            if (session.getRenderTarget()->zoomLevel <= 1)
            {
                const auto shadowImageOffset = (buildingObj->numParts + buildingObj->numElevatorSequences + variation) * 4 + buildingObj->image + rotation;
                const ImageId shadowImage = ImageId(shadowImageOffset).withTranslucency(Colours::getShadow(Colour::orange));
                if (isMultiTile)
                {
                    session.addToPlotListAsChild(shadowImage, imageOffset, bbOffset, bbSize);
                }
                else
                {
                    session.addToPlotListAsChild(shadowImage, imageOffset, bbOffset, bbSize);
                }
            }
        }

        if (isMultiTile)
        {
            const auto sequenceIndex = elBuilding.sequenceIndex();
            // Only the front of the 2x2 area will draw. Images are sized to overlap into the other tiles.
            if ((sequenceIndex ^ (1 << 1)) == ((-session.getRotation()) & 0x3))
            {
                paintBuildingBuilding(session, elBuilding, *buildingObj, imageOffset, bbOffset, bbSize, baseColour, rotation, isMultiTile);
            }
            session.setSegmentsSupportHeight(SegmentFlags::all, 0xFFFF, 0);
            session.setGeneralSupportHeight(0xFFFF, 0); // TODO: Check if this works previously would not set slope to zero
        }
        else
        {
            paintBuildingBuilding(session, elBuilding, *buildingObj, imageOffset, bbOffset, bbSize, baseColour, rotation, isMultiTile);
        }
    }
}
