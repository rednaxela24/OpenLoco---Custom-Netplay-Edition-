#include "SelfTest.h"
#include "Activity.h"
#include "DesyncGuard.h"
#include "Random.h"
#include "CommandLine.h"
#include "Environment.h"
#include "GameState.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/General/SetGameSpeed.h"
#include "GameCommands/Track/CreateSignal.h"
#include "GameCommands/Track/CreateTrack.h"
#include "GameCommands/Track/RemoveTrack.h"
#include "GameCommands/Track/CreateTrainStation.h"
#include "GameCommands/Track/RemoveSignal.h"
#include "GameCommands/Track/RemoveTrainStation.h"
#include "GameCommands/Vehicles/VehicleChangeRunningMode.h"
#include "GameCommands/Vehicles/CloneVehicle.h"
#include "GameCommands/Vehicles/VehicleOrderDelete.h"
#include "GameCommands/Vehicles/VehicleOrdersCopy.h"
#include "GameCommands/Vehicles/VehicleReplace.h"
#include "GameCommands/Vehicles/VehicleSell.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include "Entities/EntityManager.h"
#include "Ui/WindowManager.h"
#include "Ui/Screenshot.h"
#include "Ui/WindowType.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Logging.h"
#include "Map/SignalElement.h"
#include "Map/StationElement.h"
#include "Map/TileElement.h"
#include "Map/TileLoop.hpp"
#include "Map/TileManager.h"
#include "Map/TrackElement.h"
#include "Network.h"
#include "Objects/ObjectUtils.h"
#include "Objects/ObjectManager.h"
#include "Objects/TrainStationObject.h"
#include "OpenLoco.h"
#include "S5/S5.h"
#include "Scenario/ScenarioManager.h"
#include "SceneManager.h"
#include "World/CompanyManager.h"
#include "World/FoodBrands.h"
#include "World/Industry.h"
#include "World/IndustryManager.h"
#include "World/StationManager.h"
#include "Localisation/StringManager.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <optional>
#include <fmt/format.h>
#include <functional>
#include <string>
#include <vector>

using namespace OpenLoco::Diagnostics;
using namespace OpenLoco::World;

// How the test runs
// -----------------
// The host drives everything. Once the client reports READY, the host works through a fixed
// list of steps, kGap ticks apart, and tells the client what to do through chat messages of
// the form "SELFTEST <sender> <verb> [args]". Each instance then logs SELFTEST-RESULT lines
// for what it can see in its own world; comparing the two logs, plus the two save files
// written at the same tick at the end, is the actual test.
//
// Why chat: it already exists on both sides, is reliable, and needs no protocol change.
// Why ticks rather than acknowledgements: both sides measure in the same synchronised ticks,
// and a gap well above the host's lead brake guarantees the client has caught up with
// whatever the previous step replicated before the next step looks at the result.
namespace OpenLoco::Network::SelfTest
{
    namespace
    {
        enum class Role
        {
            none,
            host,
            client,
        };

        // A straight, unsignalled piece of the player's own track - somewhere a signal can be
        // built and removed again without touching anything else.
        struct Candidate
        {
            Pos3 pos;
            uint8_t rotation;
            uint8_t trackId;
            uint8_t index;
            uint8_t trackObjType;
            uint8_t signalType;
        };

        struct SignalState
        {
            bool trackFlag = false;
            bool element = false;
            bool elementGhost = false;
            bool left = false;
            bool leftGhost = false;
            bool right = false;
            bool rightGhost = false;
        };

        struct PendingSave
        {
            uint32_t tick;
            std::string label;
        };

        struct Step
        {
            std::string name;
            std::function<void()> action;
            uint32_t delayAfter;
        };

        constexpr uint16_t kSideLeft = 1U << 15;
        constexpr uint16_t kSideRight = 1U << 14;
        constexpr uint16_t kSideBoth = kSideLeft | kSideRight;

        // Has to exceed the host's lead brake (240 ticks, OpenLoco.cpp) with room to spare: a
        // step that inspects the outcome of a replicated command must never reach a client
        // that has not executed that command yet.
        constexpr uint32_t kGap = 600;
        constexpr uint32_t kGhostRoundPeriod = 4000;
        constexpr uint32_t kClientReadyAfterTicks = 100;

        Role _role = Role::none;
        bool _started = false;
        bool _clientTickSeen = false;
        uint32_t _clientFirstTick = 0;
        uint32_t _startMs = 0;
        std::vector<Candidate> _candidates;
        std::vector<Step> _steps;
        size_t _nextStep = 0;
        uint32_t _nextStepTick = 0;
        std::deque<PendingSave> _pendingSaves;
        std::deque<std::string> _inbox;
        bool _finalSaved = false;
        bool _clientFinalSaved = false;
        uint32_t _exitAtMs = 0;
        int _passed = 0;
        int _failed = 0;
    }

    bool isEnabled()
    {
        return getCommandLineOptions().selftest.has_value();
    }

    static uint32_t soakTicks()
    {
        return static_cast<uint32_t>(std::max(0, getCommandLineOptions().selftest.value_or(0)));
    }

    static const char* roleName()
    {
        return _role == Role::host ? "host" : "client";
    }

    static uint32_t currentTick()
    {
        return ScenarioManager::getScenarioTicks();
    }

    static void result(const std::string& name, bool pass, const std::string& detail)
    {
        (pass ? _passed : _failed)++;
        Logging::info("SELFTEST-RESULT: {} {} {} ({})", roleName(), name, pass ? "PASS" : "FAIL", detail);
    }

    static void send(const std::string& verb)
    {
        const auto message = fmt::format("SELFTEST {} {}", roleName(), verb);
        Logging::info("SELFTEST: tick {} sending '{}'", currentTick(), message);
        Network::sendChatMessage(message);
    }

    [[noreturn]] static void finish(const std::string& reason)
    {
        Logging::info("SELFTEST-SUMMARY: role={} passed={} failed={} end={}", roleName(), _passed, _failed, reason);
        // The way a player leaves, so every run exercises the "SYS BYE" goodbye as well.
        Network::leave("self test finished");
        exitCleanly();
    }

    static void findCandidates()
    {
        _candidates.clear();
        const auto company = CompanyManager::getControllingId();

        // Why each piece of track was passed over. The first run found nothing on a map full
        // of the player's own track, so the search has to account for itself.
        uint32_t seen = 0, ghostOrAi = 0, otherOwner = 0, notStraight = 0, occupied = 0, junction = 0, noSignalType = 0;
        uint32_t ownerCount[16]{};

        for (const auto& tilePos : getWorldRange())
        {
            // A second piece of track on the tile makes it a junction, where neither signals
            // nor stations can be built: on the ship map two of three candidates were such
            // tiles and every signal case there failed with error 625 (24.11.2026).
            uint32_t tracksOnTile = 0;
            for (auto& element : TileManager::get(tilePos))
            {
                if (element.as<TrackElement>() != nullptr)
                {
                    tracksOnTile++;
                }
            }
            for (auto& element : TileManager::get(tilePos))
            {
                auto* elTrack = element.as<TrackElement>();
                if (elTrack == nullptr)
                {
                    continue;
                }
                seen++;
                ownerCount[enumValue(elTrack->owner()) & 0xF]++;
                if (elTrack->isGhost() || elTrack->isAiAllocated())
                {
                    ghostOrAi++;
                    continue;
                }
                if (elTrack->owner() != company)
                {
                    otherOwner++;
                    continue;
                }
                if (elTrack->trackId() != 0 || elTrack->sequenceIndex() != 0)
                {
                    notStraight++;
                    continue;
                }
                if (elTrack->hasSignal() || elTrack->hasStationElement() || elTrack->hasLevelCrossing() || elTrack->hasBridge())
                {
                    occupied++;
                    continue;
                }
                if (tracksOnTile > 1)
                {
                    junction++;
                    continue;
                }
                const auto signals = getAvailableCompatibleSignals(elTrack->trackObjectId());
                if (signals.empty())
                {
                    noSignalType++;
                    continue;
                }
                if (_candidates.size() < 3)
                {
                    _candidates.push_back(Candidate{ Pos3(toWorldSpace(tilePos), elTrack->baseHeight()), elTrack->rotation(), elTrack->trackId(),
                        elTrack->sequenceIndex(), elTrack->trackObjectId(), signals[0] });
                }
                break;
            }
        }

        std::string owners;
        for (int i = 0; i < 16; i++)
        {
            if (ownerCount[i] != 0)
            {
                owners += fmt::format(" {}:{}", i, ownerCount[i]);
            }
        }
        // Which companies the world holds and which ones count as players: on a map that was
        // believed to have no AI, the player company turned out to own no track at all.
        for (auto& c : CompanyManager::companies())
        {
            Logging::info("SELFTEST: company {} player={} cash={} loan={}", static_cast<int>(enumValue(c.id())),
                CompanyManager::isPlayerCompany(c.id()), c.cash.asInt64(), static_cast<int32_t>(c.currentLoan));
        }
        Logging::info("SELFTEST: controlling={} secondary={}", static_cast<int>(enumValue(CompanyManager::getControllingId())),
            static_cast<int>(enumValue(CompanyManager::getSecondaryPlayerId())));

        Logging::info("SELFTEST: track search for company {}: seen={} ghostOrAi={} otherOwner={} notStraight={} occupied={} junction={} noSignalType={} owners[{} ]",
            static_cast<int>(enumValue(company)), seen, ghostOrAi, otherOwner, notStraight, occupied, junction, noSignalType, owners);

        if (_candidates.empty())
        {
            Logging::info("SELFTEST: no straight unsignalled track of company {} found - signal steps are skipped",
                static_cast<int>(enumValue(company)));
        }
        for (size_t i = 0; i < _candidates.size(); i++)
        {
            const auto& c = _candidates[i];
            Logging::info("SELFTEST: candidate {} at ({}, {}, {}) rot={} trackObj={} signal={}", i, c.pos.x, c.pos.y, c.pos.z,
                c.rotation, c.trackObjType, c.signalType);
        }
    }

