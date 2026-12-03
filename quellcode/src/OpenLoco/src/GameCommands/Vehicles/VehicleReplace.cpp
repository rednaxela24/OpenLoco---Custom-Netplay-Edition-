#include "VehicleReplace.h"
#include "CreateVehicle.h"
#include "Economy/Expenditures.h"
#include "Entities/EntityManager.h"
#include "GameCommands/GameCommands.h"
#include "Localisation/StringIds.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "VehicleChangeRunningMode.h"
#include "VehicleOrdersCopy.h"
#include "VehicleSell.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle1.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include <optional>

using namespace OpenLoco::Vehicles;

namespace OpenLoco::GameCommands
{
    static bool isReplaceable(const VehicleHead& head, const VehicleObject& newObject)
    {
        if (head.mode == TransportMode::rail)
        {
            setErrorText(StringIds::vehicle_replace_not_for_trains);
            return false;
        }
        if (newObject.mode != head.mode || newObject.type != head.vehicleType)
        {
            setErrorText(StringIds::incompatible_vehicle);
            return false;
        }
        // Road vehicles: same road or tram type, otherwise the new one could not stand where
        // the old one stood (same rule as adding a car, VehicleHead::isVehicleTypeCompatible).
        if (head.mode == TransportMode::road && newObject.trackType != head.trackType)
        {
            setErrorText(StringIds::incompatible_vehicle);
            return false;
        }
        return true;
    }

    static uint32_t vehicleReplace(const VehicleReplaceArgs& args, uint8_t flags)
    {
        auto* oldHead = EntityManager::get<VehicleHead>(args.head);
        if (oldHead == nullptr)
        {
            return kFailure;
        }
        setPosition(oldHead->position);
        if (!sub_431E6A(oldHead->owner))
        {
            return kFailure;
        }
        const auto* newObject = ObjectManager::get<VehicleObject>(args.objectId);
        if (newObject == nullptr || !isReplaceable(*oldHead, *newObject))
        {
            return kFailure;
        }

        // Price shown to the player: new vehicle minus what the old one fetches.
        VehicleCreateArgs createArgs{};
        createArgs.vehicleId = EntityId::null;
        createArgs.vehicleType = args.objectId;
        VehicleSellArgs sellArgs{};
        sellArgs.car = oldHead->id;

        if (!(flags & Flags::apply))
        {
            const auto buyCost = doCommand(createArgs, 0);
            if (buyCost == kFailure)
            {
                return kFailure;
            }
            const auto sellResult = doCommand(sellArgs, 0);
            if (sellResult == kFailure)
            {
                return kFailure;
            }
            return buyCost + sellResult; // sell returns a negative cost (a refund)
        }

        // 0. v4.12: make sure the old vehicle can be sold *before* anything is bought. The
        //    query at click time is not enough: the command runs later, and if the old one
        //    had started moving meanwhile, the sale failed after the purchase and the player
        //    was left with both vehicles, both paid for.
        if (doCommand(sellArgs, 0) == kFailure)
        {
            return kFailure;
        }

        // 1. Buy.
        const auto buyCost = doCommand(createArgs, Flags::apply);
        if (buyCost == kFailure)
        {
            return kFailure;
        }
        auto* newVeh = EntityManager::get<VehicleBase>(getLegacyReturnState().lastCreatedVehicleId);
        if (newVeh == nullptr)
        {
            return kFailure;
        }
        auto* newHead = EntityManager::get<VehicleHead>(newVeh->getHead());
        if (newHead == nullptr)
        {
            return kFailure;
        }
        const auto newHeadId = newHead->id;

        // 2. Orders, colour of the first car, express/local, running state.
        copyVehicleOrders(newHeadId, oldHead->id, Flags::apply);
        {
            Vehicle oldTrain(*oldHead);
            Vehicle newTrain(*newHead);
            if (!oldTrain.cars.empty() && !newTrain.cars.empty())
            {
                const auto scheme = oldTrain.cars.firstCar.body->colourScheme;
                for (auto& car : newTrain.cars)
                {
                    for (auto& component : car)
                    {
                        component.body->colourScheme = scheme;
                        component.front->colourScheme = scheme;
                        component.back->colourScheme = scheme;
                    }
                }
            }
            if ((oldTrain.veh1->var_48 & Flags48::expressMode) != Flags48::none)
            {
                VehicleChangeRunningModeArgs modeArgs{};
                modeArgs.head = newHeadId;
                modeArgs.mode = VehicleChangeRunningModeArgs::Mode::toggleLocalExpress;
                doCommand(modeArgs, Flags::apply);
            }
        }

        // 3. Remember where the old one stood (road only - ships and aircraft are placed at a
        //    dock or airport by the player, as after any purchase), then sell it. Selling
        //    first frees the spot for the new one.
        struct Spot
        {
            World::Pos3 pos;
            TrackAndDirection tad;
            uint16_t subPosition;
        };
        std::optional<Spot> spot;
        if (oldHead->mode == TransportMode::road && oldHead->tileX != -1)
        {
            spot = Spot{ oldHead->getTrackLoc(), oldHead->trackAndDirection, oldHead->subPosition };
        }
        const auto sellResult = doCommand(sellArgs, Flags::apply);
        oldHead = nullptr; // gone

        // 4. Put the new one down there and send it on its way. Selling requires the old
        //    vehicle to stand still (canBeModified: "vehicle must be stopped"), so players stop
        //    it first; carrying that stop over would leave every replacement standing.
        newHead = EntityManager::get<VehicleHead>(newHeadId);
        if (newHead != nullptr && spot.has_value())
        {
            const auto res = VehicleManager::placeDownVehicle(newHead, spot->pos.x, spot->pos.y, spot->pos.z / World::kSmallZStep, spot->tad, spot->subPosition);
            if (res == VehicleManager::PlaceDownResult::Okay && newHead->sizeOfOrderTable > 1)
            {
                VehicleChangeRunningModeArgs modeArgs{};
                modeArgs.head = newHeadId;
                modeArgs.mode = VehicleChangeRunningModeArgs::Mode::startVehicle;
                doCommand(modeArgs, Flags::apply);
            }
        }

        getLegacyReturnState().lastCreatedVehicleId = newHeadId;
        // Note: set *after* the sub commands, which each set their own type.
        setExpenditureType(ExpenditureType::VehiclePurchases);
        return buyCost + (sellResult == kFailure ? 0 : sellResult);
    }

    void vehicleReplace(registers& regs)
    {
        regs.ebx = vehicleReplace(VehicleReplaceArgs(regs), regs.bl);
    }
}
