#include "StationLabels.h"
#include "CompanyManager.h"
#include "Config.h"
#include "Input.h"
#include "Limits.h"
#include "Map/MapSelection.h"
#include "Station.h"
#include "StationManager.h"
#include "Ui/WindowManager.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <tuple>
#include <vector>

namespace OpenLoco::StationLabels
{
    struct Selection
    {
        uint64_t fingerprint = 0;
        std::bitset<Limits::kMaxStations> shown;
    };
    static std::array<Selection, 4> _selections;
    static uint32_t _revision = 0;
    static std::bitset<Limits::kMaxTowns> _listedTowns;
    static StationId _marked = StationId::null;

    // Looked up rather than reported by the windows, so nothing stays behind when one is closed.
    static void readTownWindows()
    {
        std::bitset<Limits::kMaxTowns> towns;
        auto marked = StationId::null;
        for (size_t i = 0; i < Ui::WindowManager::count(); i++)
        {
            const auto* window = Ui::WindowManager::get(i);
            if (window->type != Ui::WindowType::town || window->currentTab != Ui::Windows::Town::kStationsTab || window->number >= towns.size())
            {
                continue;
            }
            towns.set(window->number);
            if (window->rowHover != -1)
            {
                marked = StationId(window->rowHover);
            }
        }
        if (towns != _listedTowns || marked != _marked)
        {
            _listedTowns = towns;
            _marked = marked;
            _revision++;
        }
    }

    static bool isSwitchedOn()
    {
        return Config::get().stationNamesTidy && !Input::hasFlag(Input::Flags::toolActive);
    }

    static bool isTidy(uint8_t zoom)
    {
        return zoom > 0 && zoom < _selections.size() && isSwitchedOn();
    }

    static bool isListed(const Station& station)
    {
        return (station.flags & StationFlags::flag_5) == StationFlags::none;
    }

    static int importance(const Station& station)
    {
        const auto has = [&](StationFlags mode) { return (station.flags & mode) != StationFlags::none; };
        return has(StationFlags::transportModeAir) ? 3
            : has(StationFlags::transportModeRail) ? 2
            : has(StationFlags::transportModeWater) ? 1
                                                    : 0;
    }

    static uint64_t fingerprint(uint8_t zoom)
    {
        // FNV-1a over everything that decides about the plates.
        uint64_t hash = 14695981039346656037ull;
        const auto add = [&hash](uint64_t value) { hash = (hash ^ value) * 1099511628211ull; };
        add(enumValue(CompanyManager::getControllingId()));
        for (const auto& station : StationManager::stations())
        {
            const auto& frame = station.labelFrame;
            add(enumValue(station.id()));
            add(enumValue(station.flags & (StationFlags::allModes | StationFlags::flag_5)));
            add(enumValue(station.owner));
            add(station.stationTileSize);
            add(static_cast<uint64_t>(static_cast<uint16_t>(frame.left[zoom])) << 48 | static_cast<uint64_t>(static_cast<uint16_t>(frame.right[zoom])) << 32
                | static_cast<uint64_t>(static_cast<uint16_t>(frame.top[zoom])) << 16 | static_cast<uint16_t>(frame.bottom[zoom]));
        }
        return hash | 1; // never 0, that is "not worked out yet"
    }

    uint32_t revision()
    {
        return _revision;
    }

    void update(uint8_t zoom)
    {
        readTownWindows();
        static bool wasOn = false;
        if (const bool on = isSwitchedOn(); on != wasOn)
        {
            wasOn = on;
            _revision++;
        }
        if (!isTidy(zoom))
        {
            return;
        }
        auto& selection = _selections[zoom];
        const auto now = fingerprint(zoom);
        if (now == selection.fingerprint)
        {
            return;
        }
        selection.fingerprint = now;

        std::vector<const Station*> stations;
        for (const auto& station : StationManager::stations())
        {
            if (isListed(station) && importance(station) > 0)
            {
                stations.push_back(&station);
            }
        }
        // The player's own stations first, then by kind and size. The id last: the choice must not
        // jump from one frame to the next. The place on the map does not matter, nor does the part
        // of it that is on the screen, so names do not come and go while the view is moved.
        const auto own = CompanyManager::getControllingId();
        const auto key = [own](const Station& s) { return std::tuple(s.owner != own, -importance(s), -static_cast<int>(s.stationTileSize), enumValue(s.id())); };
        std::sort(stations.begin(), stations.end(), [&](const Station* a, const Station* b) { return key(*a) < key(*b); });

        const auto before = selection.shown;
        selection.shown.reset();
        std::vector<const LabelFrame*> taken;
        for (const auto* station : stations)
        {
            const auto& f = station->labelFrame;
            const bool covered = std::any_of(taken.begin(), taken.end(), [&](const LabelFrame* t) {
                return f.left[zoom] <= t->right[zoom] && f.right[zoom] >= t->left[zoom] && f.top[zoom] <= t->bottom[zoom] && f.bottom[zoom] >= t->top[zoom];
            });
            if (!covered)
            {
                taken.push_back(&f);
                selection.shown.set(enumValue(station->id()));
            }
        }
        if (before != selection.shown)
        {
            _revision++;
        }
    }

    bool isShown(const Station& station, uint8_t zoom)
    {
        if (!isTidy(zoom) || _selections[zoom].shown.test(enumValue(station.id())))
        {
            return true;
        }
        if (enumValue(station.town) < _listedTowns.size() && _listedTowns.test(enumValue(station.town)))
        {
            return true;
        }
        return World::hasMapSelectionFlag(World::MapSelectionFlags::hoveringOverStation) && station.id() == Input::getHoveredStationId();
    }

    bool isMarked(const Station& station)
    {
        return _marked != StationId::null && station.id() == _marked;
    }
}
