// Multiplayer edition (v4.9): one window for the routes of all own vehicles.
//
// Wish of the players after the sixth internet game: routes were deleted order by order (one
// vehicleOrderDelete per order, 40 in a row in the client log) and copied vehicle by vehicle.
// Here the own vehicles are listed with their stops; several can be selected and their routes
// deleted or replaced by the route of a template vehicle in one go. Every change goes through
// the replicated vehicleOrdersCopy command (with no source it clears the route), one per
// vehicle - nothing here touches game state directly.

#include "Entities/EntityManager.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/Vehicles/VehicleOrdersCopy.h"
#include "Graphics/Colour.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ButtonWidget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/WindowManager.h"
#include "Vehicles/LineNumbers.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "World/CompanyManager.h"
#include "World/StationManager.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace OpenLoco::Ui::Windows::RouteManager
{
    static constexpr Ui::Size kWindowSize = { 560, 320 };
    static constexpr uint8_t kRowHeight = 12;

    enum Widx
    {
        frame,
        title,
        close,
        panel,
        filter,
        scrollview,
        selectAll,
        selectNone,
        copyTemplate,
        deleteSelected,
        deleteAll,
        view,
    };

    static constexpr auto _widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, kWindowSize, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { kWindowSize.width - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::route_manager_title),
        Widgets::ImageButton({ kWindowSize.width - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { kWindowSize.width, kWindowSize.height - 15 }, WindowColour::secondary),
        Widgets::Button({ 4, 19 }, { 160, 12 }, WindowColour::secondary, StringIds::wcolour2_stringid, StringIds::tooltip_route_filter),
        Widgets::ScrollView({ 4, 35 }, { kWindowSize.width - 8, 228 }, WindowColour::secondary, Scrollbars::vertical),
        Widgets::Button({ 4, 267 }, { 110, 12 }, WindowColour::secondary, StringIds::route_select_all),
        Widgets::Button({ 118, 267 }, { 110, 12 }, WindowColour::secondary, StringIds::route_select_none),
        Widgets::Button({ 232, 267 }, { 210, 12 }, WindowColour::secondary, StringIds::route_copy_template, StringIds::tooltip_route_copy_template),
        Widgets::Button({ 4, 283 }, { 224, 12 }, WindowColour::secondary, StringIds::route_delete_selected),
        Widgets::Button({ 232, 283 }, { 210, 12 }, WindowColour::secondary, StringIds::route_delete_all),
        Widgets::Button({ 446, 283 }, { 110, 12 }, WindowColour::secondary, StringIds::wcolour2_stringid, StringIds::tooltip_route_view)

    );

    // 0 = all, then VehicleType + 1.
    static uint8_t _filter = 0;
    static std::set<EntityId> _selected;
    static EntityId _template = EntityId::null;
    static std::vector<EntityId> _rows;

    // 28.12.2026: all vehicles that go to the same stops in the same order, wherever they begin.
    struct Line
    {
        EntityId example = EntityId::null;
        std::vector<EntityId> vehicles;
        currency32_t profit = 0;
    };
    static std::vector<Line> _lines;
    static bool _byLine = false;

    static constexpr StringId kFilterNames[] = {
        StringIds::route_filter_all,
        StringIds::route_filter_trains,
        StringIds::route_filter_buses,
        StringIds::route_filter_trucks,
        StringIds::route_filter_trams,
        StringIds::route_filter_aircraft,
        StringIds::route_filter_ships,
    };

    static const WindowEventList& getEvents();

    static Vehicles::VehicleHead* headOf(EntityId id)
    {
        auto* head = EntityManager::get<Vehicles::VehicleHead>(id);
        if (head == nullptr || head->owner != CompanyManager::getControllingId())
        {
            return nullptr;
        }
        return head;
    }

    // Per month, as in the list of vehicles.
    static currency32_t profitOf(const Vehicles::VehicleHead& head)
    {
        return Vehicles::Vehicle(head).veh2->totalRecentProfit() / 4;
    }

    static void refreshLines()
    {
        _lines.clear();
        std::map<std::vector<uint16_t>, size_t> known;
        for (const auto id : _rows)
        {
            const auto* head = EntityManager::get<Vehicles::VehicleHead>(id);
            const auto key = Vehicles::LineNumbers::keyOf(*head);
            if (key.empty())
            {
                continue;
            }
            const auto [it, isNew] = known.emplace(key, _lines.size());
            if (isNew)
            {
                _lines.push_back({ id, {}, 0 });
            }
            auto& line = _lines[it->second];
            line.vehicles.push_back(id);
            line.profit += profitOf(*head);
        }
        // What loses money is at the end, the best line on top.
        std::stable_sort(_lines.begin(), _lines.end(), [](const Line& a, const Line& b) { return a.profit > b.profit; });
    }

    static size_t rowsShown()
    {
        return _byLine ? _lines.size() : _rows.size();
    }

    static void refreshRows()
    {
        _rows.clear();
        for (auto* head : VehicleManager::VehicleList())
        {
            if (head->owner != CompanyManager::getControllingId())
            {
                continue;
            }
            if (_filter != 0 && static_cast<uint8_t>(head->vehicleType) + 1 != _filter)
            {
                continue;
            }
            _rows.push_back(head->id);
        }
        std::sort(_rows.begin(), _rows.end(), [](EntityId a, EntityId b) {
            const auto* ha = EntityManager::get<Vehicles::VehicleHead>(a);
            const auto* hb = EntityManager::get<Vehicles::VehicleHead>(b);
            if (ha->vehicleType != hb->vehicleType)
            {
                return ha->vehicleType < hb->vehicleType;
            }
            return ha->ordinalNumber < hb->ordinalNumber;
        });
        refreshLines();
        // Forget vehicles that are gone (sold, or another company's after a reload).
        for (auto it = _selected.begin(); it != _selected.end();)
        {
            it = headOf(*it) == nullptr ? _selected.erase(it) : std::next(it);
        }
        if (_template != EntityId::null && headOf(_template) == nullptr)
        {
            _template = EntityId::null;
        }
    }

    static std::string vehicleName(const Vehicles::VehicleHead& head)
    {
        char buffer[256]{};
        FormatArguments args{};
        args.push(head.ordinalNumber);
        StringManager::formatString(buffer, sizeof(buffer), head.name, args);
        return buffer;
    }

    struct RouteInfo
    {
        uint32_t orders = 0;
        std::string stops;
    };

    static RouteInfo routeOf(const Vehicles::VehicleHead& head)
    {
        RouteInfo info{};
        if (head.sizeOfOrderTable <= 1)
        {
            return info;
        }
        for (auto& order : Vehicles::OrderRingView(head.orderTableOffset))
        {
            info.orders++;
            const auto* stationOrder = order.as<Vehicles::OrderStopAt>();
            if (stationOrder == nullptr)
            {
                continue;
            }
            const auto* station = StationManager::get(stationOrder->getStation());
            if (station == nullptr)
            {
                continue;
            }
            char buffer[128]{};
            FormatArguments args{};
            args.push(station->town);
            StringManager::formatString(buffer, sizeof(buffer), station->name, args);
            if (!info.stops.empty())
            {
                info.stops += " - ";
            }
            info.stops += buffer;
            if (info.stops.size() > 200)
            {
                break;
            }
        }
        return info;
    }

    static void copyToBuffer(const std::string& text)
    {
        auto* buffer = const_cast<char*>(StringManager::getString(StringIds::buffer_2039));
        const auto len = std::min<size_t>(text.size(), 500);
        std::memcpy(buffer, text.data(), len);
        buffer[len] = '\0';
    }

    Window* open(uint8_t filter)
    {
        // v4.12: opened from the toolbar dropdown, which picks the vehicle type. A selection
        // never survives a change of type (as with the filter button): rows of the old type
        // would stay selected while hidden, and "delete selected" would clear their routes too.
        const auto newFilter = static_cast<uint8_t>(filter % std::size(kFilterNames));
        Window* window = WindowManager::bringToFront(WindowType::routeManager);
        if (window != nullptr)
        {
            if (newFilter != _filter)
            {
                _filter = newFilter;
                _selected.clear();
            }
            refreshRows();
            window->invalidate();
            return window;
        }
        // A fresh window starts with nothing selected. The selection lives in statics, and
        // after loading another game its vehicle ids can name different vehicles of the
        // player - pruning in refreshRows only catches ids that are gone altogether.
        _filter = newFilter;
        _selected.clear();
        _template = EntityId::null;
        window = WindowManager::createWindowCentred(WindowType::routeManager, kWindowSize, WindowFlags::none, getEvents());
        window->setWidgets(_widgets);
        window->initScrollWidgets();
        refreshRows();

        auto interface = ObjectManager::get<InterfaceSkinObject>();
        window->setColour(WindowColour::primary, interface->windowTitlebarColour);
        window->setColour(WindowColour::secondary, interface->windowOptionsColour);
        return window;
    }

    static void prepareDraw(Window& self)
    {
        refreshRows();
        const auto count = static_cast<uint16_t>(rowsShown());
        if (count != self.rowCount)
        {
            self.rowCount = count;
            self.initScrollWidgets();
        }
        auto args = FormatArguments(self.widgets[Widx::filter].textArgs);
        args.push(kFilterNames[_filter]);
        auto viewArgs = FormatArguments(self.widgets[Widx::view].textArgs);
        viewArgs.push(_byLine ? StringIds::route_view_vehicles : StringIds::route_view_lines);

        self.disabledWidgets = 0;
        if (_selected.empty())
        {
            self.disabledWidgets |= (1ULL << Widx::deleteSelected) | (1ULL << Widx::copyTemplate);
        }
        if (_template == EntityId::null)
        {
            self.disabledWidgets |= (1ULL << Widx::copyTemplate);
        }
        if (_rows.empty())
        {
            self.disabledWidgets |= (1ULL << Widx::deleteAll) | (1ULL << Widx::selectAll);
        }
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);
        auto tr = Gfx::TextRenderer(drawingCtx);

        {
            FormatArguments args{};
            args.push<int32_t>(static_cast<int32_t>(_selected.size()));
            args.push<int32_t>(static_cast<int32_t>(_rows.size()));
            tr.drawStringLeft(Point(self.x + 172, self.y + 20), Colour::black, StringIds::route_selected_count, args);
        }

        tr.drawStringRight(Point(self.x + kWindowSize.width - 18, self.y + 20), Colour::black, StringIds::route_profit_header);

        const auto* templateHead = headOf(_template);
        if (templateHead != nullptr)
        {
            copyToBuffer(vehicleName(*templateHead));
            FormatArguments args{};
            args.push(StringIds::buffer_2039);
            tr.drawStringLeftClipped(Point(self.x + 6, self.y + 302), kWindowSize.width - 12, Colour::black, StringIds::route_template, args);
        }
        else
        {
            tr.drawStringLeftClipped(Point(self.x + 6, self.y + 302), kWindowSize.width - 12, Colour::black, StringIds::route_template_none);
        }
    }

    static void drawProfit(Gfx::TextRenderer& tr, Point right, currency32_t profit)
    {
        FormatArguments args{};
        args.push(profit);
        tr.drawStringRight(right, Colour::black, profit < 0 ? StringIds::route_profit_neg : StringIds::route_profit_pos, args);
    }

    static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);
        const auto colour = self.getColour(WindowColour::secondary);
        drawingCtx.clearSingle(Colours::getShade(colour.c(), 4));
        const int16_t width = self.widgets[Widx::scrollview].width() - 14;

        // Check box: frame, then a filled centre when selected.
        const auto drawCheckBox = [&](int16_t y, bool selected) {
            drawingCtx.fillRect(2, y + 2, 10, y + 10, PaletteIndex::black0, Gfx::RectFlags::none);
            drawingCtx.fillRect(3, y + 3, 9, y + 9, Colours::getShade(colour.c(), 9), Gfx::RectFlags::none);
            if (selected)
            {
                drawingCtx.fillRect(4, y + 4, 8, y + 8, Colours::getShade(Colour::darkGreen, 5), Gfx::RectFlags::none);
            }
        };
        constexpr int16_t kProfitWidth = 80;

        int16_t y = 0;
        if (_byLine)
        {
            for (const auto& line : _lines)
            {
                const auto* head = headOf(line.example);
                if (head != nullptr)
                {
                    const bool selected = std::all_of(line.vehicles.begin(), line.vehicles.end(), [](EntityId id) { return _selected.count(id) != 0; });
                    if (selected)
                    {
                        drawingCtx.fillRect(0, y, width + 12, y + kRowHeight - 1, Colours::getShade(colour.c(), 6), Gfx::RectFlags::none);
                    }
                    drawCheckBox(y, selected);
                    FormatArguments countArgs{};
                    countArgs.push<int32_t>(static_cast<int32_t>(line.vehicles.size()));
                    tr.drawStringLeftClipped(Point(14, y), 90, Colour::black, StringIds::route_vehicle_count, countArgs);
                    // Buses and trams show this number on their front.
                    const auto number = Vehicles::LineNumbers::of(line.example);
                    copyToBuffer((number != 0 ? std::to_string(number) + ": " : std::string{}) + routeOf(*head).stops);
                    FormatArguments stopArgs{};
                    stopArgs.push(StringIds::buffer_2039);
                    tr.drawStringLeftClipped(Point(110, y), width - 110 - kProfitWidth, Colour::black, StringIds::black_stringid, stopArgs);
                    drawProfit(tr, Point(width, y), line.profit);
                }
                y += kRowHeight;
            }
            return;
        }
        for (const auto id : _rows)
        {
            const auto* head = headOf(id);
            if (head == nullptr)
            {
                y += kRowHeight;
                continue;
            }
            const bool selected = _selected.count(id) != 0;
            if (selected)
            {
                drawingCtx.fillRect(0, y, width + 12, y + kRowHeight - 1, Colours::getShade(colour.c(), 6), Gfx::RectFlags::none);
            }
            drawCheckBox(y, selected);

            std::string name = vehicleName(*head);
            if (id == _template)
            {
                name = "* " + name;
            }
            copyToBuffer(name);
            FormatArguments nameArgs{};
            nameArgs.push(StringIds::buffer_2039);
            tr.drawStringLeftClipped(Point(14, y), 150, Colour::black, StringIds::black_stringid, nameArgs);

            const auto route = routeOf(*head);
            if (route.orders == 0)
            {
                tr.drawStringLeftClipped(Point(170, y), width - 170, Colour::black, StringIds::route_no_orders);
            }
            else
            {
                FormatArguments countArgs{};
                countArgs.push<int32_t>(static_cast<int32_t>(route.orders));
                tr.drawStringLeft(Point(170, y), Colour::black, StringIds::route_order_count, countArgs);

                copyToBuffer(route.stops);
                FormatArguments stopArgs{};
                stopArgs.push(StringIds::buffer_2039);
                tr.drawStringLeftClipped(Point(240, y), width - 240 - kProfitWidth, Colour::black, StringIds::black_stringid, stopArgs);
            }
            drawProfit(tr, Point(width, y), profitOf(*head));
            y += kRowHeight;
        }
    }

    static void getScrollSize([[maybe_unused]] Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
    {
        scrollHeight = kRowHeight * std::max<int32_t>(1, static_cast<int32_t>(rowsShown()));
    }

    static void onScrollMouseDown(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        const auto row = static_cast<size_t>(y / kRowHeight);
        if (row >= rowsShown())
        {
            return;
        }
        if (_byLine)
        {
            // All vehicles of the line or none.
            const auto& line = _lines[row];
            const bool all = std::all_of(line.vehicles.begin(), line.vehicles.end(), [](EntityId id) { return _selected.count(id) != 0; });
            if (Input::hasKeyModifier(Input::KeyModifier::control))
            {
                _template = (_template == line.example) ? EntityId::null : line.example;
            }
            else
            {
                for (const auto id : line.vehicles)
                {
                    all ? static_cast<void>(_selected.erase(id)) : static_cast<void>(_selected.insert(id));
                }
            }
            self.invalidate();
            return;
        }
        const auto id = _rows[row];
        // Ctrl+click: this vehicle's route is the template for "copy to selected".
        if (Input::hasKeyModifier(Input::KeyModifier::control))
        {
            _template = (_template == id) ? EntityId::null : id;
        }
        else if (_selected.count(id) != 0)
        {
            _selected.erase(id);
        }
        else
        {
            _selected.insert(id);
        }
        self.invalidate();
    }

    // One replicated command per vehicle. source null = clear the route.
    static void setRoute(EntityId head, EntityId source)
    {
        GameCommands::VehicleOrdersCopyArgs args{};
        args.head = head;
        args.source = source;
        GameCommands::setErrorTitle(StringIds::cannot_carry_out_action);
        GameCommands::doCommand(args, GameCommands::Flags::apply);
    }

    static void clearRoutes(const std::vector<EntityId>& ids)
    {
        if (ids.empty())
        {
            return;
        }
        FormatArguments args{};
        args.push<int32_t>(static_cast<int32_t>(ids.size()));
        if (!PromptOkCancel::open(StringIds::route_confirm_title, StringIds::route_confirm_text, args, StringIds::route_confirm_ok))
        {
            return;
        }
        for (const auto id : ids)
        {
            setRoute(id, EntityId::null);
        }
    }

    static std::vector<EntityId> withRoute(const std::vector<EntityId>& ids)
    {
        std::vector<EntityId> result;
        for (const auto id : ids)
        {
            const auto* head = headOf(id);
            if (head != nullptr && head->sizeOfOrderTable > 1)
            {
                result.push_back(id);
            }
        }
        return result;
    }

    static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        switch (widgetIndex)
        {
            case Widx::close:
                WindowManager::close(&self);
                return;

            case Widx::filter:
                _filter = static_cast<uint8_t>((_filter + 1) % std::size(kFilterNames));
                _selected.clear();
                break;

            case Widx::view:
                _byLine = !_byLine;
                break;

            case Widx::selectAll:
                if (_byLine)
                {
                    // Vehicles without a route are not in this list: nobody sees that they would be selected too.
                    for (const auto& line : _lines)
                    {
                        _selected.insert(line.vehicles.begin(), line.vehicles.end());
                    }
                }
                else
                {
                    _selected.insert(_rows.begin(), _rows.end());
                }
                break;

            case Widx::selectNone:
                _selected.clear();
                break;

            case Widx::deleteSelected:
                clearRoutes(withRoute(std::vector<EntityId>(_selected.begin(), _selected.end())));
                break;

            case Widx::deleteAll:
                clearRoutes(withRoute(_rows));
                break;

            case Widx::copyTemplate:
            {
                const auto* source = headOf(_template);
                if (source == nullptr)
                {
                    break;
                }
                // Only to vehicles of the same kind; the command would refuse the others
                // anyway, one error window each.
                for (const auto target : _selected)
                {
                    const auto* head = headOf(target);
                    if (head == nullptr || target == _template || head->vehicleType != source->vehicleType || head->mode != source->mode)
                    {
                        continue;
                    }
                    setRoute(target, _template);
                }
                break;
            }
        }
        self.invalidate();
    }

    static void onPeriodicUpdate(Window& self)
    {
        self.invalidate();
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .onPeriodicUpdate = onPeriodicUpdate,
        .getScrollSize = getScrollSize,
        .scrollMouseDown = onScrollMouseDown,
        .prepareDraw = prepareDraw,
        .draw = draw,
        .drawScroll = drawScroll,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }

    void showLines(bool byLine)
    {
        _byLine = byLine;
    }
}