    // The host works on the first candidate and the client on the second, so their local
    // previews never sit on the same piece of track.
    static const Candidate& ownCandidate()
    {
        const size_t index = _role == Role::host ? 0 : 1;
        return _candidates[std::min(index, _candidates.size() - 1)];
    }

    static const Candidate& sideCandidate()
    {
        return _candidates[_candidates.size() >= 3 ? 2 : 0];
    }

    static SignalState inspect(const Candidate& c)
    {
        SignalState s;
        for (auto& element : TileManager::get(Pos2(c.pos.x, c.pos.y)))
        {
            auto* elTrack = element.as<TrackElement>();
            if (elTrack == nullptr || elTrack->isGhost() || elTrack->baseHeight() != c.pos.z || elTrack->rotation() != c.rotation
                || elTrack->trackId() != c.trackId || elTrack->trackObjectId() != c.trackObjType)
            {
                continue;
            }
            s.trackFlag = elTrack->hasSignal();
            if (!elTrack->isLast())
            {
                if (auto* elSignal = elTrack->next()->as<SignalElement>(); elSignal != nullptr)
                {
                    s.element = true;
                    s.elementGhost = elSignal->isGhost();
                    s.left = elSignal->getLeft().hasSignal();
                    s.leftGhost = elSignal->isLeftGhost();
                    s.right = elSignal->getRight().hasSignal();
                    s.rightGhost = elSignal->isRightGhost();
                }
            }
            break;
        }
        return s;
    }

    static std::string describe(const SignalState& s)
    {
        return fmt::format("trackFlag={} element={} elementGhost={} left={}/ghost={} right={}/ghost={}", s.trackFlag, s.element,
            s.elementGhost, s.left, s.leftGhost, s.right, s.rightGhost);
    }

    static GameCommands::SignalPlacementArgs placement(const Candidate& c, uint16_t sides)
    {
        GameCommands::SignalPlacementArgs args;
        args.pos = c.pos;
        args.rotation = c.rotation;
        args.trackId = c.trackId;
        args.index = c.index;
        args.type = c.signalType;
        args.trackObjType = c.trackObjType;
        args.sides = sides;
        return args;
    }

    static GameCommands::SignalRemovalArgs removal(const Candidate& c, uint16_t sides)
    {
        GameCommands::SignalRemovalArgs args;
        args.pos = c.pos;
        args.rotation = c.rotation;
        args.trackId = c.trackId;
        args.index = c.index;
        args.trackObjType = c.trackObjType;
        args.flags = sides;
        return args;
    }

    // A preview placed with exactly the flags the signal tool uses, and then forgotten: no
    // construction state remembers it, so removeConstructionGhosts() cannot find it either.
    // That is the situation we believe the real tool ends up in when a replicated command
    // lands between removing its old preview and placing the new one. Only the sweep in
    // TileManager::removeAllGhostElements is left to clean it up.
    static void placeForgottenGhost(const Candidate& c, uint16_t sides, const std::string& what)
    {
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        using namespace GameCommands::Flags;
        const auto res = GameCommands::doCommand(placement(c, sides), apply | preventBuildingClearing | noErrorWindow | noPayment | ghost);
        Logging::info("SELFTEST: {} preview placed at ({}, {}, {}) sides={:#x} res={} -> {}", what, c.pos.x, c.pos.y, c.pos.z, sides,
            res == GameCommands::kFailure ? std::string("FAILED") : std::to_string(res), describe(inspect(c)));
    }

    // A real player command: outside the world simulation it goes through the network queue
    // exactly like a click would, from the host as well as from the client.
    template<typename TArgs>
    static void issue(const std::string& what, const TArgs& args)
    {
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        const auto res = GameCommands::doCommand(args, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow);
        Logging::info("SELFTEST: tick {} issued {} (local query {})", currentTick(), what,
            res == GameCommands::kFailure ? std::string("FAILED") : std::to_string(res));
    }

    static void setSpeed(GameSpeed speed, const std::string& why)
    {
        issue(fmt::format("setGameSpeed({}) [{}]", static_cast<int>(speed), why), GameCommands::SetGameSpeedArgs(speed));
    }

    static std::optional<uint8_t> trackClearZ(const Candidate& c)
    {
        for (auto& element : TileManager::get(Pos2(c.pos.x, c.pos.y)))
        {
            auto* elTrack = element.as<TrackElement>();
            if (elTrack == nullptr || elTrack->isGhost() || elTrack->baseHeight() != c.pos.z || elTrack->rotation() != c.rotation
                || elTrack->trackId() != c.trackId || elTrack->trackObjectId() != c.trackObjType)
            {
                continue;
            }
            return elTrack->clearZ();
        }
        return std::nullopt;
    }

    // The station tool puts a preview on the track under the cursor and takes it away again on
    // every mouse move, on the hovering machine only. Both halves have to cancel out exactly:
    // the track piece is real, shared state. Until v4.0 the removal lowered its clearZ by the
    // station's full height while the placement had raised it by a quarter of that, and the
    // world checksum (element count, money, vehicles) never saw the difference.
    static void checkStationPreviewRoundTrip(const Candidate& c)
    {
        const auto stations = getAvailableCompatibleStations(c.trackObjType, TransportMode::rail);
        const auto before = trackClearZ(c);
        if (stations.empty() || !before)
        {
            Logging::info("SELFTEST: station preview round trip skipped (station types={}, track found={})", stations.size(), before.has_value());
            return;
        }
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        using namespace GameCommands::Flags;
        const auto flags = apply | noErrorWindow | noPayment | ghost;
        const auto show = [](std::optional<uint8_t> v) { return v ? std::to_string(*v) : std::string("none"); };

        // Every station type the track takes: the mistake only shows with a station whose
        // height is at least one small z step (4), and a flat platform has height 0.
        bool allEqual = true;
        std::string detail;
        for (const auto type : stations)
        {
            const auto start = trackClearZ(c);
            GameCommands::TrainStationPlacementArgs place;
            place.pos = c.pos;
            place.rotation = c.rotation;
            place.trackId = c.trackId;
            place.index = c.index;
            place.trackObjectId = c.trackObjType;
            place.type = type;
            const auto placed = GameCommands::doCommand(place, flags);
            const auto during = trackClearZ(c);

            GameCommands::TrainStationRemovalArgs remove;
            remove.pos = c.pos;
            remove.rotation = c.rotation;
            remove.trackId = c.trackId;
            remove.index = c.index;
            remove.type = c.trackObjType;
            const auto removed = placed == GameCommands::kFailure ? GameCommands::kFailure : GameCommands::doCommand(remove, flags);
            const auto after = trackClearZ(c);

            const auto* stationObj = ObjectManager::get<TrainStationObject>(type);
            Logging::info("SELFTEST: station preview type {} height {}: track clearZ {} -> {} with preview -> {} after (place={} remove={})",
                type, stationObj != nullptr ? stationObj->height : 0, show(start), show(during), show(after),
                placed == GameCommands::kFailure ? std::string("FAILED") : std::to_string(static_cast<int32_t>(placed)),
                removed == GameCommands::kFailure ? std::string("FAILED") : std::to_string(static_cast<int32_t>(removed)));
            if (placed == GameCommands::kFailure)
            {
                continue;
            }
            if (after != start || removed == GameCommands::kFailure)
            {
                allEqual = false;
            }
            detail += fmt::format(" type{}:h{}:{}->{}->{}", type, stationObj != nullptr ? stationObj->height : 0, show(start), show(during), show(after));
        }
        result("stationghost-clearz", allEqual && trackClearZ(c) == before, fmt::format("({}, {}, {}){}", c.pos.x, c.pos.y, c.pos.z, detail));
    }

