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
        bool _monthlyLimitAccepted = false;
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

        const int32_t monthKey = getCurrentYear() * 12 + static_cast<int32_t>(getCurrentMonth());
        if (monthKey != _monthKey)
        {
            _monthKey = monthKey;
            _spentThisMonth = 0;
            _monthlyLimitAccepted = false;
        }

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

        if (question != StringIds::null)
        {
            Logging::info("EXPENSE-WARNING: {} would cost {}, this player's spending this month so far {} - asking",
                GameCommands::getCommandName(command), cost, _spentThisMonth);

            FormatArguments args{};
            args.push<currency32_t>(static_cast<currency32_t>(shownAmount));
            const bool accepted = Ui::Windows::PromptOkCancel::open(
                StringIds::multiplayer_expense_caption, question, args, StringIds::multiplayer_expense_ok);

            Logging::info("EXPENSE-WARNING: {}", accepted ? "confirmed" : "declined, command not sent");
            if (!accepted)
            {
                return false;
            }
            if (question == StringIds::multiplayer_expense_monthly)
            {
                _monthlyLimitAccepted = true;
            }
        }

        _spentThisMonth += cost;
        return true;
    }
}
