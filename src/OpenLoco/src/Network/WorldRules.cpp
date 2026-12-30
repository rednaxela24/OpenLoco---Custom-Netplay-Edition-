#include "Network/WorldRules.h"
#include "Config.h"
#include "Logging.h"

#include <cstdlib>
#include <optional>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Network
{
    static constexpr uint32_t kRulesKnown = 1U << 31;
    static std::optional<uint32_t> _frozenRules;

    static uint32_t bitOf(WorldRule rule)
    {
        return 1U << static_cast<uint8_t>(rule);
    }

    static uint32_t rulesFromConfig()
    {
        const auto& config = Config::get();
        uint32_t rules = kRulesKnown;
        const auto add = [&rules](WorldRule rule, bool value) {
            if (value)
            {
                rules |= bitOf(rule);
            }
        };
        add(WorldRule::breakdownsDisabled, config.breakdownsDisabled);
        add(WorldRule::companyAIDisabled, config.companyAIDisabled);
        add(WorldRule::vehicleLoadPenaltyDisabled, config.disableVehicleLoadPenaltyCheat);
        add(WorldRule::townGrowthDisabled, config.townGrowthDisabled);
        add(WorldRule::trainsReverseAtSignals, config.trainsReverseAtSignals);
        add(WorldRule::stationSizeLimitDisabled, config.disableStationSizeLimit);
        add(WorldRule::keepCargoModifyPickup, config.keepCargoModifyPickup);
        add(WorldRule::buildLockedVehicles, config.buildLockedVehicles);

        // OPENLOCO_RULES_FLIP=<number>: turns these settings around on this instance only. Both sides
        // of the self test share one openloco.yml; this is how they get different settings.
        static const uint32_t flip = [] {
            const char* env = std::getenv("OPENLOCO_RULES_FLIP");
            return env != nullptr ? static_cast<uint32_t>(std::strtoul(env, nullptr, 0)) & 0xFF : 0U;
        }();
        return rules ^ flip;
    }

    bool isWorldRule(WorldRule rule)
    {
        return ((_frozenRules ? *_frozenRules : rulesFromConfig()) & bitOf(rule)) != 0;
    }

    void freezeWorldRules()
    {
        _frozenRules = rulesFromConfig();
        Logging::info("NET-RULES: this game runs with {:08X}", *_frozenRules);
    }

    void adoptWorldRules(uint32_t packed)
    {
        const auto own = rulesFromConfig();
        if ((packed & kRulesKnown) == 0)
        {
            _frozenRules.reset();
            Logging::warn("NET-RULES: the host is older than v1.1 and sent no rules, using the own settings {:08X}", own);
            return;
        }
        _frozenRules = packed;
        Logging::info("NET-RULES: host {:08X}, own settings {:08X}{}", packed, own, packed == own ? "" : " - the host's count");
    }

    void releaseWorldRules()
    {
        _frozenRules.reset();
    }

    bool areWorldRulesFrozen()
    {
        return _frozenRules.has_value();
    }

    uint32_t packedWorldRules()
    {
        return _frozenRules ? *_frozenRules : rulesFromConfig();
    }
}