    struct StationPreviewState
    {
        bool trackFound = false;
        uint8_t clearZ = 0;
        bool trackFlag = false;
        bool element = false;
        bool elementGhost = false;
    };

    static StationPreviewState inspectStation(const Candidate& c)
    {
        StationPreviewState s;
        for (auto& element : TileManager::get(Pos2(c.pos.x, c.pos.y)))
        {
            auto* elTrack = element.as<TrackElement>();
            if (elTrack == nullptr || elTrack->isGhost() || elTrack->baseHeight() != c.pos.z || elTrack->rotation() != c.rotation
                || elTrack->trackId() != c.trackId || elTrack->trackObjectId() != c.trackObjType)
            {
                continue;
            }
            s.trackFound = true;
            s.clearZ = elTrack->clearZ();
            s.trackFlag = elTrack->hasStationElement();
            if (!elTrack->isLast())
            {
                if (auto* elStation = elTrack->next()->as<StationElement>(); elStation != nullptr)
                {
                    s.element = true;
                    s.elementGhost = elStation->isGhost();
                }
            }
            break;
        }
        return s;
    }

    static std::string describe(const StationPreviewState& s)
    {
        return fmt::format("track={} clearZ={} stationFlag={} stationElement={} ghost={}", s.trackFound, s.clearZ, s.trackFlag, s.element, s.elementGhost);
    }

    static uint8_t _stationPreviewClearZ = 0;

    // A station preview the tool forgot (the case GHOST-STRAY only reported until v4.0). The
    // sweep before the next replicated command has to take it away and hand the track piece
    // back exactly as it was: no station flag, original clearZ.
    static void placeForgottenStationPreview(const Candidate& c)
    {
        const auto stations = getAvailableCompatibleStations(c.trackObjType, TransportMode::rail);
        const auto before = inspectStation(c);
        _stationPreviewClearZ = before.clearZ;
        if (stations.empty() || !before.trackFound)
        {
            Logging::info("SELFTEST: forgotten station preview skipped (station types={}, track found={})", stations.size(), before.trackFound);
            return;
        }
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        using namespace GameCommands::Flags;
        GameCommands::TrainStationPlacementArgs place;
        place.pos = c.pos;
        place.rotation = c.rotation;
        place.trackId = c.trackId;
        place.index = c.index;
        place.trackObjectId = c.trackObjType;
        // The tallest station type: only a station with height raises the track's clearZ, and
        // that is what the sweep has to hand back.
        place.type = *std::max_element(stations.begin(), stations.end(), [](uint8_t a, uint8_t b) {
            return ObjectManager::get<TrainStationObject>(a)->height < ObjectManager::get<TrainStationObject>(b)->height;
        });
        const auto res = GameCommands::doCommand(place, apply | noErrorWindow | noPayment | ghost);
        Logging::info("SELFTEST: forgotten station preview placed at ({}, {}, {}) res={} -> {}", c.pos.x, c.pos.y, c.pos.z,
            res == GameCommands::kFailure ? std::string("FAILED") : std::to_string(res), describe(inspectStation(c)));
    }

    static std::string asciiOnly(std::string text);

    // The car the client just sold has to show up in the activity list (Network/Activity.cpp):
    // on the host as the partner's, on the client as its own. The sale is a burst of one, so
    // it is in the list 1.5 s after the command at the latest; the check runs a step later.
    static void checkActivityLine(bool own)
    {
        const auto& lines = Network::Activity::getRecentLines();
        const auto it = std::find_if(lines.rbegin(), lines.rend(), [own](const Network::Activity::Line& l) { return l.own == own && !l.text.empty(); });
        // The text is in the game's own 8 bit encoding (the currency sign is not UTF-8), and
        // the logger refuses invalid UTF-8 - keep the plain ASCII part only.
        const std::string text = asciiOnly(it != lines.rend() ? it->text : std::string());
        result(own ? "activity-own-sale" : "activity-partner-sale", it != lines.rend(),
            fmt::format("{} line(s){}{}", lines.size(), it != lines.rend() ? ", found: " : "", text));
    }

    static std::string asciiOnly(std::string text)
    {
        for (auto& ch : text)
        {
            if (static_cast<unsigned char>(ch) >= 0x80 || static_cast<unsigned char>(ch) < 0x20)
            {
                ch = '?';
            }
        }
        return text;
    }

    // Grocery brands (World/FoodBrands.cpp): once a world is loaded every food processing plant
    // carries one - on the host from loading the save, on the client from the host's world.
    // The names go into the log so the two sides can be compared line by line.
    static void checkFoodBrands()
    {
        uint32_t plants = 0;
        uint32_t branded = 0;
        std::string names;
        for (const auto& industry : IndustryManager::industries())
        {
            if ((industry.flags & IndustryFlags::isGhost) != IndustryFlags::none || !FoodBrands::isFoodPlant(industry.objectId))
            {
                continue;
            }
            plants++;
            if (FoodBrands::brandOf(industry))
            {
                branded++;
            }
            if (StringManager::isUserString(industry.name))
            {
                names += " '" + asciiOnly(StringManager::getUserString(industry.name - StringManager::kUserStringsStart)) + "'";
            }
        }
        if (plants == 0)
        {
            Logging::info("SELFTEST: no food processing plant on this map - brand check skipped");
            return;
        }
        result("foodbrand-all-branded", branded == plants, fmt::format("{} of {} plants branded:{}", branded, plants, names));
    }

    // A picture for a human, nothing is checked automatically: the map ping marker
    // (Ui/Windows/Main.cpp) on both sides. The client waits longer so the two instances,
    // which share the screenshots folder, do not pick the same file name.
    static void takePingScreenshot()
    {
        if (_candidates.empty())
        {
            return;
        }
        const auto& c = _candidates.front();
        Ui::WindowManager::close(Ui::WindowType::vehicle);
        Ui::WindowManager::close(Ui::WindowType::vehicleList);
        if (auto* main = Ui::WindowManager::getMainWindow(); main != nullptr)
        {
            main->viewportCentreOnTile(c.pos);
        }
        Network::sendMapPing(c.pos.x + 16, c.pos.y + 16);
        Ui::triggerScreenshotCountdown(8, Ui::ScreenshotType::regular);
        Logging::info("SELFTEST-SHOT: host pinged ({}, {}) and takes a screenshot", c.pos.x + 16, c.pos.y + 16);
        send("PINGSHOT");
    }

    // A picture for the README, nothing is checked: the host builds a line of track piece by
    // piece while the client's camera watches the same spot, so a capture of both windows
    // shows the track growing on both screens at once. Built on free land next to the first
    // candidate and torn down again, so the steps after it see the world they always saw.
    static std::vector<GameCommands::TrackPlacementArgs> _buildShotPieces;
    static constexpr int kBuildShotPieces = 10;
    static constexpr uint32_t kBuildShotPieceTicks = 16;

