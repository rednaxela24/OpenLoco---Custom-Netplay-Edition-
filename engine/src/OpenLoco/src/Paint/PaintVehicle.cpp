#include "PaintVehicle.h"
#include "Config.h"
#include "Graphics/Colour.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "Paint.h"
#include "Graphics/Lights.h"
#include "Map/TileManager.h"
#include "Objects/CargoObject.h"
#include "Vehicles/VehicleHead.h"
#include "Ui/ViewportInteraction.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleDraw.h"
#include "World/CompanyManager.h"
#include <OpenLoco/Math/Trigonometry.hpp>
#include <cmath>
#include <optional>

using namespace OpenLoco::Vehicles;

namespace OpenLoco::Paint
{

    // v4.13: head- and tail lights. Until v4.12 every vehicle had one round headlight pool on
    // its front bogie - a truck looked like it had a single lamp, and with many vehicles the
    // pools merged into one bright carpet. Now: a lamp on each side of the nose (one for old
    // locomotives), a smaller beam on the ground ahead, and two red lamps at the rear of the
    // last car. "Ahead" and "sideways" come from the car's own bogies (front minus back), so
    // they are right in every direction and on every slope.
    struct CarAxis
    {
        World::Pos3 front;
        World::Pos3 back;
        float ux = 0, uy = 0; // unit vector back -> front, in world x/y
        bool valid = false;
    };

