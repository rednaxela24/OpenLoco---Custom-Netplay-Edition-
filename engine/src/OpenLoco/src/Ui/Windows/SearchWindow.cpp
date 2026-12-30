#include "Entities/EntityManager.h"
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
#include "SceneManager.h"
#include "Ui/TextInput.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/Widgets/TextBoxWidget.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Map/TileManager.h"
#include "World/CompanyManager.h"
#include "World/IndustryManager.h"
#include "World/StationManager.h"
#include "World/TownManager.h"
#include <SDL3/SDL_keycode.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

// Multiplayer edition (28.12.2026): type a name, and the map jumps to the town, stop, industry or
// own vehicle of that name. Purely local, nothing goes over the network.
namespace OpenLoco::Ui::Windows::Search
{
    static constexpr Ui::Size kWindowSize = { 320, 230 };
    static constexpr uint8_t kRowHeight = 11;
    static constexpr size_t kMaxResults = 200;

    enum Widx
    {
        frame,
        caption,
        close,
        panel,
        searchBox,
        scrollview,
    };

    static constexpr auto _widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, kWindowSize, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { kWindowSize.width - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::search_title),
        Widgets::ImageButton({ kWindowSize.width - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { kWindowSize.width, kWindowSize.height - 15 }, WindowColour::secondary),
        Widgets::TextBox({ 4, 19 }, { kWindowSize.width - 8, 14 }, WindowColour::secondary),
        Widgets::ScrollView({ 4, 37 }, { kWindowSize.width - 8, kWindowSize.height - 41 }, WindowColour::secondary, Scrollbars::vertical)

    );

    enum class Kind : uint8_t
    {
        town,
        station,
        industry,
        vehicle,
    };
    static constexpr StringId kKindNames[] = { StringIds::search_town, StringIds::search_stop, StringIds::search_industry, StringIds::search_vehicle };

    struct Result
    {
        Kind kind;
        uint16_t id;
        std::string name;
    };
    static std::vector<Result> _results;
    static Ui::TextInput::InputSession _input;

    static const WindowEventList& getEvents();

    // The game's strings are in an extended Latin code page: capital umlauts lie 0x20 below the small.
    static std::string lowered(std::string text)
    {
        for (auto& c : text)
        {
            const auto u = static_cast<uint8_t>(c);
            if ((u >= 'A' && u <= 'Z') || (u >= 0xC0 && u <= 0xDE && u != 0xD7))
            {
                c = static_cast<char>(u + 0x20);
            }
        }
        return text;
    }

    template<typename T>
    static std::string formatted(StringId name, T argument)
    {
        char buffer[256]{};
        FormatArguments args{};
        args.push(argument);
        StringManager::formatString(buffer, sizeof(buffer), name, args);
        return buffer;
    }

    static void search(Window& self)
    {
        _results.clear();
        const auto wanted = lowered(_input.buffer);
        if (!wanted.empty())
        {
            const auto add = [&](Kind kind, auto id, std::string name) {
                if (lowered(name).find(wanted) != std::string::npos)
                {
                    _results.push_back({ kind, static_cast<uint16_t>(enumValue(id)), std::move(name) });
                }
            };
            for (const auto& town : TownManager::towns())
            {
                add(Kind::town, town.id(), formatted(town.name, uint16_t{ 0 }));
            }
            for (const auto& station : StationManager::stations())
            {
                if ((station.flags & StationFlags::flag_5) == StationFlags::none)
                {
                    add(Kind::station, station.id(), formatted(station.name, station.town));
                }
            }
            for (const auto& industry : IndustryManager::industries())
            {
                add(Kind::industry, industry.id(), formatted(industry.name, industry.town));
            }
            for (const auto* head : VehicleManager::VehicleList())
            {
                if (head->owner == CompanyManager::getControllingId())
                {
                    add(Kind::vehicle, head->id, formatted(head->name, head->ordinalNumber));
                }
            }
            // Names that begin with it first.
            const auto key = [&](const Result& r) { return std::tuple(!lowered(r.name).starts_with(wanted), r.kind); };
            std::stable_sort(_results.begin(), _results.end(), [&](const Result& a, const Result& b) { return std::tuple(key(a), std::string_view(a.name)) < std::tuple(key(b), std::string_view(b.name)); });
            if (_results.size() > kMaxResults)
            {
                _results.resize(kMaxResults);
            }
        }
        self.rowCount = static_cast<uint16_t>(_results.size());
        self.rowHover = -1;
        self.initScrollWidgets();
        self.invalidate();
    }