    static void findBuildShotLine()
    {
        _buildShotPieces.clear();
        if (_candidates.empty())
        {
            return;
        }
        const auto& c = _candidates.front();
        const auto dir = kRotationOffset[c.rotation];
        const auto perp = kRotationOffset[(c.rotation + 1) & 3];
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        for (const int offset : { 3, -3, 4, -4, 5, -5, 6, -6, 8, -8 })
        {
            std::vector<GameCommands::TrackPlacementArgs> line;
            const int back = kBuildShotPieces / 2;
            const Pos2 start(static_cast<coord_t>(c.pos.x + perp.x * offset - dir.x * back),
                static_cast<coord_t>(c.pos.y + perp.y * offset - dir.y * back));
            const auto z = TileManager::getHeight(start).landHeight;
            for (int i = 0; i < kBuildShotPieces; i++)
            {
                const Pos2 p(static_cast<coord_t>(start.x + dir.x * i), static_cast<coord_t>(start.y + dir.y * i));
                if (!validCoords(p) || TileManager::getHeight(p).landHeight != z)
                {
                    break;
                }
                GameCommands::TrackPlacementArgs args;
                args.pos = Pos3(p, z);
                args.rotation = c.rotation;
                args.trackId = 0;
                args.mods = 0;
                args.unkFlags = 0;
                args.bridge = 0xFF;
                args.trackObjectId = c.trackObjType;
                args.unk = false;
                if (GameCommands::doCommand(args, GameCommands::Flags::noErrorWindow) == GameCommands::kFailure)
                {
                    break;
                }
                line.push_back(args);
            }
            if (line.size() == kBuildShotPieces)
            {
                _buildShotPieces = std::move(line);
                return;
            }
        }
        Logging::info("SELFTEST-SHOT: no flat free line next to candidate 0 - build shot skipped");
    }

    static Pos3 buildShotCentre()
    {
        const auto& a = _buildShotPieces.front().pos;
        const auto& b = _buildShotPieces.back().pos;
        return Pos3((a.x + b.x) / 2, (a.y + b.y) / 2, a.z);
    }

    static void checkGhostGone(const std::string& name)
    {
        const auto s = inspect(ownCandidate());
        result(name, !s.trackFlag && !s.element, describe(s));
    }

    static void checkRealSignals(const std::string& name, bool expectPresent)
    {
        for (size_t i = 0; i < 2 && i < _candidates.size(); i++)
        {
            const auto s = inspect(_candidates[i]);
            const bool pass = expectPresent
                ? (s.trackFlag && s.element && !s.elementGhost && s.left && s.right && !s.leftGhost && !s.rightGhost)
                : (!s.trackFlag && !s.element);
            result(fmt::format("{}-c{}", name, i), pass, describe(s));
        }
    }

    // --- Selling a single car while the other side has the train open ---------------------
    // The first internet game ended with the host throwing "Malformed vehicle. Incorrect
    // subType!" two seconds after the client sold single cars of a train. Selling one car
    // deletes it and re-lays the train; a window on the other machine that still holds the
    // old car is the prime suspect. This case reproduces exactly that.
    static uint32_t _snapshotsBefore = 0;
    static uint32_t _autoResyncsBefore = 0;

    static EntityId _sellHead = EntityId::null;
    static size_t _sellCarsBefore = 0;
    static uint32_t _windowCrashesBefore = 0;

    static size_t countCars(EntityId headId)
    {
        auto* head = EntityManager::get<Vehicles::VehicleHead>(headId);
        if (head == nullptr)
        {
            return 0;
        }
        Vehicles::Vehicle train(*head);
        return train.cars.size();
    }

    static EntityId findTrainToShorten()
    {
        const auto company = CompanyManager::getControllingId();
        for (auto* head : VehicleManager::VehicleList())
        {
            if (head->owner != company)
            {
                continue;
            }
            // Selling a car of a moving train is refused ("vehicle must be stopped"). Picking
            // only a train that could be modified at that moment was not enough: the client's
            // sale arrives a few ticks later, and on 24.11.2026 the train had set off by then.
            // The host now stops the train first (step sellcar-stop).
            Vehicles::Vehicle train(*head);
            if (train.cars.size() >= 2)
            {
                return head->id;
            }
        }
        return EntityId::null;
    }

    static void checkTrainShortened()
    {
        const auto now = countCars(_sellHead);
        result("sellcar-train-shortened", _sellCarsBefore >= 2 && now == _sellCarsBefore - 1,
            fmt::format("cars before={} after={}", _sellCarsBefore, now));
    }


    // --- Copying orders and replacing a vehicle (network version 5) -------------------------
    // Both are new game commands that delete and re-insert orders, and "replace" also buys,
    // sells and places a vehicle inside one command. The client issues them, both sides check
    // the result in their own world.
    static EntityId _copySource = EntityId::null;
    static EntityId _copyTarget = EntityId::null;
    static EntityId _replaceOld = EntityId::null;
    static uint16_t _replaceObject = 0;
    static std::vector<uint64_t> _replaceOrders;
    static World::TilePos2 _replaceTile{};

    static std::vector<uint64_t> rawOrders(const Vehicles::VehicleHead& head)
    {
        std::vector<uint64_t> raw;
        for (auto& order : Vehicles::OrderRingView(head.orderTableOffset))
        {
            raw.push_back(order.getRaw());
        }
        return raw;
    }

    static void findCopyPair()
    {
        _copySource = EntityId::null;
        _copyTarget = EntityId::null;
        const auto company = CompanyManager::getControllingId();
        for (auto* source : VehicleManager::VehicleList())
        {
            if (source->owner != company || source->sizeOfOrderTable <= 2)
            {
                continue;
            }
            for (auto* target : VehicleManager::VehicleList())
            {
                if (target == source || target->owner != company || target->vehicleType != source->vehicleType || target->mode != source->mode)
                {
                    continue;
                }
                if (rawOrders(*target) == rawOrders(*source))
                {
                    continue; // already identical, the copy would prove nothing
                }
                _copySource = source->id;
                _copyTarget = target->id;
                return;
            }
        }
    }

    static void checkOrdersCopied()
    {
        auto* source = EntityManager::get<Vehicles::VehicleHead>(_copySource);
        auto* target = EntityManager::get<Vehicles::VehicleHead>(_copyTarget);
        const bool pass = source != nullptr && target != nullptr && rawOrders(*source) == rawOrders(*target);
        result("orderscopy-equal", pass, fmt::format("source {} ({} orders), target {} ({} orders)",
            enumValue(_copySource), source ? rawOrders(*source).size() : 0, enumValue(_copyTarget), target ? rawOrders(*target).size() : 0));
    }

    // v4.10 order offsets (OrderManager.h rawOrderAt): the client sends two deletes for the
    // copy source - one at an offset inside the first order (must be refused, table unchanged)
    // and one at the first order's offset but carrying the second order's content, as if the
    // table had moved since the click (must delete exactly the second order).
    static std::vector<uint64_t> _offsetBefore;

    static void rememberOffsetCase()
    {
        auto* head = EntityManager::get<Vehicles::VehicleHead>(_copySource);
        _offsetBefore = head != nullptr ? rawOrders(*head) : std::vector<uint64_t>{};
    }

    static void checkOffsetCase()
    {
        auto* head = EntityManager::get<Vehicles::VehicleHead>(_copySource);
        auto expected = _offsetBefore;
        if (expected.size() >= 2)
        {
            expected.erase(expected.begin() + 1);
        }
        const auto now = head != nullptr ? rawOrders(*head) : std::vector<uint64_t>{};
        result("orderoffset-right-order", head != nullptr && _offsetBefore.size() >= 2 && now == expected,
            fmt::format("vehicle {}: {} orders before, {} after (expected {})", enumValue(_copySource), _offsetBefore.size(), now.size(), expected.size()));
    }

    // v4.11 "clone without route": the client clones the copy source with an empty order
    // table; both sides must see one vehicle more and one more without orders.
    struct CloneCount
    {
        int32_t heads = 0;
        int32_t withoutOrders = 0;
    };
    static CloneCount _cloneBefore;

    static CloneCount countHeads()
    {
        CloneCount c{};
        for (auto* head : VehicleManager::VehicleList())
        {
            // Only the players' company: the AI buys vehicles of its own meanwhile.
            if (head->owner != CompanyId(0))
            {
                continue;
            }
            c.heads++;
            if (head->sizeOfOrderTable <= 1)
            {
                c.withoutOrders++;
            }
        }
        return c;
    }

    static void checkCloneWithoutOrders()
    {
        const auto now = countHeads();
        result("clone-without-route", now.heads == _cloneBefore.heads + 1 && now.withoutOrders == _cloneBefore.withoutOrders + 1,
            fmt::format("vehicles {} -> {}, without orders {} -> {}", _cloneBefore.heads, now.heads, _cloneBefore.withoutOrders, now.withoutOrders));
    }

    static std::set<StationId> _pulledDown;

