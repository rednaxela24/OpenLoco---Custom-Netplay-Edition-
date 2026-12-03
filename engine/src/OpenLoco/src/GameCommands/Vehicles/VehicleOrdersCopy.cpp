#include "VehicleOrdersCopy.h"
#include "Entities/EntityManager.h"
#include "GameCommands/GameCommands.h"
#include "Localisation/StringIds.h"
#include "Ui/WindowManager.h"
#include "VehicleOrderInsert.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleHead.h"
#include "S5/Limits.h"
#include <memory>
#include <vector>

using namespace OpenLoco::Vehicles;

namespace OpenLoco::GameCommands
{
    static uint32_t clearVehicleOrders(EntityId headId, uint8_t flags)
    {
        auto* head = EntityManager::get<VehicleHead>(headId);
        if (head == nullptr)
        {
            return kFailure;
        }
        setPosition(head->position);
        // v4.12: only the owner may clear a route, as with every original vehicle command.
        if (!sub_431E6A(head->owner))
        {
            return kFailure;
        }
        if (!(flags & Flags::apply))
        {
            return 0;
        }
        Ui::WindowManager::invalidateOrderPageByVehicleNumber(enumValue(head->id));
        while (head->sizeOfOrderTable > 1)
        {
            OrderManager::deleteOrder(head, 0);
        }
        head->currentOrder = 0;
        return 0;
    }

    uint32_t copyVehicleOrders(EntityId headId, EntityId sourceId, uint8_t flags)
    {
        if (sourceId == EntityId::null)
        {
            return clearVehicleOrders(headId, flags);
        }
        auto* head = EntityManager::get<VehicleHead>(headId);
        auto* source = EntityManager::get<VehicleHead>(sourceId);
        if (head == nullptr || source == nullptr || head == source)
        {
            return kFailure;
        }

        setPosition(head->position);

        // Orders only make sense for the same kind of vehicle: a bus cannot stop at a train
        // station, a ship has no route-through orders. Same owner keeps a player from taking
        // over the routes of an AI company (station orders would fail anyway).
        if (head->vehicleType != source->vehicleType || head->mode != source->mode)
        {
            setErrorText(StringIds::orders_copy_incompatible);
            return kFailure;
        }
        if (head->owner != source->owner)
        {
            setErrorText(StringIds::stationOwnedByAnotherCompany);
            return kFailure;
        }
        // v4.12: and the vehicles must belong to the company giving the command.
        if (!sub_431E6A(head->owner))
        {
            return kFailure;
        }

        // Copy first: deleting the target's orders shifts the global order table, and with it
        // the source's offsets.
        std::vector<std::shared_ptr<Order>> copied;
        for (auto& order : OrderRingView(source->orderTableOffset))
        {
            copied.push_back(order.clone());
        }
        // sizeOfOrderTable counts bytes including the end marker.
        const uint32_t copiedSize = source->sizeOfOrderTable > 0 ? source->sizeOfOrderTable - 1 : 0;

        // The target's own orders are freed before the copy goes in, so only the difference
        // has to fit into the global table.
        const uint32_t ownSize = head->sizeOfOrderTable > 0 ? head->sizeOfOrderTable - 1 : 0;
        if (OrderManager::orderTableLength() - ownSize + copiedSize > S5::Limits::kMaxOrders)
        {
            setErrorText(StringIds::no_space_for_more_vehicle_orders);
            return kFailure;
        }

        if (!(flags & Flags::apply))
        {
            return 0;
        }

        Ui::WindowManager::invalidateOrderPageByVehicleNumber(enumValue(head->id));

        while (head->sizeOfOrderTable > 1)
        {
            OrderManager::deleteOrder(head, 0);
        }
        head->currentOrder = 0;

        for (auto& order : copied)
        {
            // Appended through the regular command so that every per-order rule (station
            // owner, order types per transport mode, limits) applies exactly as by hand.
            // Do not cache the offset: it grows with every order.
            VehicleOrderInsertArgs args{};
            args.head = head->id;
            args.orderOffset = head->sizeOfOrderTable - 1;
            args.rawOrder = order->getRaw();
            doCommand(args, Flags::apply);
        }
        return 0;
    }

    void vehicleOrdersCopy(registers& regs)
    {
        const VehicleOrdersCopyArgs args(regs);
        regs.ebx = copyVehicleOrders(args.head, args.source, regs.bl);
    }
}