    static void jumpTo(const Result& result)
    {
        auto* main = WindowManager::getMainWindow();
        if (main == nullptr)
        {
            return;
        }
        // It may have gone while the list stood there.
        World::Pos3 to{};
        switch (result.kind)
        {
            case Kind::town:
            {
                const auto* town = TownManager::get(TownId(result.id));
                if (town == nullptr || town->empty())
                {
                    return;
                }
                to = { town->x, town->y, World::TileManager::getHeight({ town->x, town->y }).landHeight };
                break;
            }
            case Kind::station:
            {
                const auto* station = StationManager::get(StationId(result.id));
                if (station == nullptr || station->empty())
                {
                    return;
                }
                to = { station->x, station->y, station->z };
                break;
            }
            case Kind::industry:
            {
                const auto* industry = IndustryManager::get(IndustryId(result.id));
                if (industry == nullptr || industry->empty())
                {
                    return;
                }
                to = { industry->x, industry->y, World::TileManager::getHeight({ industry->x, industry->y }).landHeight };
                break;
            }
            case Kind::vehicle:
            {
                const auto* head = EntityManager::get<Vehicles::VehicleHead>(EntityId(result.id));
                if (head == nullptr)
                {
                    return;
                }
                const Vehicles::Vehicle train(*head);
                to = train.veh2->position;
                Vehicle::Main::open(head);
                if (!World::validCoords(to))
                {
                    return; // stands in the depot list, not on the map
                }
                break;
            }
        }
        // Or the view would go back to the vehicle it was following.
        Main::viewportFocusOnEntity(*main, EntityId::null);
        main->viewportCentreOnTile(to);
    }

    Window* open()
    {
        if (SceneManager::isTitleMode())
        {
            return nullptr;
        }
        auto* window = WindowManager::bringToFront(WindowType::search);
        if (window == nullptr)
        {
            // At the left edge: the place it jumps to is in the middle of the screen.
            window = WindowManager::createWindow(WindowType::search, Ui::Point(4, 32), kWindowSize, WindowFlags::none, getEvents());
            window->setWidgets(_widgets);
            window->rowHover = -1;
            const auto* interface = ObjectManager::get<InterfaceSkinObject>();
            window->setColour(WindowColour::primary, interface->windowTitlebarColour);
            window->setColour(WindowColour::secondary, interface->windowOptionsColour);
            _input = Ui::TextInput::InputSession("", 40);
            _input.calculateTextOffset(_widgets[Widx::searchBox].width());
        }
        Input::setFocus(window->type, window->number, Widx::searchBox);
        search(*window);
        return window;
    }

    Window* openWith(const std::string& text, bool jump)
    {
        auto* window = open();
        if (window != nullptr)
        {
            _input = Ui::TextInput::InputSession(text, 40);
            search(*window);
            if (jump && !_results.empty())
            {
                jumpTo(Result(_results.front()));
            }
        }
        return window;
    }

    static void copyToBuffer(const std::string& text)
    {
        char* buffer = const_cast<char*>(StringManager::getString(StringIds::buffer_2039));
        const auto length = std::min<size_t>(text.size(), 255);
        std::memcpy(buffer, text.data(), length);
        buffer[length] = '\0';
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);