    static void checkOrdersCleared()
    {
        auto* target = EntityManager::get<Vehicles::VehicleHead>(_copyTarget);
        const bool pass = target != nullptr && rawOrders(*target).empty();
        result("ordersclear-empty", pass, fmt::format("target {} has {} orders", enumValue(_copyTarget), target ? rawOrders(*target).size() : 0));
    }

    // A placed road vehicle of the player with orders; replaced by its own model, so the case
    // works in any year.
    static void findReplaceCandidate()
    {
        _replaceOld = EntityId::null;
        const auto company = CompanyManager::getControllingId();
        for (auto* head : VehicleManager::VehicleList())
        {
            if (head->owner != company || head->mode != TransportMode::road || !head->isPlaced() || head->sizeOfOrderTable <= 1)
            {
                continue;
            }
            Vehicles::Vehicle train(*head);
            if (train.cars.empty())
            {
                continue;
            }
            _replaceOld = head->id;
            _replaceObject = train.cars.firstCar.front->objectId;
            return;
        }
    }

    static void rememberReplaceState()
    {
        auto* head = EntityManager::get<Vehicles::VehicleHead>(_replaceOld);
        _replaceOrders = head != nullptr ? rawOrders(*head) : std::vector<uint64_t>{};
        _replaceTile = head != nullptr ? World::TilePos2(World::toTileSpace(World::Pos2{ head->tileX, head->tileY })) : World::TilePos2{};
    }

    static void checkReplaced()
    {
        const bool oldGone = EntityManager::get<Vehicles::VehicleHead>(_replaceOld) == nullptr;
        EntityId found = EntityId::null;
        bool placedThere = false;
        bool running = false;
        for (auto* head : VehicleManager::VehicleList())
        {
            if (head->id == _replaceOld || head->mode != TransportMode::road || head->owner != CompanyManager::getControllingId())
            {
                continue;
            }
            if (rawOrders(*head) != _replaceOrders)
            {
                continue;
            }
            found = head->id;
            // Placed at all is the proof: placeDownVehicle at the old spot is the only way it
            // gets placed. Its tile is no use here - by the check it has driven on.
            placedThere = head->isPlaced();
            running = !head->hasVehicleFlags(Vehicles::VehicleFlags::commandStop);
            if (placedThere)
            {
                break;
            }
        }
        result("replace-old-sold", oldGone, fmt::format("old vehicle {}", enumValue(_replaceOld)));
        result("replace-new-has-orders", found != EntityId::null, fmt::format("new vehicle {} with {} orders", enumValue(found), _replaceOrders.size()));
        result("replace-new-placed", placedThere, fmt::format("old vehicle stood at tile ({},{})", _replaceTile.x, _replaceTile.y));
        result("replace-new-running", running, "the replacement drives on");
    }

    static void requestSave(const std::string& label)
    {
        const auto tick = currentTick() + kGap;
        _pendingSaves.push_back({ tick, label });
        send(fmt::format("SAVE {} {}", tick, label));
    }

    static void addStep(const std::string& name, uint32_t delayAfter, std::function<void()> action)
    {
        _steps.push_back({ name, std::move(action), delayAfter });
    }

    static void addGhostRound(int round, uint32_t waitAfterCheck)
    {
        const auto tag = fmt::format("ghost-{}", round);
        addStep(tag + "-place", kGap, [round, tag]() {
            placeForgottenGhost(ownCandidate(), kSideBoth, tag);
            send(fmt::format("GHOST {}", round));
        });
        // Any replicated command will do - the sweep runs before every one of them.
        addStep(tag + "-trigger", kGap, []() { setSpeed(SceneManager::getGameSpeed(), "trigger for the ghost sweep"); });
        addStep(tag + "-check", waitAfterCheck, [round, tag]() {
            checkGhostGone(tag + "-swept");
            send(fmt::format("CHECK-GHOST {}", round));
        });
    }

