#include "Activity.h"
#include "GameCommands/GameCommands.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Ui/WindowManager.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <array>
#include <climits>
#include <optional>

namespace OpenLoco::Network::Activity
{
    using GameCommands::GameCommand;

    // A partner who buys a train buys it carriage by carriage, which arrives as a dozen
    // commands within a second. Waiting this long after the last one keeps it to one line.
    static constexpr uint32_t kBurstWindowMs = 1500;
    static constexpr size_t kMaxRecentLines = 60;

    enum class Kind : uint8_t
    {
        vehiclesBought,
        vehiclesSold,
        vehiclesCloned,
        construction,
        removal,
        count,
    };

    struct Pending
    {
        uint32_t count{};
        int64_t money{};
        uint32_t lastMs{};
    };

    static std::array<Totals, 2> _totals;
    // [own][kind]
    static std::array<std::array<Pending, static_cast<size_t>(Kind::count)>, 2> _pending;
    static std::deque<Line> _recent;

    void reset()
    {
        _totals = {};
        _pending = {};
        _recent.clear();
    }

    const Totals& getTotals(bool own)
    {
        return _totals[own ? 1 : 0];
    }

    const std::deque<Line>& getRecentLines()
    {
        return _recent;
    }

    static int32_t clampMoney(int64_t value)
    {
        return static_cast<int32_t>(std::clamp<int64_t>(value, INT32_MIN, INT32_MAX));
    }

    static std::string format(StringId id, std::optional<uint32_t> count, int64_t money)
    {
        FormatArguments args{};
        if (count)
        {
            args.push<int32_t>(static_cast<int32_t>(*count));
        }
        args.push<int32_t>(clampMoney(money));

        char buffer[256]{};
        StringManager::formatString(buffer, sizeof(buffer), id, args);
        return buffer;
    }

    // ticker: only what the other player did is news - your own purchases you saw yourself.
    // Building and demolishing are everyday business; they go into the balance window list
    // but would turn the ticker into noise.
    static void appendLine(bool own, std::string text, bool ticker, bool isLoan = false)
    {
        const auto now = Platform::getTime();
        // A loan change arrives in steps of 1000 per click; keep only where it ended up.
        if (isLoan && !_recent.empty() && _recent.back().isLoan && _recent.back().own == own
            && now - _recent.back().timeMs < kBurstWindowMs * 2)
        {
            _recent.pop_back();
        }
        _recent.push_back(Line{ own, std::move(text), now, isLoan });
        while (_recent.size() > kMaxRecentLines)
        {
            _recent.pop_front();
        }
        if (ticker && !own)
        {
            Ui::Windows::ActivityTicker::show();
        }
        Ui::WindowManager::invalidate(Ui::WindowType::playerBalance);
    }

    static void addPending(bool own, Kind kind, int64_t money)
    {
        auto& p = _pending[own ? 1 : 0][static_cast<size_t>(kind)];
        p.count++;
        p.money += money;
        p.lastMs = Platform::getTime();
    }

    void onCommandExecuted(uint32_t command, bool own, uint32_t result, int64_t loanBefore, int64_t loanAfter)
    {
        if (result == GameCommands::kFailure)
        {
            return;
        }
        auto& totals = _totals[own ? 1 : 0];
        totals.actions++;

        const auto cost = static_cast<int64_t>(static_cast<int32_t>(result));
        switch (static_cast<GameCommand>(command))
        {
            case GameCommand::vehicleCreate:
                totals.vehiclesBought += cost;
                totals.vehiclesBoughtCount++;
                addPending(own, Kind::vehiclesBought, cost);
                break;

            case GameCommand::vehicleClone:
                totals.vehiclesBought += cost;
                totals.vehiclesBoughtCount++;
                addPending(own, Kind::vehiclesCloned, cost);
                break;

            case GameCommand::vehicleSell:
                totals.vehiclesSold += -cost;
                totals.vehiclesSoldCount++;
                addPending(own, Kind::vehiclesSold, -cost);
                break;

            case GameCommand::changeLoan:
                if (loanAfter != loanBefore)
                {
                    appendLine(own, format(loanAfter > loanBefore ? StringIds::activity_loan_raised : StringIds::activity_loan_lowered, std::nullopt, loanAfter), true, true);
                }
                break;

            case GameCommand::buildCompanyHeadquarters:
                totals.construction += cost;
                appendLine(own, format(StringIds::activity_hq_built, std::nullopt, cost), true);
                break;

            case GameCommand::removeCompanyHeadquarters:
                appendLine(own, format(StringIds::activity_hq_removed, std::nullopt, 0), true);
                break;

            default:
                if (cost > 0)
                {
                    totals.construction += cost;
                    addPending(own, Kind::construction, cost);
                }
                else if (cost < 0)
                {
                    totals.refunds += -cost;
                    addPending(own, Kind::removal, -cost);
                }
                break;
        }
        Ui::WindowManager::invalidate(Ui::WindowType::playerBalance);
    }

    void update()
    {
        const auto now = Platform::getTime();
        for (size_t side = 0; side < 2; side++)
        {
            for (size_t k = 0; k < static_cast<size_t>(Kind::count); k++)
            {
                auto& p = _pending[side][k];
                if (p.count == 0 || now - p.lastMs < kBurstWindowMs)
                {
                    continue;
                }
                const bool own = side == 1;
                switch (static_cast<Kind>(k))
                {
                    case Kind::vehiclesBought:
                        appendLine(own, format(StringIds::activity_vehicles_bought, p.count, p.money), true);
                        break;
                    case Kind::vehiclesSold:
                        appendLine(own, format(StringIds::activity_vehicles_sold, p.count, p.money), true);
                        break;
                    case Kind::vehiclesCloned:
                        appendLine(own, format(StringIds::activity_vehicles_cloned, p.count, p.money), true);
                        break;
                    case Kind::construction:
                        appendLine(own, format(StringIds::activity_construction, std::nullopt, p.money), false);
                        break;
                    case Kind::removal:
                        appendLine(own, format(StringIds::activity_removal, std::nullopt, p.money), false);
                        break;
                    default:
                        break;
                }
                p = {};
                Ui::WindowManager::invalidate(Ui::WindowType::playerBalance);
            }
        }
    }
}
