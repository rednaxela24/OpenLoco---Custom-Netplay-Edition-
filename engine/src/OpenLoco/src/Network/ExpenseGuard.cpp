#include "ExpenseGuard.h"
#include "Config.h"
#include "Date.h"
#include "GameCommands/GameCommands.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Ui/WindowManager.h"

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Network::ExpenseGuard
{
    namespace
    {
        int32_t _monthKey = -1;
        int64_t _spentThisMonth = 0;
        // Once the player has agreed to go past the monthly limit, asking again for every
        // further piece of track that month would only teach them to click "yes" blindly.
        bool _monthlyLimitAccepted = false; // monthly notice shown this month
        bool _singleNoticeShown = false;
    }

    static void rollMonth()
    {
        const int32_t monthKey = getCurrentYear() * 12 + static_cast<int32_t>(getCurrentMonth());
        if (monthKey != _monthKey)
        {
            _monthKey = monthKey;
            _spentThisMonth = 0;
            _monthlyLimitAccepted = false;
            _singleNoticeShown = false;
        }
    }

    void recordExecuted(uint32_t command, uint32_t result)
    {
        if (result == GameCommands::kFailure || command == static_cast<uint32_t>(GameCommands::GameCommand::changeLoan))
        {
            return;
        }
        const auto cost = static_cast<int32_t>(result);
        if (cost <= 0)
        {
            return;
        }
        rollMonth();
        _spentThisMonth += cost;
    }

    bool confirm(uint32_t command, uint32_t queryResult)
    {
        if (queryResult == GameCommands::kFailure)
        {
            return true;
        }
        const auto cost = static_cast<int32_t>(queryResult);
        if (cost <= 0 || command == static_cast<uint32_t>(GameCommands::GameCommand::changeLoan))
        {
            // Selling and refunds bring money in; a loan is borrowing, not spending.
            return true;
        }

        rollMonth();

        const auto& cfg = Config::get();
        StringId question = StringIds::null;
        int64_t shownAmount = 0;
        if (cfg.mpExpenseWarningSingle > 0 && cost >= cfg.mpExpenseWarningSingle)
        {
            question = StringIds::multiplayer_expense_single;
            shownAmount = cost;
        }
        else if (cfg.mpExpenseWarningMonthly > 0 && !_monthlyLimitAccepted && _spentThisMonth + cost >= cfg.mpExpenseWarningMonthly)
        {
            question = StringIds::multiplayer_expense_monthly;
            shownAmount = _spentThisMonth + cost;
        }

        // v4.10: a notice, no longer a question. On big maps 50 000 a month is nothing, and the
        // OK/cancel box came up for every second piece of track and had to be clicked away
        // (players, 29.11.2026). Now a short message in the corner, once per game month for
        // each kind; the command goes ahead. The other player sees the spending in the ticker.
        if (question != StringIds::null)
        {
            const bool single = question == StringIds::multiplayer_expense_single;
            bool& shownThisMonth = single ? _singleNoticeShown : _monthlyLimitAccepted;
            if (!shownThisMonth)
            {
                shownThisMonth = true;
                Logging::info("EXPENSE-WARNING: {} costs {}, this player's spending this month so far {} - notice shown",
                    GameCommands::getCommandName(command), cost, _spentThisMonth);
                auto args = FormatArguments::common();
                args.push<currency32_t>(static_cast<currency32_t>(shownAmount));
                Ui::Windows::Error::openQuiet(StringIds::multiplayer_expense_caption, question);
            }
        }

        // Not added here any more (v4.12): the query only says what the command would cost.
        // recordExecuted() adds it once the command has really run.
        return true;
    }
}