    static void buildPlan()
    {
        const auto soak = soakTicks();
        const bool haveSignals = _candidates.size() >= 2;

        // Still at normal speed, so the picture shows the track growing at a human pace.
        addStep("buildshot-start", 60, []() {
            findBuildShotLine();
            if (_buildShotPieces.empty())
            {
                return;
            }
            const auto centre = buildShotCentre();
            if (auto* main = Ui::WindowManager::getMainWindow(); main != nullptr)
            {
                main->viewportCentreOnTile(centre);
            }
            // The construction window marks the host as the one building.
            Ui::Windows::Construction::openWithFlags(_buildShotPieces.front().trackObjectId);
            send(fmt::format("BUILDSHOT {} {} {}", centre.x, centre.y, centre.z));
            Logging::info("SELFTEST-SHOT: buildshot starts at ({}, {}, {})", centre.x, centre.y, centre.z);
        });
        for (int i = 0; i < kBuildShotPieces; i++)
        {
            addStep(fmt::format("buildshot-piece-{}", i), kBuildShotPieceTicks, [i]() {
                if (static_cast<size_t>(i) < _buildShotPieces.size())
                {
                    issue(fmt::format("createTrack buildshot piece {}", i), _buildShotPieces[i]);
                }
            });
        }
        addStep("buildshot-hold", 100, []() {
            if (!_buildShotPieces.empty())
            {
                Logging::info("SELFTEST-SHOT: buildshot complete");
            }
        });
        addStep("buildshot-remove", 60, []() {
            Ui::WindowManager::close(Ui::WindowType::construction);
            for (const auto& piece : _buildShotPieces)
            {
                GameCommands::TrackRemovalArgs remove;
                remove.pos = piece.pos;
                remove.rotation = piece.rotation;
                remove.trackId = piece.trackId;
                remove.index = 0;
                remove.trackObjectId = piece.trackObjectId;
                issue("removeTrack buildshot piece", remove);
            }
        });

        addStep("speed-fast", kGap, []() { setSpeed(GameSpeed::FastForward, "test pace"); });

        if (!_candidates.empty())
        {
            addStep("station-preview", kGap, []() { checkStationPreviewRoundTrip(_candidates.back()); });
            addStep("station-forgotten", kGap, []() { placeForgottenStationPreview(_candidates.back()); });
            addStep("station-forgotten-trigger", kGap, []() { setSpeed(SceneManager::getGameSpeed(), "trigger for the station preview sweep"); });
            addStep("station-forgotten-check", kGap, []() {
                const auto s = inspectStation(_candidates.back());
                result("stationghost-swept", s.trackFound && !s.element && !s.trackFlag && s.clearZ == _stationPreviewClearZ,
                    fmt::format("{} (clearZ before the preview {})", describe(s), _stationPreviewClearZ));
            });
        }

        if (haveSignals)
        {
            addGhostRound(1, kGap);

            addStep("signals-build", kGap, []() {
                issue("createSignal c0 both sides", placement(_candidates[0], kSideBoth));
                send("SIGNAL");
            });
            addStep("signals-check-built", kGap, []() {
                checkRealSignals("signals-built", true);
                send("CHECK-SIGNAL");
            });
            addStep("signals-remove", kGap, []() {
                issue("removeSignal c0 both sides", removal(_candidates[0], kSideBoth));
                send("UNSIGNAL");
            });
            addStep("signals-check-removed", kGap, []() {
                checkRealSignals("signals-removed", false);
                send("CHECK-UNSIGNAL");
            });
        }

        if (soak > 0)
        {
            addStep("soak-start", kGap, []() { setSpeed(GameSpeed::ExtraFastForward, "soak"); });
            uint32_t planned = 0;
            if (haveSignals)
            {
                // Ghost rounds during the soak run with the AI active and several ticks per
                // frame, which is where the updating company is least predictable when the
                // sweep asks RemoveSignal to remove a preview.
                for (int round = 2; planned + kGhostRoundPeriod <= soak; round++)
                {
                    addGhostRound(round, kGhostRoundPeriod - 2 * kGap);
                    planned += kGhostRoundPeriod;
                }
            }
            if (planned < soak)
            {
                addStep("soak-wait", soak - planned, []() {});
            }
            addStep("soak-end", kGap, []() { setSpeed(GameSpeed::FastForward, "soak over"); });
        }

        if (haveSignals)
        {
            // The next part may well make the worlds diverge, so keep a comparable snapshot
            // of everything before it.
            addStep("checkpoint", 2 * kGap, []() { requestSave("checkpoint"); });

            // One side of a real signal plus a preview on the other side. CreateSignal marks
            // only that side as a ghost and leaves the element itself unmarked, so a sweep
            // that only asks element.isGhost() never sees it.
            addStep("side-real-left", kGap, []() { issue("createSignal side-candidate left", placement(sideCandidate(), kSideLeft)); });
            addStep("side-ghost", kGap, []() { send("SIDEGHOST"); });
            addStep("side-trigger", kGap, []() { setSpeed(SceneManager::getGameSpeed(), "trigger for the side ghost sweep"); });
            addStep("side-check", kGap, []() {
                const auto s = inspect(sideCandidate());
                result("sideghost-host-left-only", s.left && !s.leftGhost && !s.right, describe(s));
                send("CHECK-SIDEGHOST");
            });
            // The player on the other machine now builds a real signal exactly where the
            // forgotten preview sits. CMD-EXEC / CMD-MISMATCH show whether both sides agree.
            addStep("side-real-right", kGap, []() { issue("createSignal side-candidate right", placement(sideCandidate(), kSideRight)); });
            addStep("side-check-real", kGap, []() {
                const auto s = inspect(sideCandidate());
                result("sideghost-real-both", s.left && s.right && !s.leftGhost && !s.rightGhost && !s.elementGhost, describe(s));
                send("CHECK-SIDE-REAL");
            });
            addStep("side-cleanup", kGap, []() { issue("removeSignal side-candidate both", removal(sideCandidate(), kSideBoth)); });
            addStep("side-check-end", kGap, []() {
                const auto s = inspect(sideCandidate());
                result("sideghost-cleanup", !s.trackFlag && !s.element, describe(s));
                send("CHECK-SIDE-END");
            });
        }

        addStep("sellcar-stop", 2 * kGap, []() {
            _sellHead = findTrainToShorten();
            if (_sellHead == EntityId::null)
            {
                Logging::info("SELFTEST: no train with two or more cars of the player company - sell case skipped");
                return;
            }
            GameCommands::VehicleChangeRunningModeArgs stopArgs{};
            stopArgs.head = _sellHead;
            stopArgs.mode = GameCommands::VehicleChangeRunningModeArgs::Mode::stopVehicle;
            issue(fmt::format("stop train {} before selling one of its cars", enumValue(_sellHead)), stopArgs);
        });
        addStep("sellcar-open", kGap, []() {
            if (_sellHead == EntityId::null)
            {
                return;
            }
            auto* head = EntityManager::get<Vehicles::VehicleHead>(_sellHead);
            _sellCarsBefore = countCars(_sellHead);
            _windowCrashesBefore = Ui::WindowManager::getWindowCrashCount();
            // What a player looking at their train would have open: its car list and the
            // company's vehicle list.
            Ui::Windows::Vehicle::Details::open(head);
            Ui::Windows::VehicleList::open(CompanyManager::getControllingId(), head->vehicleType);
            Logging::info("SELFTEST: host opened the windows of train {} ({} cars), client sells one car",
                enumValue(_sellHead), _sellCarsBefore);
            send(fmt::format("SELLCAR {}", enumValue(_sellHead)));
        });
        addStep("sellcar-check", kGap, []() {
            if (_sellHead == EntityId::null)
            {
                return;
            }
            checkTrainShortened();
            const auto crashes = Ui::WindowManager::getWindowCrashCount() - _windowCrashesBefore;
            result("sellcar-host-windows-survived", crashes == 0, fmt::format("{} window(s) threw", crashes));
            send("CHECK-SELLCAR");
            checkActivityLine(false);
            takePingScreenshot();
        });

        // A picture of the player balance window, which the players found hard to read.
        // (A screenshot of the network menu does not work this way: a dropdown opened from
        // code is closed again by the input handling, as no mouse is over the button.)
        addStep("balance-shot", 120, []() {
            Ui::Windows::PlayerBalance::open();
            Ui::triggerScreenshotCountdown(8, Ui::ScreenshotType::regular);
            Logging::info("SELFTEST-SHOT: host opened the player balance and takes a screenshot");
        });
        addStep("balance-close", kGap, []() { Ui::WindowManager::close(Ui::WindowType::playerBalance); });

        addStep("orderscopy-start", kGap, []() {
            findCopyPair();
            if (_copySource == EntityId::null)
            {
                Logging::info("SELFTEST: no two vehicles of the same kind with different orders - copy case skipped");
                return;
            }
            send(fmt::format("COPYORDERS {} {}", enumValue(_copyTarget), enumValue(_copySource)));
        });
        addStep("orderscopy-check", kGap, []() {
            if (_copySource == EntityId::null)
            {
                return;
            }
            checkOrdersCopied();
            send("CHECK-COPYORDERS");
        });
        // v4.9 route manager: the client clears the route the copy just gave the target (one
        // vehicleOrdersCopy without a source); both must see it empty. The host has the route
        // manager open meanwhile, so its list is drawn while the orders change.
        addStep("ordersclear-start", kGap, []() {
            if (_copySource == EntityId::null)
            {
                return;
            }
            Ui::Windows::RouteManager::open();
            send(fmt::format("CLEARORDERS {}", enumValue(_copyTarget)));
        });
        addStep("orderoffset-start", kGap, []() {
            auto* head = _copySource == EntityId::null ? nullptr : EntityManager::get<Vehicles::VehicleHead>(_copySource);
            if (head == nullptr || rawOrders(*head).size() < 2)
            {
                Logging::info("SELFTEST: copy source has fewer than two orders - order offset case skipped");
                _offsetBefore.clear();
                return;
            }
            rememberOffsetCase();
            send(fmt::format("ORDEROFFSET {}", enumValue(_copySource)));
        });
        addStep("orderoffset-check", kGap, []() {
            if (_offsetBefore.size() < 2)
            {
                return;
            }
            checkOffsetCase();
            send("CHECK-ORDEROFFSET");
        });
        addStep("clone-start", kGap, []() {
            if (_copySource == EntityId::null)
            {
                return;
            }
            _cloneBefore = countHeads();
            send(fmt::format("CLONENOROUTE {}", enumValue(_copySource)));
        });
        addStep("clone-check", kGap, []() {
            if (_copySource == EntityId::null)
            {
                return;
            }
            checkCloneWithoutOrders();
            send("CHECK-CLONENOROUTE");
        });
        addStep("ordersclear-check", kGap, []() {
            Ui::WindowManager::close(Ui::WindowType::routeManager);
            if (_copySource == EntityId::null)
            {
                return;
            }
            checkOrdersCleared();
            send("CHECK-CLEARORDERS");
        });
        // Selling - and so replacing - needs a vehicle that stands still, as in the game: the
        // player stops it first (or catches it at a stop). The host stops it, the client
        // replaces it once it has come to a halt.
        addStep("replace-stop", 2 * kGap, []() {
            findReplaceCandidate();
            if (_replaceOld == EntityId::null)
            {
                Logging::info("SELFTEST: no placed road vehicle with orders - replace case skipped");
                return;
            }
            GameCommands::VehicleChangeRunningModeArgs stopArgs{};
            stopArgs.head = _replaceOld;
            stopArgs.mode = GameCommands::VehicleChangeRunningModeArgs::Mode::stopVehicle;
            issue(fmt::format("stop vehicle {} before replacing it", enumValue(_replaceOld)), stopArgs);
        });
        addStep("replace-start", kGap, []() {
            if (_replaceOld == EntityId::null)
            {
                return;
            }
            rememberReplaceState();
            send(fmt::format("REPLACE {} {}", enumValue(_replaceOld), _replaceObject));
        });
        addStep("replace-check", kGap, []() {
            if (_replaceOld == EntityId::null)
            {
                return;
            }
            checkReplaced();
            send("CHECK-REPLACE");
        });

        // 28.12.2026: several stops pulled down at once from the list of a town.
        addStep("stops-remove", 2 * kGap, []() {
            _pulledDown.clear();
            for (const auto& station : StationManager::stations())
            {
                if (station.owner == CompanyManager::getControllingId() && (station.flags & StationFlags::flag_5) == StationFlags::none
                    && (station.flags & StationFlags::allModes) == StationFlags::transportModeRoad && _pulledDown.size() < 3)
                {
                    _pulledDown.insert(station.id());
                }
            }
            const auto parts = Ui::Windows::Town::removeStops(_pulledDown);
            Logging::info("SELFTEST: {} stops, {} parts to pull down", _pulledDown.size(), parts);
        });
        addStep("stops-check", kGap, []() {
            const auto left = std::count_if(_pulledDown.begin(), _pulledDown.end(), [](StationId id) {
                const auto* station = StationManager::get(id);
                return station != nullptr && !station->empty() && station->stationTileSize != 0;
            });
            result("stops-removed", !_pulledDown.empty() && left == 0, fmt::format("{} of {} stops still there", left, _pulledDown.size()));
        });

        // A deliberate desync, to prove the whole chain works: the client draws one random
        // number from the shared rng that the host does not draw. Both sides must then
        // detect it, save a snapshot at the same tick, and the client must pull a fresh
        // world - after which the final comparison below has to find the worlds equal
        // again. Generous wait: the resync freezes the client while the state transfers,
        // and the lead brake then holds the host as well.
        addStep("desync-inject", 3 * kGap, []() {
            _snapshotsBefore = DesyncGuard::getSnapshotCount();
            send("DESYNC-INJECT");
        });
        addStep("desync-check", kGap, []() {
            result("desync-snapshot-host", DesyncGuard::getSnapshotCount() > _snapshotsBefore,
                fmt::format("{} snapshot(s) since the injection", DesyncGuard::getSnapshotCount() - _snapshotsBefore));
            send("CHECK-DESYNC");
        });

        addStep("final-save", kGap, []() { requestSave("final"); });

        Logging::info("SELFTEST: plan has {} steps, soak {} ticks, signal steps {}", _steps.size(), soak, haveSignals ? "on" : "off");
    }

