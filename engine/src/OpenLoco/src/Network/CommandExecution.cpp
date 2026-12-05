#include "CommandExecution.h"
#include "Activity.h"
#include "ExpenseGuard.h"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Map/TileManager.h"
#include "Ui/WindowManager.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/VehicleManager.h"
#include "World/CompanyManager.h"
#include <string>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Network
{
    std::string describeCommandResult(uint32_t result)
    {
        // On a failure the error string id says WHY, and "why" is the whole question when one
        // machine refuses what the other accepted. 65535 means the command bailed out without
        // setting one at all, which is worth knowing too.
        return result == GameCommands::kFailure
            ? "FAILED(err=" + std::to_string(GameCommands::getErrorText()) + ")"
            : std::to_string(static_cast<int32_t>(result));
    }

    // The balance the command is about to see. A cost that matches on both machines while the
    // balances behind it do not is the difference between a command that went wrong and a world
    // that had already drifted before the command arrived.
    static std::string describeMoney(CompanyId id)
    {
        const auto* company = CompanyManager::get(id);
        if (company == nullptr)
        {
            return std::string("?/?");
        }
        return std::to_string(company->cash.asInt64()) + "/" + std::to_string(static_cast<int32_t>(company->currentLoan));
    }

    static int64_t loanOf(CompanyId id)
    {
        const auto* company = CompanyManager::get(id);
        return company != nullptr ? static_cast<int64_t>(company->currentLoan) : 0;
    }

    uint32_t executeReplicatedCommand(const ReplicatedCommand& command)
    {
        // A replicated command must never see this machine's own construction previews. The
        // ghost elements are local only - they are placed every frame while a player hovers the
        // build tool and are never sent over the network. But they sit in the tile like real
        // elements: getStationElement() happily returns a ghost station, so the placing player's
        // instance takes the "replace the existing station" branch while every other instance
        // takes "create a new one". Same command, same tick, two different worlds - and the
        // station ends up missing on exactly the machine that placed it.
        Ui::Windows::Construction::removeConstructionGhosts();
        VehicleManager::removeGhostPlacements();
        // ...and a belt-and-braces sweep for previews whose bookkeeping was lost, which would
        // otherwise sit in the tile and quietly change what this command costs.
        World::TileManager::removeAllGhostElements();

        const auto moneyBefore = describeMoney(command.company);
        const auto loanBefore = loanOf(command.company);
        const auto orderTableBefore = Vehicles::OrderManager::orderTableLength();

        // Both players run company 0, so a failing command of the other player would open an
        // error window on this screen too - titled with whatever this player last set (right
        // after joining: "Can't rename this company"). The other player saw the error on their
        // own screen already; this player's own commands get a neutral title.
        auto execRegs = command.regs;
        if (!command.ownCommand)
        {
            execRegs.bx |= GameCommands::Flags::noErrorWindow;
        }
        else
        {
            GameCommands::setErrorTitle(StringIds::cannot_carry_out_action);
        }
        const auto executed = static_cast<GameCommands::GameCommand>(command.regs.esi);
        const auto result = GameCommands::doCommandForReal(executed, command.company, execRegs);

        // The vehicle order windows build their map labels from raw offsets into the global order
        // table. In a network game the ui built them before this command was acknowledged, so
        // they describe the table as it looked one command ago; once the table has shifted they
        // point into the middle of other orders, and the drawing code reads a garbage order type
        // from them. Up/down/reverse, copy and replace move orders of different sizes around
        // without changing the table length - the labels go stale all the same (client crash
        // after vehicleOrderUp, 20.11.2026).
        const bool ordersReshuffled = executed == GameCommands::GameCommand::vehicleOrderUp
            || executed == GameCommands::GameCommand::vehicleOrderDown
            || executed == GameCommands::GameCommand::vehicleOrderReverse
            || executed == GameCommands::GameCommand::vehicleOrdersCopy
            || executed == GameCommands::GameCommand::vehicleReplace;
        if (ordersReshuffled || Vehicles::OrderManager::orderTableLength() != orderTableBefore)
        {
            Vehicles::OrderManager::clearNumDisplayFrames();
        }

        // The tile element count is a blunt but effective canary: two worlds that hold a
        // different number of elements have already parted ways, whatever the costs say.
        Logging::info("CMD-EXEC {}: idx={} cmd={} tick={} company={} result={} money={}->{} els={} name={} by={}",
            command.role, command.index, command.regs.esi, command.tick, static_cast<int>(command.company),
            describeCommandResult(result), moneyBefore, describeMoney(command.company),
            World::TileManager::countUsedElements(), GameCommands::getCommandName(command.regs.esi), command.by);

        // Local bookkeeping only (never sent, never part of the world): who spent what.
        Activity::onCommandExecuted(command.regs.esi, command.ownCommand, result, loanBefore, loanOf(command.company));
        if (command.ownCommand)
        {
            ExpenseGuard::recordExecuted(command.regs.esi, result);
        }
        return result;
    }
}
