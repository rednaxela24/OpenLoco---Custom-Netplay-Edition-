#include "PaintVehicle.h"
#include "Config.h"
#include "Graphics/Colour.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "Paint.h"
#include "Graphics/HdSprites.h"
#include "Graphics/Lights.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/VehicleLamps.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Objects/CargoObject.h"
#include "Vehicles/VehicleHead.h"
#include "Ui/ViewportInteraction.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/LineNumbers.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleDraw.h"
#include "Viewport.hpp"
#include "World/CompanyManager.h"
#include <OpenLoco/Math/Trigonometry.hpp>
#include <algorithm>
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
        bool inTheAir = false;
    };

    static BodyFrame frameOf(const Vehicles::CarComponent& car, const Vehicles::VehicleBody& body, uint8_t rotation)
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

    // shift: screen pixels to the right, for pictures drawn beside their reference point.
    static void addLamp(const BodyFrame& frame, float forward, float side, float up, Lights::Kind kind, uint8_t owner, int shift = 0, uint8_t glow = 100)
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
        Lights::Detail detail{};
        if (!frame.inTheAir)
        {
            detail.groundZ = frame.pivot.z;
        }
        Lights::addAtViewport(
            Ui::viewport_pos(base.x + shift + std::lround(ry - rx), base.y + std::lround((rx + ry) / 2.0f - oz)),
            kind,
            owner,
            glow,
            0,
            detail);
    }

    // The lamps as they are in the picture (28.12.2026, Gfx::Hd::lightMaskOf): on the pixel, however
    // the vehicle turns and climbs. Only the end turned to the viewer is in the list. That is the one
    // that leads (head lamps burn) or trails (tail lamps; an engine without any shows its white ones red).
    static void addPictureLamps(const Gfx::Hd::LightMask& mask, const BodyFrame& frame, bool head, uint8_t owner)
    {
        constexpr uint8_t kWhite = 1, kRed = 2;
        const bool hasRed = std::any_of(mask.lamps.begin(), mask.lamps.end(), [](const auto& lamp) { return lamp.kind == kRed; });
        const uint8_t wanted = head || !hasRed ? kWhite : kRed;
        const auto base = World::gameToScreen(frame.pivot, frame.rotation);
        for (const auto& lamp : mask.lamps)
        {
            if (lamp.kind != wanted)
            {
                continue;
            }
            Lights::Detail detail{};
            detail.groundZ = frame.pivot.z;
            detail.half = static_cast<uint8_t>((lamp.x & 1) | (lamp.y & 1) << 1);
            detail.size = std::max<uint8_t>(2, lamp.size);
            const auto kind = !head ? Lights::Kind::tailLight : (lamp.size >= 6 ? Lights::Kind::headBulbLarge : Lights::Kind::headBulb);
            Lights::addAtViewport(Ui::viewport_pos(base.x + (lamp.x >> 1), base.y + (lamp.y >> 1)), kind, owner, 100, 0, detail);
        }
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

    // The cone of light on the road or track ahead. It ends where the track runs into a hill.
    static void addBeam(const BodyFrame& frame, float reach, uint8_t owner)
    {
        const float nose = frame.halfLength - 3.0f;
        constexpr float kStep = 6.0f;
        float open = 0.0f;
        while (open < reach && !isUnderground(worldAt(frame, nose + open + kStep, 0.0f, 0.0f)))
        {
            open += kStep;
        }
        if (open < 2 * kStep)
        {
            return;
        }
        float rx = frame.ux, ry = frame.uy;
        switch (frame.rotation & 3)
        {
            case 1: rx = frame.uy; ry = -frame.ux; break;
            case 2: rx = -frame.ux; ry = -frame.uy; break;
            case 3: rx = -frame.uy; ry = frame.ux; break;
            default: break;
        }
        const auto start = worldAt(frame, nose, 0.0f, 0.0f);
        Lights::Detail detail{};
        detail.groundZ = start.z;
        detail.dirX = static_cast<int8_t>(std::lround(rx * 100));
        detail.dirY = static_cast<int8_t>(std::lround(ry * 100));
        detail.climb = static_cast<int8_t>(std::lround(std::clamp(frame.rise / frame.halfLength, -1.0f, 1.0f) * 100));
        detail.reach = static_cast<uint8_t>(std::min(open, reach));
        // The beam lights the ground, never a car; the owner only tells one beam from another.
        Lights::addAtWorld(start, frame.rotation, Lights::Kind::headBeam, owner, detail);
    }

    static bool isPassengersOrMail(uint8_t cargoType)
    {
        const auto* cargoObj = ObjectManager::get<CargoObject>(cargoType);
        return cargoObj != nullptr && (cargoObj->cargoCategory == CargoCategory::passengers || cargoObj->cargoCategory == CargoCategory::mail);
    }

    std::optional<LitWindows::Tone> litWindowsOf(const Vehicles::VehicleBody& body)
    {
        const auto* obj = ObjectManager::get<VehicleObject>(body.objectId);
        if (obj == nullptr || body.has38Flags(Vehicles::Flags38::isGhost))
        {
            return std::nullopt;
        }
        // What it can carry, not what is on board: an empty coach has its lights on as well, and
        // only the first part of an articulated tram has a load of its own.
        for (auto types : obj->compatibleCargoCategories)
        {
            for (uint8_t type = 0; types != 0; type++, types >>= 1)
            {
                if ((types & 1) != 0 && isPassengersOrMail(type))
                {
                    return obj->designed < 1955 ? LitWindows::Tone::warm : LitWindows::Tone::pale;
                }
            }
        }
        return std::nullopt;
    }

    // Lamps of an aircraft, as on real ones: red on the left wing tip, green on the right one and
    // white at the tail burn all the time; the red beacon flashes while the engines run, the white
    // strobes flash twice in between from take-off to landing. Until now an aircraft had one still
    // white lamp at its front "bogie" - which is its shadow, so in flight it crept over the ground.
    static void addAircraftLamps(const Vehicles::Vehicle& train, const Vehicles::VehicleBody& body, uint8_t rotation, uint8_t owner)
    {
        using Vehicles::Status;
        using Lights::Kind;
        const auto status = train.head->status;
        if (status == Status::crashed || status == Status::unk_0 || body.has38Flags(Vehicles::Flags38::isGhost))
        {
            return;
        }
        const bool parked = status == Status::stopped || status == Status::unloading || status == Status::loading;
        const bool taxiing = status == Status::taxiing1 || status == Status::taxiing2;

        BodyFrame frame{};
        frame.inTheAir = true;
        frame.pivot = body.position;
        frame.rotation = rotation;
        const auto dir = Math::Trigonometry::computeXYVector(256, body.spriteYaw);
        frame.ux = dir.x / 256.0f;
        frame.uy = dir.y / 256.0f;
        frame.halfLength = 1.0f; // rise per unit forward
        const auto pitch = body.spritePitch;
        const bool noseDown = pitch >= Pitch::down6deg && pitch <= Pitch::down25deg;
        frame.rise = (noseDown ? -1.0f : 1.0f) * std::abs(Math::Trigonometry::computeXYMagnitude(256, pitch)) / 256.0f;

        // Purely a matter of display. About 40 ticks a second.
        constexpr uint32_t kPeriod = 48;
        const uint32_t phase = (Lights::displayTicks() + enumValue(body.head) * 17u) % kPeriod;
        const bool beaconOn = !parked && phase < 10;
        const bool strobeOn = !parked && !taxiing && ((phase >= 26 && phase < 29) || (phase >= 33 && phase < 36));

        const auto* model = VehicleLamps::find(objectNameOf(body));
        if (model == nullptr || !model->air.valid)
        {
            // An aircraft we have no measurements for: only the beacon, above its middle.
            if (beaconOn)
            {
                addLamp(frame, 0.0f, 0.0f, 10.0f, Kind::beacon, owner);
            }
            return;
        }
        const auto& air = model->air;
        const float facing = facingViewer(frame);
        const auto glow = static_cast<uint8_t>(std::clamp(40.0f + air.tipSide * 1.5f, 45.0f, 100.0f));
        const auto lamp = [&](float forward, float side, float up, Kind kind) {
            addLamp(frame, forward, side, up, kind, owner, air.shift, glow);
        };
        // How much the left side faces the viewer. The lamps of a helicopter sit on the cabin
        // itself, so the one on the far side is hidden by it; wing tips are always in sight.
        BodyFrame across = frame;
        across.ux = -frame.uy;
        across.uy = frame.ux;
        const float left = facingViewer(across);
        const bool onWings = air.tipSide > 5.0f;
        if (onWings || left > -0.3f)
        {
            lamp(air.tipForward, air.tipSide, air.tipUp, Kind::navRed);
        }
        if (onWings || left < 0.3f)
        {
            lamp(air.tipForward, -air.tipSide, air.tipUp, Kind::navGreen);
        }
        // The tail lamp shines backwards, the landing light forwards.
        const bool tailSeen = facing < kSideOn;
        if (tailSeen)
        {
            lamp(air.tailForward, 0.0f, air.tailUp, Kind::navWhite);
        }
        if (!parked && status != Status::travelling && facing > kSideOn)
        {
            lamp(air.noseForward, 0.0f, air.noseUp, Kind::headBulb);
        }
        if (beaconOn)
        {
            lamp(air.topForward, 0.0f, air.topUp, Kind::beacon);
        }
        if (strobeOn && air.strobes)
        {
            if (onWings)
            {
                lamp(air.tipForward, air.tipSide, air.tipUp, Kind::strobe);
                lamp(air.tipForward, -air.tipSide, air.tipUp, Kind::strobe);
            }
            if (tailSeen || !onWings)
            {
                lamp(air.tailForward, 0.0f, air.tailUp, Kind::strobe);
            }
        }
    }

    // The number of the line, tiny, in the destination board of a bus (28.12.2026). Only the few models
    // with such a board have an entry; trams and all others go without. A part of the picture, not of the
    // lights: so whatever stands in front of the vehicle hides it as well, and it is there by day.
    static void paintLineNumber(PaintSession& session, const Vehicles::VehicleBody& body)
    {
        const auto* rt = session.getRenderTarget();
        if (!rt->hd || rt->zoomLevel != 0 || body.getTransportMode() != TransportMode::road)
        {
            return;
        }
        const auto number = Vehicles::LineNumbers::of(body.head);
        // Without a line the board stays dark.
        const auto* model = VehicleLamps::find(objectNameOf(body));
        if (model == nullptr || !model->sign.valid)
        {
            return;
        }
        Vehicle train(body.head);
        if (train.cars.firstCar.body != &body)
        {
            return;
        }
        const auto frame = frameOf(train.cars.firstCar, body, session.getRotation());
        if (!frame.valid)
        {
            return;
        }
        float rx = frame.ux, ry = frame.uy;
        switch (frame.rotation & 3)
        {
            case 1: rx = frame.uy; ry = -frame.ux; break;
            case 2: rx = -frame.ux; ry = -frame.uy; break;
            case 3: rx = -frame.uy; ry = frame.ux; break;
            default: break;
        }
        // Parts of the way straight down the screen and to the right.
        const float down = (rx + ry) * 0.7071f;
        const float right = (ry - rx) * 0.7071f;
        if (down < 0.45f)
        {
            return; // too much from the side, or from behind
        }
        const auto& sign = model->sign;
        // On a hill the whole bus leans: going up, its front goes back as well as up.
        const float sine = frame.rise / frame.halfLength;
        const float cosine = std::sqrt(1 - sine * sine);
        const float forward = sign.forward * cosine - sign.up * sine;
        const float up = sign.up * cosine + sign.forward * sine;
        const int x = static_cast<int>(std::lround((ry - rx) * forward * 2));
        const int y = static_cast<int>(std::lround((rx + ry) * forward - up * 2));
        const auto turn = static_cast<int8_t>(std::lround(std::atan2(right, down) * 90 / 3.14159265f));
        // Downhill the front would press the figures into a streak: they stay upright there.
        const auto rise = static_cast<int8_t>(std::lround(std::max(sine, 0.0f) * 100));
        const auto image = Gfx::Hd::signImage(number, turn, rise, static_cast<uint8_t>((x & 1) | (y & 1) << 1), { sign.width, sign.height });
        if (image != 0) // no room left for another drawn picture
        {
            session.attachToPrevious(ImageId(image), { x >> 1, y >> 1 });
        }
    }

    static void addVehicleLamps(Vehicles::Vehicle& train, const Vehicles::VehicleBody& body, uint8_t rotation, uint32_t imageIndex)
    {
        const auto mode = body.getTransportMode();
        // The owner of the whole train - Paint.cpp tags all its parts with it (v4.13).
        const auto owner = Lights::ownerOfEntity(enumValue(body.head));
        const bool isFirst = train.cars.firstCar.body == &body;

        if (mode == TransportMode::air)
        {
            if (isFirst)
            {
                addAircraftLamps(train, body, rotation, owner);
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

        const auto* mask = Gfx::Hd::lightMaskOf(imageIndex);
        // For some models only the red ones are known: then the head lamps come from the table.
        const bool lampsKnown = mask != nullptr && (mask->whiteKnown || mask->redKnown);
        const bool whiteKnown = mask != nullptr && mask->whiteKnown;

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
                const float facing = facingViewer(frame);
                const bool whiteSeen = lampsKnown && std::any_of(mask->lamps.begin(), mask->lamps.end(), [](const auto& lamp) { return lamp.kind == 1; });
                if (whiteSeen || (whiteKnown && facing < 0.2f))
                {
                    if (facing > 0.0f)
                    {
                        addPictureLamps(*mask, frame, true, owner);
                    }
                }
                else if (end != nullptr)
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
                // v4.13 to 28.12.2026 this was one or two round pools on the ground, seen as loose
                // orange blobs; now a real cone (Lights.cpp layBeam). Shorter on the road, where it
                // would light the verge at every bend.
                addBeam(frame, mode == TransportMode::rail ? 52.0f : 34.0f, owner);
            }
        }

        // Tail lights at the end of the train or road vehicle: on the last part of the last car. Until
        // 28.12.2026 it was the first part of that car, so an engine with a tender or a multiple unit
        // had its red lamps in the middle.
        std::optional<Vehicles::CarComponent> last;
        for (auto& car : train.cars)
        {
            for (auto& component : car)
            {
                last = component; // a copy: the iterator hands out its own member, gone after the loop
            }
        }
        if (last.has_value() && last->body == &body && mode != TransportMode::water)
        {
            const auto frame = frameOf(*last, body, rotation);
            const float tail = -(frame.halfLength - kNoseInset);
            const float facing = facingViewer(frame);
            if (frame.valid && facing < kSideOn && !isUnderground(worldAt(frame, tail, 0.0f, 0.0f)))
            {
                const auto* model = VehicleLamps::find(objectNameOf(body));
                if (lampsKnown && (!mask->lamps.empty() || facing > -0.2f))
                {
                    if (facing < 0.0f)
                    {
                        addPictureLamps(*mask, frame, false, owner);
                    }
                }
                else if (const auto* end = modelEnd(model, body, frame, false); end != nullptr)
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

    // 0x005001B4, second half corrected (Netplay Edition). In the original data the entries
    // 17..31 (vehicle running up or down the screen) were far smaller than their mirror
    // images 15..1, e.g. 25x25 instead of 46x46 at 24. The box then ended short of the
    // vehicle front, so the road/track of the tile ahead sorted after the vehicle and
    // painted over its nose for a frame or two in every curve. A body covers the same
    // footprint at yaw 16+k as at 16-k, so the second half now repeats the first.
    // Paint order only; no game state depends on it.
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
        { -6, -28, 12, 56 },
        { -6, -26, 12, 56 },
        { -6, -24, 12, 56 },
        { -11, -22, 24, 48 },
        { -20, -20, 40, 40 },
        { -20, -20, 45, 45 },
        { -16, -16, 46, 46 },
        { -20, -20, 45, 45 },
        { -20, -20, 40, 40 },
        { -22, -11, 48, 24 },
        { -24, -6, 56, 12 },
        { -26, -6, 56, 12 },
        { -28, -6, 56, 12 },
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

    // Sharp world: how full a truck is can be seen to the ton (Gfx::Hd::loadImage). The game itself
    // only knows empty and loaded (from half full on, VehicleBody::updateCargoSprite).
    static uint32_t imageOfLoad(const VehicleBody& body, const VehicleObject& vehObject, const VehicleObjectBodySprite& sprite, uint32_t shownImage)
    {
        const auto& cargo = body.primaryCargo;
        if (sprite.numCargoLoadFrames < 2 || cargo.type >= std::size(vehObject.cargoTypeSpriteOffsets) || cargo.qty == 0 || cargo.qty >= cargo.maxQty)
        {
            return shownImage;
        }
        const uint32_t emptyImage = shownImage - body.cargoFrame;
        const uint32_t fullFrame = (sprite.numCargoLoadFrames - 1 + vehObject.cargoTypeSpriteOffsets[cargo.type]) * sprite.numAnimationFrames;
        return Gfx::Hd::loadImage(shownImage, emptyImage, emptyImage + fullFrame, cargo.qty, cargo.maxQty);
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
        if (session.getRenderTarget()->hd)
        {
            bodyImageIndex = imageOfLoad(*body, *vehObject, sprite, bodyImageIndex);
        }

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

        // Multiplayer edition: vehicle lights at night (Graphics/Lights.h): lamps at the front and the
        // end of a train, the beam ahead of it, the lamps of an aircraft. The windows are lit where
        // the picture is drawn (Paint.cpp drawTag, litWindowsOf).
        if (Lights::isCapturing() && !body->has38Flags(Flags38::isGhost))
        {
            const auto rotation = session.getRotation();
            try
            {
                Vehicle train(body->head);
                addVehicleLamps(train, *body, rotation, bodyImageIndex);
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
        if (!body->has38Flags(Flags38::isGhost) && !body->hasVehicleFlags(VehicleFlags::unk_5))
        {
            paintLineNumber(session, *body);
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