    static void handleAsHost(const std::string& verb, const std::vector<std::string>& args)
    {
        if (verb == "READY" && !_started)
        {
            _started = true;
            findCandidates();
            checkFoodBrands();
            buildPlan();
            _nextStepTick = currentTick();
        }
        else if (verb == "SAVED" && !args.empty() && args[0] == "final")
        {
            _clientFinalSaved = true;
            if (_finalSaved)
            {
                _exitAtMs = Platform::getTime() + 1000;
            }
        }
    }

    static void handleAsClient(const std::string& verb, const std::vector<std::string>& args)
    {
        const bool haveSignals = _candidates.size() >= 2;
        if (verb == "SAVE" && args.size() >= 2)
        {
            _pendingSaves.push_back({ static_cast<uint32_t>(std::stoul(args[0])), args[1] });
            return;
        }
        if (verb == "SELLCAR" && !args.empty())
        {
            _sellHead = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            _sellCarsBefore = countCars(_sellHead);
            auto* head = EntityManager::get<Vehicles::VehicleHead>(_sellHead);
            if (head == nullptr || _sellCarsBefore < 2)
            {
                result("sellcar-client-found-train", false, "train missing or too short on the client");
                return;
            }
            // The last car, sold on its own - not the whole train.
            Vehicles::Vehicle train(*head);
            EntityId lastCar = EntityId::null;
            for (auto& car : train.cars)
            {
                lastCar = car.front->id;
            }
            GameCommands::VehicleSellArgs sellArgs{};
            sellArgs.car = lastCar;
            issue(fmt::format("vehicleSell car {} of train {}", enumValue(lastCar), enumValue(_sellHead)), sellArgs);
            return;
        }
        if (verb == "CHECK-SELLCAR")
        {
            checkTrainShortened();
            checkActivityLine(true);
            return;
        }
        if (verb == "PINGSHOT")
        {
            Network::jumpToLastMapPing();
            Ui::triggerScreenshotCountdown(40, Ui::ScreenshotType::regular);
            Logging::info("SELFTEST-SHOT: client jumped to the ping and takes a screenshot");
            return;
        }
        if (verb == "BUILDSHOT" && args.size() >= 3)
        {
            const Pos3 centre(static_cast<coord_t>(std::stoi(args[0])), static_cast<coord_t>(std::stoi(args[1])),
                static_cast<coord_t>(std::stoi(args[2])));
            if (auto* main = Ui::WindowManager::getMainWindow(); main != nullptr)
            {
                main->viewportCentreOnTile(centre);
            }
            Logging::info("SELFTEST-SHOT: client watches the build shot at ({}, {}, {})", centre.x, centre.y, centre.z);
            return;
        }
        if (verb == "COPYORDERS" && args.size() >= 2)
        {
            _copyTarget = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            _copySource = EntityId(static_cast<uint16_t>(std::stoul(args[1])));
            GameCommands::VehicleOrdersCopyArgs copyArgs{};
            copyArgs.head = _copyTarget;
            copyArgs.source = _copySource;
            issue(fmt::format("vehicleOrdersCopy {} <- {}", args[0], args[1]), copyArgs);
            return;
        }
        if (verb == "CHECK-COPYORDERS")
        {
            checkOrdersCopied();
            return;
        }
        if (verb == "CLEARORDERS" && !args.empty())
        {
            _copyTarget = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            GameCommands::VehicleOrdersCopyArgs clearArgs{};
            clearArgs.head = _copyTarget;
            clearArgs.source = EntityId::null;
            issue(fmt::format("vehicleOrdersCopy {} <- none (clear)", args[0]), clearArgs);
            return;
        }
        if (verb == "CHECK-CLEARORDERS")
        {
            checkOrdersCleared();
            return;
        }
        if (verb == "ORDEROFFSET" && !args.empty())
        {
            _copySource = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            rememberOffsetCase();
            auto* head = EntityManager::get<Vehicles::VehicleHead>(_copySource);
            if (head == nullptr || _offsetBefore.size() < 2)
            {
                return;
            }
            Vehicles::OrderRingView orders(head->orderTableOffset);
            auto it = orders.begin();
            const auto firstOffset = (*it).getOffset() - head->orderTableOffset;
            GameCommands::VehicleOrderDeleteArgs bad{};
            bad.head = _copySource;
            bad.orderOffset = firstOffset + 1; // inside the first order
            issue(fmt::format("vehicleOrderDelete {} at offset {} (inside an order)", args[0], bad.orderOffset), bad);
            GameCommands::VehicleOrderDeleteArgs stale{};
            stale.head = _copySource;
            stale.orderOffset = firstOffset;
            stale.expectedRaw = _offsetBefore[1];
            issue(fmt::format("vehicleOrderDelete {} at offset {} meaning the second order", args[0], firstOffset), stale);
            return;
        }
        if (verb == "CHECK-ORDEROFFSET")
        {
            checkOffsetCase();
            return;
        }
        if (verb == "CLONENOROUTE" && !args.empty())
        {
            _cloneBefore = countHeads();
            GameCommands::VehicleCloneArgs cloneArgs{};
            cloneArgs.vehicleHeadId = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            cloneArgs.withoutOrders = true;
            issue(fmt::format("vehicleClone {} without route", args[0]), cloneArgs);
            return;
        }
        if (verb == "CHECK-CLONENOROUTE")
        {
            checkCloneWithoutOrders();
            return;
        }
        if (verb == "REPLACE" && args.size() >= 2)
        {
            _replaceOld = EntityId(static_cast<uint16_t>(std::stoul(args[0])));
            _replaceObject = static_cast<uint16_t>(std::stoul(args[1]));
            rememberReplaceState();
            GameCommands::VehicleReplaceArgs replaceArgs{};
            replaceArgs.head = _replaceOld;
            replaceArgs.objectId = _replaceObject;
            issue(fmt::format("vehicleReplace {} with object {}", args[0], args[1]), replaceArgs);
            return;
        }
        if (verb == "CHECK-REPLACE")
        {
            checkReplaced();
            return;
        }
        if (verb == "DESYNC-INJECT")
        {
            _snapshotsBefore = DesyncGuard::getSnapshotCount();
            _autoResyncsBefore = DesyncGuard::getAutoResyncCount();
            // Not one extra draw, as it was until 30.12.2026: this side then happened to need one
            // draw less right afterwards, both generators were equal again before the next check,
            // and the test failed although nothing was wrong with the detection. A changed state
            // never comes back by itself.
            Logging::info("SELFTEST: injecting a desync - changing the state of the shared rng");
            auto& rng = gPrng1();
            rng = Core::Prng(rng.srand_0() ^ 0x5A5A5A5A, rng.srand_1());
            return;
        }
        if (verb == "CHECK-DESYNC")
        {
            result("desync-snapshot-client", DesyncGuard::getSnapshotCount() > _snapshotsBefore,
                fmt::format("{} snapshot(s) since the injection", DesyncGuard::getSnapshotCount() - _snapshotsBefore));
            result("desync-auto-resynced", DesyncGuard::getAutoResyncCount() > _autoResyncsBefore && !Network::getNetworkStats().desynced,
                fmt::format("{} auto resync(s), still desynced={}", DesyncGuard::getAutoResyncCount() - _autoResyncsBefore,
                    Network::getNetworkStats().desynced));
            return;
        }
        if (!haveSignals)
        {
            Logging::warn("SELFTEST: host asked for '{}' but this side found no candidates", verb);
            result("candidates-" + verb, false, "no candidate track on the client");
            return;
        }

        if (verb == "GHOST" && !args.empty())
        {
            placeForgottenGhost(ownCandidate(), kSideBoth, "ghost-" + args[0]);
        }
        else if (verb == "CHECK-GHOST" && !args.empty())
        {
            checkGhostGone("ghost-" + args[0] + "-swept");
        }
        else if (verb == "SIGNAL")
        {
            issue("createSignal c1 both sides", placement(_candidates[1], kSideBoth));
        }
        else if (verb == "CHECK-SIGNAL")
        {
            checkRealSignals("signals-built", true);
        }
        else if (verb == "UNSIGNAL")
        {
            issue("removeSignal c1 both sides", removal(_candidates[1], kSideBoth));
        }
        else if (verb == "CHECK-UNSIGNAL")
        {
            checkRealSignals("signals-removed", false);
        }
        else if (verb == "SIDEGHOST")
        {
            placeForgottenGhost(sideCandidate(), kSideRight, "side");
            const auto s = inspect(sideCandidate());
            result("sideghost-placed", s.left && !s.leftGhost && s.right && s.rightGhost && !s.elementGhost, describe(s));
        }
        else if (verb == "CHECK-SIDEGHOST")
        {
            const auto s = inspect(sideCandidate());
            result("sideghost-swept", !s.right, describe(s));
        }
        else if (verb == "CHECK-SIDE-REAL")
        {
            const auto s = inspect(sideCandidate());
            result("sideghost-real-both", s.left && s.right && !s.leftGhost && !s.rightGhost && !s.elementGhost, describe(s));
        }
        else if (verb == "CHECK-SIDE-END")
        {
            const auto s = inspect(sideCandidate());
            result("sideghost-cleanup", !s.trackFlag && !s.element, describe(s));
        }
    }

