#include "PaintVehicle.h"
#include "Config.h"
#include "Graphics/Colour.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "Paint.h"
#include "Graphics/Lights.h"
#include "Graphics/VehicleLamps.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Objects/CargoObject.h"
#include "Vehicles/VehicleHead.h"
#include "Ui/ViewportInteraction.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleDraw.h"
#include "Viewport.hpp"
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
    // last car.
    //
    // Beta 2: the lamps are glued to the drawn picture. Beta 1 placed them from the bogie
    // positions, which move smoothly, while the body picture turns in 64 fixed steps (spriteYaw)
    // and 13 pitch steps, drawn at the body's own position. The two disagreed by a few pixels
    // all the time and the lamps slid over roof, side and windows ("like tracking an object in
    // a video edit", players). Now, like the game's own smoke emitters (VehicleBody.cpp), the
    // lamps use the body position, its quantised yaw/pitch and the object's halfLength, and the
    // offset is added in screen pixels, so it is the same for every frame of a given picture.
    struct BodyFrame
    {
        World::Pos3 pivot;    // where the body picture is drawn
        float ux = 0, uy = 0; // towards the front end of the car, in the picture's yaw step
        float halfLength = 0; // pivot to the end of the car, world units
        float rise = 0;       // height of the front end above the pivot, from the pitch step
        float centre = 0;     // middle of the body ahead of the pivot (asymmetric overhangs)
        uint8_t rotation = 0;
        bool valid = false;
    };

    static BodyFrame frameOf(const Vehicles::Car& car, const Vehicles::VehicleBody& body, uint8_t rotation)
    {
        BodyFrame frame{};
        frame.pivot = body.position;
        frame.rotation = rotation;
        if (car.front == nullptr || car.back == nullptr || body.objectSpriteType == SpriteIndex::null)
        {
            return frame;
        }
        const auto* obj = ObjectManager::get<VehicleObject>(body.objectId);
        if (obj == nullptr)
        {
            return frame;
        }
        const auto dir = Math::Trigonometry::computeXYVector(256, body.spriteYaw);
        frame.ux = dir.x / 256.0f;
        frame.uy = dir.y / 256.0f;
        // spriteYaw follows the car, not necessarily the direction of travel (reversed cars):
        // the bogies only decide which end is the front.
        const float bx = static_cast<float>(car.front->position.x - car.back->position.x);
        const float by = static_cast<float>(car.front->position.y - car.back->position.y);
        if (frame.ux * bx + frame.uy * by < 0.0f)
        {
            frame.ux = -frame.ux;
            frame.uy = -frame.uy;
        }
        // halfLength is in quarter world units: the body's bounding box in paintBody uses
        // (2 * halfLength - 4) * ~60/256 as its length.
        frame.halfLength = obj->bodySprites[body.objectSpriteType].halfLength / 4.0f;
        // The pivot is the midpoint of the bogies, not the middle of the body: with a longer
        // overhang at one end (buses, trucks) the body reaches further out there. paintBody
        // shifts the bounding box by (frontBogiePosition - backBogiePosition) / 8 along the
        // picture's yaw for the same reason; without it the tail lights of a bus floated
        // behind and above its rear.
        auto& component = obj->carComponents[body.bodyIndex];
        float overhang = static_cast<float>(component.frontBogiePosition) - static_cast<float>(component.backBogiePosition);
        if (body.has38Flags(Vehicles::Flags38::isReversed))
        {
            overhang = -overhang;
        }
        if (component.bodySpriteInd & SpriteIndex::isReversed)
        {
            overhang = -overhang;
        }
        // Expressed along the travel direction (ux, uy), which may be the picture's yaw flipped.
        const float shift = overhang / 8.0f;
        frame.centre = (dir.x / 256.0f * frame.ux + dir.y / 256.0f * frame.uy) * shift;
        // Pitch steps give |sin| (Trigonometry::kPitchHorizontalFactor); which end is higher
        // comes from the bogies again.
        const float slope = std::abs(Math::Trigonometry::computeXYMagnitude(256, body.spritePitch)) / 256.0f;
        const auto dz = car.front->position.z - car.back->position.z;
        frame.rise = dz == 0 ? 0.0f : (dz > 0 ? 1.0f : -1.0f) * slope * frame.halfLength;
        frame.valid = frame.halfLength > 0;
        return frame;
    }

    // A point on the car: forward from the middle of the body, side > 0 to its left, up.
    static World::Pos3 worldAt(const BodyFrame& frame, float forward, float side, float up)
    {
        forward += frame.centre;
        return frame.pivot + World::Pos3(
            static_cast<coord_t>(std::lround(frame.ux * forward - frame.uy * side)),
            static_cast<coord_t>(std::lround(frame.uy * forward + frame.ux * side)),
            static_cast<coord_t>(std::lround(up + frame.rise * forward / frame.halfLength)));
    }

    static void addLamp(const BodyFrame& frame, float forward, float side, float up, Lights::Kind kind, uint8_t owner)
    {
        forward += frame.centre;
        const float ox = frame.ux * forward - frame.uy * side;
        const float oy = frame.uy * forward + frame.ux * side;
        const float oz = up + frame.rise * forward / frame.halfLength;
        // Same rotation and projection as World::gameToScreen, but in floats and only for the
        // offset - rounding the sum instead would let the lamp wobble by a pixel against the body.
        float rx = ox, ry = oy;
        switch (frame.rotation & 3)
        {
            case 1: rx = oy; ry = -ox; break;
            case 2: rx = -ox; ry = -oy; break;
            case 3: rx = -oy; ry = ox; break;
            default: break;
        }
        const auto base = World::gameToScreen(frame.pivot, frame.rotation);
        Lights::addAtViewport(
            Ui::viewport_pos(base.x + std::lround(ry - rx), base.y + std::lround((rx + ry) / 2.0f - oz)),
            kind,
            owner);
    }

    // Which end of the car the camera sees: > 0 the front end faces the viewer, < 0 the rear,
    // about 0 the car is seen from the side. In the screen projection a larger x+y (after the
    // view rotation) is nearer to the viewer, so the travel direction's share of it decides.
    // Beta 3: lamps are not hidden by their own car body (it carries the same owner tag), so a
    // bus coming towards the camera showed its red tail lights through the whole bus.
    static float facingViewer(const BodyFrame& frame)
    {
        float rx = frame.ux, ry = frame.uy;
        switch (frame.rotation & 3)
        {
            case 1: rx = frame.uy; ry = -frame.ux; break;
            case 2: rx = -frame.ux; ry = -frame.uy; break;
            case 3: rx = -frame.uy; ry = frame.ux; break;
            default: break;
        }
        return (rx + ry) * 0.70710678f;
    }

    using VehicleLamps::kSideOn;

    static std::string_view objectNameOf(const Vehicles::VehicleBody& body)
    {
        auto name = ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::vehicle, body.objectId }).getName();
        while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
        {
            name.remove_suffix(1);
        }
        return name;
    }

    // Beta 4: the model's own lamp positions (data/vehicle-lights.yml) for the end of this body
    // that leads (head lamps) or trails (tail lamps). The entry is measured along the picture's
    // heading; the picture painted is spriteYaw, turned round for a reversed car (paintBody), so
    // whether its nose or its back leads follows from that heading against the travel direction.
    static const VehicleLamps::End* modelEnd(const VehicleLamps::Model* model, const Vehicles::VehicleBody& body, const BodyFrame& frame, bool leading)
    {
        if (model == nullptr || body.objectSpriteType >= VehicleLamps::kMaxBodies)
        {
            return nullptr;
        }
        const auto& spec = model->bodies[body.objectSpriteType];
        uint8_t imageYaw = body.spriteYaw;
        if (body.has38Flags(Vehicles::Flags38::isReversed))
        {
            imageYaw ^= 1U << 5;
        }
        const auto heading = Math::Trigonometry::computeXYVector(256, imageYaw);
        const bool noseLeads = heading.x * frame.ux + heading.y * frame.uy > 0.0f;
        const auto& end = noseLeads == leading ? spec.nose : spec.back;
        return end.valid ? &end : nullptr;
    }

    // Places the model's lamps: forward along the travel direction for head lamps, backward for
    // tail lamps, measured from the body pivot (the entry already holds any overhang).
    static void addModelLamps(const BodyFrame& frame, VehicleLamps::Layout layout, const VehicleLamps::End& end, bool head, uint8_t owner)
    {
        BodyFrame atPivot = frame;
        atPivot.centre = 0.0f;
        VehicleLamps::LampPoint points[5];
        const int n = VehicleLamps::lampPoints(layout, end, head, points);
        for (int i = 0; i < n; i++)
        {
            const auto& p = points[i];
            const auto kind = !head ? Lights::Kind::tailLight : (p.big ? Lights::Kind::headBulbLarge : Lights::Kind::headBulb);
            addLamp(atPivot, head ? p.forward : -p.forward, p.side, p.up, kind, owner);
        }
    }

    // Before beta 4, and still for models without an entry: lamp layout by object name, then age.
    static VehicleLamps::Layout layoutOf(const Vehicles::VehicleBody& body)
    {
        const auto* obj = ObjectManager::get<VehicleObject>(body.objectId);
        return VehicleLamps::defaultLayout(objectNameOf(body), obj != nullptr ? obj->designed : 0, body.getTransportMode() == TransportMode::rail);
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

        // Lamps sit on the end face of the car: halfLength reaches the end of the car component
        // (couplers included), so a few units back. Heights above the body pivot (track level).
        // Beta 3: rail 1.5 (was 3) - on a diesel nose the right lamp slipped under the side wall
        // instead of sitting on the end face ("move them a bit to the left", players).
        const float kNoseInset = mode == TransportMode::road ? 3.0f : 1.5f;
        // Beta 3: road vehicles carry their lamps at bumper height in the outer corners (the
        // players' reference photo of a double-decker); at 7 they sat on the windscreen.
        const float kLampHeight = mode == TransportMode::road ? 3.0f : 7.0f;
        constexpr float kTopLampHeight = 12.0f;
        // Half the distance between the two lamps, in world units (a tile is 32).
        // Beta 3: road vehicles 3.5 as well (was 3) - the lamps belong in the outer corners.
        constexpr float halfWidth = 3.5f;

        if (isFirst)
        {
            const auto frame = frameOf(train.cars.firstCar, body, rotation);
            const auto* firstFront = train.cars.firstCar.front;
            if (isUnderground(firstFront != nullptr ? firstFront->position : body.position))
            {
                // In the tunnel: no head lamps, no beam. The tail lights below check their own car.
            }
            else if (!frame.valid || mode == TransportMode::water)
            {
                // Ships: one masthead light. Or no usable picture data.
                const auto* front = train.cars.firstCar.front;
                Lights::addAtWorld((front != nullptr ? front->position : body.position) + World::Pos3(0, 0, 6), rotation, Lights::Kind::headBulb, owner);
            }
            else
            {
                const float nose = frame.halfLength - kNoseInset;
                const bool frontSeen = facingViewer(frame) > -kSideOn;
                const auto* model = VehicleLamps::find(objectNameOf(body));
                const auto* end = modelEnd(model, body, frame, true);
                const auto low = [&](float side) {
                    addLamp(frame, nose, side, kLampHeight, Lights::Kind::headBulb, owner);
                };
                if (end != nullptr)
                {
                    if (frontSeen)
                    {
                        addModelLamps(frame, model->layout, *end, true, owner);
                    }
                }
                else
                {
                    switch (frontSeen ? layoutOf(body) : VehicleLamps::Layout::none)
                    {
                        case VehicleLamps::Layout::none:
                            break;
                        case VehicleLamps::Layout::single:
                            addLamp(frame, nose, 0.0f, kTopLampHeight, Lights::Kind::headBulbLarge, owner);
                            break;
                        case VehicleLamps::Layout::pair:
                            low(halfWidth);
                            low(-halfWidth);
                            break;
                        case VehicleLamps::Layout::triangle:
                            low(halfWidth);
                            low(-halfWidth);
                            addLamp(frame, nose, 0.0f, kTopLampHeight, Lights::Kind::headBulb, owner);
                            break;
                        case VehicleLamps::Layout::quad:
                            low(halfWidth);
                            low(halfWidth * 0.5f);
                            low(-halfWidth * 0.5f);
                            low(-halfWidth);
                            break;
                    }
                }
                // Owner 0: the beam lights the ground, never a car - and not where the track
                // ahead already runs into the hill.
                // Beta 4 (prototype): a cone - a brighter pool just ahead, a wider and fainter one
                // further on - instead of one round pool.
                // Road vehicles keep the small pool: a wider one lit the verge beside the road.
                const bool cone = mode == TransportMode::rail;
                const float beamAhead = frame.halfLength + (cone ? 8.0f : 10.0f);
                if (!isUnderground(worldAt(frame, beamAhead, 0.0f, 0.0f)))
                {
                    addLamp(frame, beamAhead, 0.0f, 0.0f, cone ? Lights::Kind::headBeamNear : Lights::Kind::headBeam, 0);
                }
                const float beamFar = frame.halfLength + 20.0f;
                if (cone && !isUnderground(worldAt(frame, beamFar, 0.0f, 0.0f)))
                {
                    addLamp(frame, beamFar, 0.0f, 0.0f, Lights::Kind::headBeamFar, 0);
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
            const auto frame = frameOf(*last, body, rotation);
            const float tail = -(frame.halfLength - kNoseInset);
            if (frame.valid && facingViewer(frame) < kSideOn && !isUnderground(worldAt(frame, tail, 0.0f, 0.0f)))
            {
                const auto* model = VehicleLamps::find(objectNameOf(body));
                if (const auto* end = modelEnd(model, body, frame, false); end != nullptr)
                {
                    addModelLamps(frame, model->layout, *end, false, owner);
                }
                else
                {
                    addLamp(frame, tail, halfWidth, kLampHeight, Lights::Kind::tailLight, owner);
                    addLamp(frame, tail, -halfWidth, kLampHeight, Lights::Kind::tailLight, owner);
                }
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