        const auto& widget = _widgets[Widx::searchBox];
        auto clipped = Gfx::clipRenderTarget(drawingCtx.currentRenderTarget(), Ui::Rect(self.x + widget.left, self.y + widget.top + 1, widget.width() - 2, widget.height() - 2));
        if (!clipped)
        {
            return;
        }
        drawingCtx.pushRenderTarget(*clipped);
        auto tr = Gfx::TextRenderer(drawingCtx);
        FormatArguments args{};
        args.push(StringIds::buffer_2039);
        copyToBuffer(_input.buffer);
        tr.drawStringLeft(Point(_input.xOffset, 1), Colour::black, StringIds::black_stringid, args);
        if (Input::isFocused(self.type, self.number, Widx::searchBox) && (_input.cursorFrame % 32) < 16)
        {
            copyToBuffer(_input.buffer.substr(0, _input.cursorPosition));
            const auto at = tr.drawStringLeft(Point(_input.xOffset, 1), Colour::black, StringIds::black_stringid, args);
            drawingCtx.fillRect(at.x, at.y, at.x, at.y + 9, Colours::getShade(self.getColour(WindowColour::secondary).c(), 9), Gfx::RectFlags::none);
        }
        drawingCtx.popRenderTarget();
    }

    static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);
        drawingCtx.clearSingle(Colours::getShade(self.getColour(WindowColour::secondary).c(), 4));
        const int16_t width = self.widgets[Widx::scrollview].width() - 14;
        if (_results.empty())
        {
            tr.drawStringLeftClipped(Point(2, 1), width, Colour::black, _input.buffer.empty() ? StringIds::search_hint : StringIds::search_nothing);
            return;
        }
        for (size_t row = 0; row < _results.size(); row++)
        {
            const int16_t y = static_cast<int16_t>(row * kRowHeight);
            if (static_cast<int16_t>(row) == self.rowHover)
            {
                drawingCtx.drawRect(0, y, self.width, kRowHeight, enumValue(ExtColour::unk30), Gfx::RectFlags::transparent);
            }
            tr.drawStringLeftClipped(Point(2, y), 66, Colour::black, kKindNames[enumValue(_results[row].kind)]);
            copyToBuffer(_results[row].name);
            FormatArguments args{};
            args.push(StringIds::buffer_2039);
            tr.drawStringLeftClipped(Point(72, y), width - 72, Colour::black, StringIds::black_stringid, args);
        }
    }

    static void getScrollSize([[maybe_unused]] Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
    {
        scrollHeight = static_cast<int32_t>(_results.size()) * kRowHeight;
    }

    static void onScrollMouseDown([[maybe_unused]] Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        if (const auto row = static_cast<size_t>(y / kRowHeight); row < _results.size())
        {
            jumpTo(_results[row]);
        }
    }

    static void onScrollMouseOver(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        const int16_t row = y / kRowHeight;
        const int16_t hover = row < static_cast<int16_t>(_results.size()) ? row : -1;
        if (hover != self.rowHover)
        {
            self.rowHover = hover;
            self.invalidate();
        }
    }

    static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        if (widgetIndex == Widx::close)
        {
            WindowManager::close(&self);
        }
        else if (widgetIndex == Widx::searchBox)
        {
            Input::setFocus(self.type, self.number, Widx::searchBox);
        }
    }

    static void onUpdate(Window& self)
    {
        if (++_input.cursorFrame % 16 == 0)
        {
            WindowManager::invalidateWidget(self.type, self.number, Widx::searchBox);
        }
    }

    static bool keyUp(Window& self, uint32_t charCode, uint32_t keyCode)
    {
        if (!Input::isFocused(self.type, self.number, Widx::searchBox))
        {
            return false;
        }
        // Return: the first one found.
        if ((keyCode == SDLK_RETURN || keyCode == SDLK_KP_ENTER) && !_results.empty())
        {
            jumpTo(Result(_results.front()));
            return true;
        }
        if (!_input.handleInput(charCode, keyCode))
        {
            return false;
        }
        if (const int width = _widgets[Widx::searchBox].width() - 2; _input.needsReoffsetting(width))
        {
            _input.calculateTextOffset(width);
        }
        _input.cursorFrame = 0;
        search(self);
        return true;
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .onUpdate = onUpdate,
        .getScrollSize = getScrollSize,
        .scrollMouseDown = onScrollMouseDown,
        .scrollMouseOver = onScrollMouseOver,
        .draw = draw,
        .drawScroll = drawScroll,
        .keyUp = keyUp,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