    static void processInbox()
    {
        while (!_inbox.empty())
        {
            const auto message = std::move(_inbox.front());
            _inbox.pop_front();

            std::vector<std::string> tokens;
            size_t pos = 0;
            while (pos < message.size())
            {
                const auto end = message.find(' ', pos);
                const auto token = message.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
                if (!token.empty())
                {
                    tokens.push_back(token);
                }
                if (end == std::string::npos)
                {
                    break;
                }
                pos = end + 1;
            }
            // The server echoes every message back to its sender as well.
            if (tokens.size() < 3 || tokens[1] == roleName())
            {
                continue;
            }
            const std::vector<std::string> args(tokens.begin() + 3, tokens.end());
            try
            {
                if (_role == Role::host)
                {
                    handleAsHost(tokens[2], args);
                }
                else
                {
                    handleAsClient(tokens[2], args);
                }
            }
            catch (const std::exception& e)
            {
                Logging::error("SELFTEST: handling '{}' threw: {}", message, e.what());
                result("message-" + tokens[2], false, e.what());
            }
        }
    }

    void onChatMessage(std::string_view message)
    {
        if (isEnabled() && message.substr(0, 9) == "SELFTEST ")
        {
            _inbox.emplace_back(message);
        }
    }

    void onTickEnd(uint32_t tick)
    {
        if (!isEnabled() || _role == Role::none)
        {
            return;
        }
        while (!_pendingSaves.empty() && _pendingSaves.front().tick <= tick)
        {
            const auto save = _pendingSaves.front();
            _pendingSaves.pop_front();
            if (save.tick != tick)
            {
                result("save-" + save.label + "-on-time", false, fmt::format("requested for tick {}, taken at {}", save.tick, tick));
            }

            const auto directory = Platform::getUserDirectory() / "save" / "selftest"; // not PathId::save (= last folder saved into)
            Environment::autoCreateDirectory(directory);
            const auto path = directory / fmt::format("selftest_{}_{}.SV5", save.label, roleName());
            const auto path8 = path.u8string();
            const bool ok = S5::exportGameStateToFile(path, S5::SaveFlags::isAutosave | S5::SaveFlags::noWindowClose);
            // numMapAnimations: entries behind it are leftovers the game fills with copies of
            // the last live entry. They only matter to the world comparison (selbsttest.ps1).
            Logging::info("SELFTEST-SAVE: {} tick={} ok={} animations={} file={}", save.label, tick, ok,
                getGameState().numMapAnimations, path8.c_str());

            if (save.label == "final")
            {
                _finalSaved = true;
                if (_role == Role::client)
                {
                    send(fmt::format("SAVED final {}", tick));
                    // Give the message time to leave before the process goes away.
                    _exitAtMs = Platform::getTime() + 2000;
                }
                else
                {
                    _exitAtMs = Platform::getTime() + (_clientFinalSaved ? 1000 : 120000);
                }
            }
        }
    }

    void update()
    {
        if (!isEnabled())
        {
            return;
        }

        const auto nowMs = Platform::getTime();
        if (_startMs == 0)
        {
            _startMs = nowMs;
            Logging::info("SELFTEST: enabled, soak {} ticks", soakTicks());
        }

        // 660 s: the plain run takes about 560 s, the build shot another 10 s at normal speed.
        // OPENLOCO_SELFTEST_LIMIT: seconds, for slow runs (night in the sharp world on a busy machine).
        static const uint32_t limitSeconds = []() -> uint32_t {
            const char* value = std::getenv("OPENLOCO_SELFTEST_LIMIT");
            const auto seconds = value != nullptr ? std::strtoul(value, nullptr, 10) : 0;
            return seconds != 0 ? static_cast<uint32_t>(seconds) : 660 + soakTicks() / 50;
        }();
        const uint32_t limitMs = limitSeconds * 1000;
        if (nowMs - _startMs > limitMs)
        {
            result("watchdog", false, fmt::format("still running after {} s, step {}/{}", limitMs / 1000, _nextStep, _steps.size()));
            finish("watchdog");
        }
        if (_exitAtMs != 0 && nowMs >= _exitAtMs)
        {
            if (_role == Role::host && !_clientFinalSaved)
            {
                result("client-final-save", false, "client never reported its final save");
            }
            finish("done");
        }

        if (_role == Role::none)
        {
            if (!SceneManager::isNetworked() || SceneManager::isTitleMode())
            {
                // The first run never got past this point on the host while the network
                // layer itself was clearly hosting. Say what the scene flags were instead
                // of guessing.
                static uint32_t lastReportMs = 0;
                if (nowMs - lastReportMs >= 5000)
                {
                    lastReportMs = nowMs;
                    const auto stats = Network::getNetworkStats();
                    Logging::info("SELFTEST: waiting for a networked game - sceneFlags={:#x} networked={} networkHost={} title={} netLayer.networked={} netLayer.server={} connected={}",
                        static_cast<uint32_t>(SceneManager::getSceneFlags()), SceneManager::isNetworked(), SceneManager::isNetworkHost(),
                        SceneManager::isTitleMode(), stats.isNetworked, stats.isServer, Network::isConnected());
                }
                return;
            }
            _role = SceneManager::isNetworkHost() ? Role::host : Role::client;
            Logging::info("SELFTEST: running as {}", roleName());
        }

        processInbox();

        if (_role == Role::client)
        {
            if (_started || !Network::isConnected())
            {
                return;
            }
            // The tick jumps when the world arrives from the server, so only count from there.
            if (!_clientTickSeen || currentTick() < _clientFirstTick)
            {
                _clientTickSeen = true;
                _clientFirstTick = currentTick();
            }
            if (currentTick() >= _clientFirstTick + kClientReadyAfterTicks)
            {
                _started = true;
                findCandidates();
                checkFoodBrands();
                send("READY");
            }
            return;
        }

        if (_started && _nextStep < _steps.size() && currentTick() >= _nextStepTick)
        {
            auto& step = _steps[_nextStep++];
            Logging::info("SELFTEST: step {}/{} '{}' at tick {}", _nextStep, _steps.size(), step.name, currentTick());
            try
            {
                step.action();
            }
            catch (const std::exception& e)
            {
                result("step-" + step.name, false, e.what());
            }
            _nextStepTick = currentTick() + step.delayAfter;
        }
    }
}