    static CarAxis axisOf(const Vehicles::Car& car)
    {
        CarAxis axis{};
        if (car.front == nullptr || car.back == nullptr)
        {
            return axis;
        }
        axis.front = car.front->position;
        axis.back = car.back->position;
        const float dx = static_cast<float>(axis.front.x - axis.back.x);
        const float dy = static_cast<float>(axis.front.y - axis.back.y);
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1.0f)
        {
            return axis;
        }
        axis.ux = dx / len;
        axis.uy = dy / len;
        axis.valid = true;
        return axis;
    }

    static World::Pos3 along(const World::Pos3& at, const CarAxis& axis, float forward, float side, int16_t up)
    {
        // side > 0 is the left of the direction of travel: (-uy, ux).
        return World::Pos3(
            static_cast<coord_t>(at.x + std::lround(axis.ux * forward - axis.uy * side)),
            static_cast<coord_t>(at.y + std::lround(axis.uy * forward + axis.ux * side)),
            static_cast<coord_t>(at.z + up));
    }

    // How the front of a locomotive is lit (v4.13 beta, after the players' photos): German and
    // Swiss engines - steam included - carry the three-light "Spitzensignal" (two low, one on
    // top), early American engines one big lamp high in the middle, British engines a pair of
    // lamps low, the HST/APT two pairs. Chosen per original vehicle object by its name; road
    // vehicles and trams always have a pair. Unknown objects (mods): one lamp before 1940,
    // the triangle after.
    enum class LampLayout : uint8_t
    {
        single,   // one big lamp, high in the middle
        pair,     // two lamps low
        triangle, // two low, one on top
        quad,     // two pairs low
    };

    static LampLayout layoutOf(const Vehicles::VehicleBody& body)
    {
        if (body.getTransportMode() != TransportMode::rail)
        {
            return LampLayout::pair;
        }
        static const std::unordered_map<std::string_view, LampLayout> kByObject = {
            // Switzerland
            { "AE47", LampLayout::triangle }, { "CE68", LampLayout::triangle }, { "EB35", LampLayout::triangle },
            { "HG23", LampLayout::triangle }, { "HGE44", LampLayout::triangle }, { "HGE442", LampLayout::triangle },
            { "RBE24", LampLayout::triangle }, { "RE441", LampLayout::triangle }, { "RE442", LampLayout::triangle },
            { "C56", LampLayout::triangle },
            // USA: early engines one big lamp, the modern SD70MAC adds two ditch lights low
            { "BALDWIN1", LampLayout::single }, { "USPACIF", LampLayout::single }, { "ALCOCENT", LampLayout::single },
            { "F7", LampLayout::single }, { "E8", LampLayout::single }, { "GE442", LampLayout::single },
            { "GE443", LampLayout::single }, { "SD70MAC", LampLayout::triangle },
            // Great Britain: lamps low on the buffer beam, the high-speed trains two pairs
            { "A3", LampLayout::pair }, { "A4", LampLayout::pair }, { "A5", LampLayout::pair },
            { "BLACK5", LampLayout::pair }, { "4F", LampLayout::pair }, { "4MT", LampLayout::pair },
            { "JINTY", LampLayout::pair }, { "JUBILEE", LampLayout::pair }, { "V2", LampLayout::pair },
            { "STANCORR", LampLayout::pair }, { "CL20", LampLayout::pair }, { "CL37", LampLayout::pair },
            { "CL47", LampLayout::pair }, { "CL55", LampLayout::pair }, { "CL58", LampLayout::pair },
            { "CL67", LampLayout::pair }, { "CL71", LampLayout::pair }, { "CL85", LampLayout::pair },
            { "CL86", LampLayout::pair }, { "CL90", LampLayout::pair }, { "114", LampLayout::pair },
            { "142", LampLayout::pair }, { "158", LampLayout::pair }, { "2EPB", LampLayout::pair },
            { "508", LampLayout::pair }, { "460", LampLayout::pair }, { "EMU1", LampLayout::pair },
            { "HST", LampLayout::quad }, { "APT1", LampLayout::quad }, { "APT2", LampLayout::quad }, { "APT3", LampLayout::quad },
            // France / Channel tunnel
            { "TGV1", LampLayout::pair }, { "TGV2", LampLayout::pair }, { "ESTAR1", LampLayout::pair }, { "ESTAR2", LampLayout::pair },
        };
        const auto& header = ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::vehicle, body.objectId });
        auto name = header.getName();
        while (!name.empty() && name.back() == ' ')
        {
            name.remove_suffix(1);
        }
        if (const auto it = kByObject.find(name); it != kByObject.end())
        {
            return it->second;
        }
        const auto* obj = ObjectManager::get<VehicleObject>(body.objectId);
        return obj != nullptr && obj->designed < 1940 ? LampLayout::single : LampLayout::triangle;
    }

    // v4.13: a vehicle in a tunnel shows no lights. Until v4.12 its lamps were reported like any
    // other, and the beam landed on the mountain above (the hillside counts as ground for the
    // light map) - players saw lights shining through a whole hill.
    static bool isUnderground(const World::Pos3& pos)
    {
        const World::Pos2 xy(pos.x, pos.y);
        if (!World::validCoords(xy))
        {
            return false;
        }
        return pos.z < World::TileManager::getHeight(xy).landHeight;
    }

    static void addVehicleLamps(Vehicles::Vehicle& train, const Vehicles::VehicleBody& body, uint8_t rotation)
    {
        const auto mode = body.getTransportMode();
        // The owner of the whole train - Paint.cpp tags all its parts with it (v4.13).
        const auto owner = Lights::ownerOfEntity(enumValue(body.head));
        const bool isFirst = train.cars.firstCar.body == &body;

        if (mode == TransportMode::air)
        {
            if (isFirst)
            {
                const auto* front = train.cars.firstCar.front;
                Lights::addAtWorld((front != nullptr ? front->position : body.position) + World::Pos3(0, 0, 4), rotation, Lights::Kind::airfield, owner);
            }
            return;
        }

        // Where the lamps sit relative to the bogies, in world units. The first beta put them 4
        // units beyond the bogies and 4 up: on screen they floated in front of the nose and on
        // the road behind the tail ("the light trails behind like a ghost"). The bogies sit
        // close to the ends of the body, so the lamps go only a little beyond, at buffer height.
        constexpr float kNoseAhead = 1.5f;
        constexpr int16_t kLampHeight = 6;
        constexpr int16_t kTopLampHeight = 12;
        // Half the distance between the two lamps, in world units (a tile is 32).
        const float halfWidth = mode == TransportMode::road ? 3.0f : 4.0f;

        if (isFirst)
        {
            const auto axis = axisOf(train.cars.firstCar);
            const auto* firstFront = train.cars.firstCar.front;
            if (isUnderground(firstFront != nullptr ? firstFront->position : body.position))
            {
                // In the tunnel: no head lamps, no beam. The tail lights below check their own car.
            }
            else if (!axis.valid || mode == TransportMode::water)
            {
                // Ships: one masthead light. Or no usable axis (car standing on one spot).
                const auto* front = train.cars.firstCar.front;
                Lights::addAtWorld((front != nullptr ? front->position : body.position) + World::Pos3(0, 0, 6), rotation, Lights::Kind::headBulb, owner);
            }
            else
            {
                // The nose lies a little ahead of the front bogie; low lamps sit on the buffer beam,
                // the top lamp at roof height of the cab front.
                const auto low = [&](float side) {
                    Lights::addAtWorld(along(axis.front, axis, kNoseAhead, side, kLampHeight), rotation, Lights::Kind::headBulb, owner);
                };
                switch (layoutOf(body))
                {
                    case LampLayout::single:
                        Lights::addAtWorld(along(axis.front, axis, kNoseAhead, 0.0f, kTopLampHeight), rotation, Lights::Kind::headBulbLarge, owner);
                        break;
                    case LampLayout::pair:
                        low(halfWidth);
                        low(-halfWidth);
                        break;
                    case LampLayout::triangle:
                        low(halfWidth);
                        low(-halfWidth);
                        Lights::addAtWorld(along(axis.front, axis, kNoseAhead, 0.0f, kTopLampHeight), rotation, Lights::Kind::headBulb, owner);
                        break;
                    case LampLayout::quad:
                        low(halfWidth);
                        low(halfWidth * 0.5f);
                        low(-halfWidth * 0.5f);
                        low(-halfWidth);
                        break;
                }
                // Owner 0: the beam lights the ground, never a car - and not where the track
                // ahead already runs into the hill.
                const auto beam = along(axis.front, axis, 12.0f, 0.0f, 0);
                if (!isUnderground(beam))
                {
                    Lights::addAtWorld(beam, rotation, Lights::Kind::headBeam, 0);
                }
            }
        }

        // Tail lights on the last car of the train or road vehicle.
        // A copy: the iterator hands out a reference to its own member, gone after the loop.
        std::optional<Vehicles::Car> last;
        for (auto& car : train.cars)
        {
            last = car;
        }
        if (last.has_value() && last->body == &body)
        {
            const auto axis = axisOf(*last);
            if (axis.valid && !isUnderground(axis.back))
            {
                Lights::addAtWorld(along(axis.back, axis, -kNoseAhead, halfWidth, kLampHeight), rotation, Lights::Kind::tailLight, owner);
                Lights::addAtWorld(along(axis.back, axis, -kNoseAhead, -halfWidth, kLampHeight), rotation, Lights::Kind::tailLight, owner);
            }
        }
    }
    // 0x00500160
    constexpr Pitch kReversePitch[13]{
        Pitch::flat,
        Pitch::down6deg,
        Pitch::down12deg,
        Pitch::down18deg,
        Pitch::down25deg,
        Pitch::up6deg,
        Pitch::up12deg,
        Pitch::up18deg,
        Pitch::up25deg,
        Pitch::down10deg,
        Pitch::up10deg,
        Pitch::down20deg,
        Pitch::up20deg,
    };

    // Bounding box offset and size scaling factors indexed by yaw angle (0-31)
    // These factors are multiplied by bodyLength and divided by 256
    // Used in paintBody to calculate vehicle bounding boxes based on orientation
    struct BoundingBoxFactors
    {
        int8_t xOffsetFactor;
        int8_t yOffsetFactor;
        int8_t xSizeFactor;
        int8_t ySizeFactor;
    };

    // 0x005001B4
    static constexpr std::array<BoundingBoxFactors, 32> kBoundingBoxFactorsByYaw = { {
        { -30, -3, 60, 6 },
        { -29, -4, 58, 8 },
        { -28, -6, 56, 12 },
        { -26, -6, 56, 12 },
        { -24, -6, 56, 12 },
        { -22, -11, 48, 24 },
        { -20, -20, 40, 40 },
        { -20, -20, 45, 45 },
        { -16, -16, 46, 46 },
        { -20, -20, 45, 45 },
        { -20, -20, 40, 40 },
        { -11, -22, 24, 48 },
        { -6, -24, 12, 56 },
        { -6, -26, 12, 56 },
        { -6, -28, 12, 56 },
        { -4, -29, 8, 58 },
        { -3, -30, 6, 60 },
        { -4, -29, 8, 58 },
        { -5, -28, 10, 57 },
        { -2, -28, 6, 54 },
        { -2, -20, 8, 50 },
        { -2, -20, 8, 45 },
        { -4, -15, 12, 40 },
        { -5, -12, 17, 32 },
        { -5, -5, 25, 25 },
        { -12, -5, 32, 17 },
        { -15, -4, 40, 12 },
        { -20, -2, 45, 8 },
        { -20, -2, 50, 8 },
        { -28, -2, 54, 6 },
        { -28, -5, 57, 10 },
        { -29, -4, 58, 8 },
    } };

    // 0x004B0CFC
    static void paintBogie(PaintSession& session, VehicleBogie* bogie)
    {
        auto* vehObject = ObjectManager::get<VehicleObject>(bogie->objectId);
        if (bogie->objectSpriteType == SpriteIndex::null)
        {
            return;
        }

        auto& sprite = vehObject->bogieSprites[bogie->objectSpriteType];
        uint8_t yaw = (bogie->spriteYaw + (session.getRotation() << 4)) & 0x3F;
        auto pitch = bogie->spritePitch;

        if (bogie->has38Flags(Flags38::isReversed))
        {
            // Flip the highest bit to reverse the yaw
            yaw ^= (1 << 5);
            pitch = kReversePitch[static_cast<uint8_t>(bogie->spritePitch)];
        }
        auto yawIndex = (yaw >> 1) & 0x1F;

        switch (pitch)
        {
            case Pitch::flat:
            case Pitch::up12deg:
            case Pitch::up10deg:
            case Pitch::up25deg:
            case Pitch::up20deg:
                break;
            default:
                if (sprite.hasFlags(BogieSpriteFlags::rotationalSymmetry))
                {
                    // Rotational symmetry will have 1 fewer bits of yaw
                    yawIndex ^= (1 << 4);
                }
                else
                {
                    yawIndex ^= (1 << 5);
                }
                break;
        }
        switch (pitch)
        {
            case Pitch::flat:
            {
                if (sprite.hasFlags(BogieSpriteFlags::rotationalSymmetry))
                {
                    yawIndex &= 0xF;
                }
                const auto imageIndex = sprite.numFramesPerRotation * yawIndex + bogie->animationIndex + sprite.flatImageIds;
                ImageId imageId{};
                if (bogie->has38Flags(Flags38::isGhost))
                {
                    session.setItemType(Ui::ViewportInteraction::InteractionItem::noInteraction);
                    imageId = Gfx::applyGhostToImage(imageIndex);
                }
                else if (bogie->hasVehicleFlags(VehicleFlags::unk_5))
                {
                    imageId = ImageId(imageIndex, ExtColour::unk74);
                }
                else if (bogie->getTransportMode() == TransportMode::air)
                {
                    // Airplane bogies are the shadows of the plane

                    if (bogie->has38Flags(Flags38::isGhost))
                    {
                        // Ghosts don't cast shadows
                        return;
                    }
                    session.setItemType(Ui::ViewportInteraction::InteractionItem::noInteraction);
                    imageId = ImageId(imageIndex).withTranslucency(ExtColour::unk32);
                    session.addToPlotList4FD200(imageId, { 0, 0, bogie->position.z }, { 8, 8, static_cast<coord_t>(bogie->position.z + 6) }, { 48, 48, 2 });
                    return;
                }
                else
                {
                    imageId = ImageId(imageIndex, bogie->colourScheme);
                }

                if (sprite.hasFlags(BogieSpriteFlags::largerBoundingBox))
                {
                    // larger sprite
                    session.addToPlotListAsParent(imageId, { 0, 0, bogie->position.z }, { -9, -9, static_cast<coord_t>(bogie->position.z + 3) }, { 18, 18, 5 });
                }
                else
                {
                    // smaller sprite
                    session.addToPlotListAsParent(imageId, { 0, 0, bogie->position.z }, { -6, -6, static_cast<coord_t>(bogie->position.z + 3) }, { 12, 12, 1 });
                }
                break;
            }
            case Pitch::up12deg:
            case Pitch::up10deg:
            case Pitch::down12deg:
            case Pitch::down10deg:
            {
                const auto imageIndex = sprite.numFramesPerRotation * yawIndex + bogie->animationIndex + sprite.gentleImageIds;
                ImageId imageId{};
                if (bogie->has38Flags(Flags38::isGhost))
                {
                    session.setItemType(Ui::ViewportInteraction::InteractionItem::noInteraction);
                    imageId = Gfx::applyGhostToImage(imageIndex);
                }
                else
                {
                    imageId = ImageId(imageIndex, bogie->colourScheme);
                }
                if (sprite.hasFlags(BogieSpriteFlags::largerBoundingBox))
                {
                    // larger sprite
                    session.addToPlotListAsParent(imageId, { 0, 0, bogie->position.z }, { -8, -8, static_cast<coord_t>(bogie->position.z + 3) }, { 16, 16, 1 });
                }
                else
                {
                    // smaller sprite
                    session.addToPlotListAsParent(imageId, { 0, 0, bogie->position.z }, { -6, -6, static_cast<coord_t>(bogie->position.z + 3) }, { 12, 12, 1 });
                }
                break;
            }
            default:
            {
                const auto imageIndex = sprite.numFramesPerRotation * yawIndex + bogie->animationIndex + sprite.steepImageIds;
                ImageId imageId{};
                if (bogie->has38Flags(Flags38::isGhost))
                {
                    session.setItemType(Ui::ViewportInteraction::InteractionItem::noInteraction);
                    imageId = Gfx::applyGhostToImage(imageIndex);
                }
                else
                {
                    imageId = ImageId(imageIndex, bogie->colourScheme);
                }
                session.addToPlotListAsParent(imageId, { 0, 0, bogie->position.z }, { -6, -6, static_cast<coord_t>(bogie->position.z + 3) }, { 12, 12, 1 });
                break;
            }
        }
    }

    // 0x004B103C
    static void paintBody(PaintSession& session, VehicleBody* body)
    {
        auto* vehObject = ObjectManager::get<VehicleObject>(body->objectId);
        if (body->objectSpriteType == SpriteIndex::null)
        {
            return;
        }

        auto& sprite = vehObject->bodySprites[body->objectSpriteType];
        uint8_t yaw = (body->spriteYaw + (session.getRotation() << 4)) & 0x3F;
        auto originalYaw = yaw; // edi
        auto pitch = body->spritePitch;

        if (body->has38Flags(Flags38::isReversed))
        {
            yaw ^= (1 << 5);
            pitch = kReversePitch[static_cast<uint8_t>(body->spritePitch)];
        }

        uint32_t bodyImageIndex = getBodyImageIndex(sprite, pitch, yaw, body->animationFrame, body->cargoFrame);

        std::optional<uint32_t> brakingImageIndex = {};
        if (sprite.hasFlags(BodySpriteFlags::hasBrakingLights))
        {
            brakingImageIndex = getBrakingImageIndex(sprite, pitch, yaw);
        }

        World::Pos3 offsets = { 0, 0, body->position.z };
        World::Pos3 boundBoxOffsets;
        World::Pos3 boundBoxSize;
        if ((body->getTransportMode() == TransportMode::air) || (body->getTransportMode() == TransportMode::water))
        {
            boundBoxOffsets = { -8, -8, static_cast<int16_t>(body->position.z + 11) };
            boundBoxSize = { 48, 48, 15 };
        }
        else
        {
            auto& componentObject = vehObject->carComponents[body->bodyIndex];
            auto overhangLength = componentObject.frontBogiePosition - componentObject.backBogiePosition;
            if (body->has38Flags(Flags38::isReversed))
            {
                overhangLength = -overhangLength;
            }

            if (componentObject.bodySpriteInd & SpriteIndex::isReversed)
            {
                overhangLength = -overhangLength;
            }

            const auto overhangOffset = Math::Trigonometry::computeXYVector(overhangLength, originalYaw) / 8;
            boundBoxOffsets.x = overhangOffset.x;
            boundBoxOffsets.y = overhangOffset.y;
            const auto bodyLength = sprite.halfLength * 2 - 4;
            originalYaw &= 0x1F;
            const auto& bboxFactors = kBoundingBoxFactorsByYaw[originalYaw];
            boundBoxOffsets.x += (bboxFactors.xOffsetFactor * bodyLength) >> 8;
            boundBoxOffsets.y += (bboxFactors.yOffsetFactor * bodyLength) >> 8;
            boundBoxOffsets.z = body->position.z + 11;
            boundBoxSize = {
                static_cast<coord_t>((bboxFactors.xSizeFactor * bodyLength) >> 8),
                static_cast<coord_t>((bboxFactors.ySizeFactor * bodyLength) >> 8),
                15
            };
        }

        ImageId imageId{};
        if (body->has38Flags(Flags38::isGhost))
        {
            imageId = Gfx::applyGhostToImage(bodyImageIndex);
        }
        else if (body->hasVehicleFlags(VehicleFlags::unk_5))
        {
            imageId = ImageId(bodyImageIndex, ExtColour::unk74);
        }
        else
        {
            imageId = ImageId(bodyImageIndex, body->colourScheme);
        }
        session.addToPlotList4FD200(imageId, offsets, boundBoxOffsets, boundBoxSize);

        // Multiplayer edition: vehicle lights at night (Graphics/Lights.h): lit windows on
        // passenger and mail cars, a headlight at the front of the train (front bogie of the
        // leading car), a white light on aircraft.
        if (Lights::isCapturing() && !body->has38Flags(Flags38::isGhost))
        {
            const auto rotation = session.getRotation();
            if (body->primaryCargo.type != 0xFF)
            {
                const auto* cargoObj = ObjectManager::get<CargoObject>(body->primaryCargo.type);
                if (cargoObj != nullptr && !isUnderground(body->position)
                    && (cargoObj->cargoCategory == CargoCategory::passengers || cargoObj->cargoCategory == CargoCategory::mail))
                {
                    Lights::addAtWorld(body->position + World::Pos3(0, 0, 10), rotation, Lights::Kind::vehicleWindow, Lights::ownerOfEntity(enumValue(body->head)));
                }
            }
            try
            {
                Vehicle train(body->head);
                addVehicleLamps(train, *body, rotation);
            }
            catch (const std::exception&)
            {
                // A malformed car chain is somebody else's problem; no light then.
            }
        }

        if (brakingImageIndex)
        {
            Vehicle train(body->head);
            if (train.veh2->brakeLightTimeout != 0
                && !body->has38Flags(Flags38::isGhost)
                && !body->hasVehicleFlags(VehicleFlags::unk_5))
            {
                session.attachToPrevious(ImageId{ *brakingImageIndex }, { 0, 0 });
            }
        }
    }

    // 0x004B0CCE
    void paintVehicleEntity(PaintSession& session, Vehicles::VehicleBase* base)
    {
        if (base->has38Flags(Flags38::isGhost))
        {
            if (base->owner != CompanyManager::getControllingId())
            {
                return;
            }
        }
        switch (base->getSubType())
        {
            case VehicleEntityType::head:
            case VehicleEntityType::vehicle_1:
            case VehicleEntityType::vehicle_2:
            case VehicleEntityType::tail:
                break;
            case VehicleEntityType::bogie:
                paintBogie(session, base->asVehicleBogie());
                break;
            case VehicleEntityType::body_start:
            case VehicleEntityType::body_continued:
                paintBody(session, base->asVehicleBody());
                break;
        }
    }
}
