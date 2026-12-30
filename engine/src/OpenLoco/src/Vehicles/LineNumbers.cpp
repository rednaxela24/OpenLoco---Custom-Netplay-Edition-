#include "Vehicles/LineNumbers.h"
#include "Entities/EntityManager.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <unordered_map>

namespace OpenLoco::Vehicles::LineNumbers
{
    static std::unordered_map<uint16_t, uint16_t> _numbers;

    std::vector<uint16_t> keyOf(const VehicleHead& head)
    {
        std::vector<uint16_t> stops;
        if (head.sizeOfOrderTable <= 1)
        {
            return stops;
        }
        for (auto& order : OrderRingView(head.orderTableOffset))
        {
            if (const auto* stop = order.as<OrderStopAt>(); stop != nullptr)
            {
                stops.push_back(enumValue(stop->getStation()));
            }
        }
        if (stops.empty())
        {
            return stops;
        }
        // Compare the smallest of all beginnings.
        auto smallest = stops;
        for (size_t i = 1; i < stops.size(); i++)
        {
            std::rotate(stops.begin(), stops.begin() + 1, stops.end());
            smallest = std::min(smallest, stops);
        }
        smallest.push_back(static_cast<uint16_t>(head.vehicleType)); // a bus and a tram may share all stops
        smallest.push_back(enumValue(head.owner));
        return smallest;
    }

    bool update()
    {
        static uint32_t last = 0;
        const auto now = Platform::getTime();
        if (now - last < 1000)
        {
            return false;
        }
        last = now;

        std::map<std::vector<uint16_t>, std::vector<const VehicleHead*>> lines;
        for (const auto* head : VehicleManager::VehicleList())
        {
            if (head->vehicleType != VehicleType::bus && head->vehicleType != VehicleType::tram)
            {
                continue;
            }
            if (auto key = keyOf(*head); !key.empty())
            {
                lines[std::move(key)].push_back(head);
            }
        }
        std::unordered_map<uint16_t, uint16_t> numbers;
        for (const auto& [key, heads] : lines)
        {
            const auto* first = *std::min_element(heads.begin(), heads.end(), [](const auto* a, const auto* b) { return a->ordinalNumber < b->ordinalNumber; });
            const auto number = static_cast<uint16_t>(std::clamp<int>(first->ordinalNumber, 0, 999));
            for (const auto* head : heads)
            {
                numbers.emplace(enumValue(head->id), number);
            }
        }
        if (numbers == _numbers)
        {
            return false;
        }
        _numbers = std::move(numbers);
        return true;
    }

    uint16_t of(EntityId head)
    {
        // Diagnostics: OPENLOCO_LINE_NUMBER=<n> on every bus and tram.
        static const char* forced = std::getenv("OPENLOCO_LINE_NUMBER");
        if (forced != nullptr)
        {
            return static_cast<uint16_t>(std::clamp(std::atoi(forced), 0, 999));
        }
        const auto it = _numbers.find(enumValue(head));
        return it != _numbers.end() ? it->second : uint16_t{ 0 };
    }
}
