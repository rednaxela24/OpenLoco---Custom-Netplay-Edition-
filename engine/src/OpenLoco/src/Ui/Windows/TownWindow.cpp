#include "Audio/Audio.h"
#include "Config.h"
#include "Date.h"
#include "Entities/EntityManager.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/Road/RemoveRoadStation.h"
#include "GameCommands/Town/RemoveTown.h"
#include "GameCommands/Town/RenameTown.h"
#include "Graphics/Colour.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Map/RoadElement.h"
#include "Map/StationElement.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectManager.h"
#include "SceneManager.h"
#include "Ui/ToolManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ButtonWidget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/LabelWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/Widgets/TabWidget.h"
#include "Ui/Widgets/TableHeaderWidget.h"
#include "Ui/Widgets/ViewportWidget.h"
#include "Ui/WindowManager.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "ViewportManager.h"
#include "World/CompanyManager.h"
#include "World/StationManager.h"
#include "World/TownManager.h"
#include <OpenLoco/Engine/World.hpp>
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace OpenLoco::GameCommands;

namespace OpenLoco::Ui::Windows::Town
{
    static constexpr Ui::Size kWindowSize = { 223, 161 };

    namespace Common
    {
        enum widx
        {
            frame,
            caption,
            close_button,
            panel,
            tab_town,
            tab_population,
            tab_company_ratings,
            tab_stations,
        };
        static_assert(tab_stations - tab_town == kStationsTab);

        static constexpr auto makeCommonWidgets(int32_t frameWidth, int32_t frameHeight, StringId windowCaptionId)
        {
            return makeWidgets(
                Widgets::Frame({ 0, 0 }, { frameWidth, frameHeight }, WindowColour::primary),
                Widgets::Caption({ 1, 1 }, { frameWidth - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, windowCaptionId),
                Widgets::ImageButton({ frameWidth - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
                Widgets::Panel({ 0, 41 }, { frameWidth, 120 }, WindowColour::secondary),
                Widgets::Tab({ 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_town),
                Widgets::Tab({ 34, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_population_graph),
                Widgets::Tab({ 65, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_town_ratings_each_company),
                Widgets::Tab({ 96, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_town_stops));
        }

        // Defined at the bottom of this file.
        static void prepareDraw(Window& self);
        static void textInput(Window& self, WidgetIndex_t callingWidget, [[maybe_unused]] const WidgetId id, const char* input);
        static void update(Window& self);
        static void renameTownPrompt(Window& self, WidgetIndex_t widgetIndex);
        static void switchTab(Window& self, WidgetIndex_t widgetIndex);
        static void drawTabs(Window& self, Gfx::DrawingContext& drawingCtx);
    }

    namespace Town
    {
        enum widx
        {
            viewport = 8,
            status_bar,
            centre_on_viewport,
            expand_town,
            demolish_town,
        };

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(223, 161, StringIds::title_town),
            Widgets::Viewport({ 3, 44 }, { 195, 104 }, WindowColour::secondary, Widget::kContentUnk),
            Widgets::Label({ 3, 139 }, { 195, 21 }, WindowColour::secondary, ContentAlign::center),
            Widgets::ImageButton({ 0, 0 }, { 24, 24 }, WindowColour::secondary, ImageIds::centre_viewport, StringIds::move_main_view_to_show_this),
            Widgets::ImageButton({ 198, 44 }, { 24, 24 }, WindowColour::secondary, ImageIds::town_expand, StringIds::expand_this_town),
            Widgets::ImageButton({ 198, 68 }, { 24, 24 }, WindowColour::secondary, ImageIds::rubbish_bin, StringIds::demolish_this_town)

        );

        // 0x00498EAF
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.widgets[widx::viewport].right = self.width - 26;
            self.widgets[widx::viewport].bottom = self.height - 14;

            self.widgets[widx::status_bar].top = self.height - 12;
            self.widgets[widx::status_bar].bottom = self.height - 3;
            self.widgets[widx::status_bar].right = self.width - 14;

            self.widgets[widx::expand_town].right = self.width - 2;
            self.widgets[widx::expand_town].left = self.width - 25;

            self.widgets[widx::demolish_town].right = self.width - 2;
            self.widgets[widx::demolish_town].left = self.width - 25;

            if (SceneManager::isEditorMode() || SceneManager::isSandboxMode())
            {
                self.widgets[widx::expand_town].hidden = false;
                self.widgets[widx::demolish_town].hidden = false;
            }
            else
            {
                self.widgets[widx::expand_town].hidden = true;
                self.widgets[widx::demolish_town].hidden = true;
                self.widgets[widx::viewport].right += 22;
            }

            self.widgets[widx::centre_on_viewport].right = self.widgets[widx::viewport].right - 1;
            self.widgets[widx::centre_on_viewport].bottom = self.widgets[widx::viewport].bottom - 1;
            self.widgets[widx::centre_on_viewport].left = self.widgets[widx::viewport].right - 24;
            self.widgets[widx::centre_on_viewport].top = self.widgets[widx::viewport].bottom - 24;

            Widget::leftAlignTabs(self, Common::widx::tab_town, Common::widx::tab_stations);
        }

        // 0x00498FFE
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto town = TownManager::get(TownId(self.number));

            FormatArguments args{};
            args.push(town->getTownSizeString());
            args.push(town->population);

            const auto& widget = self.widgets[widx::status_bar];
            const auto width = widget.width() - 1;
            auto point = Point(self.x + widget.left - 1, self.y + widget.top - 1);
            tr.drawStringLeftClipped(point, width, Colour::black, StringIds::status_town_population, args);
        }

        // 0x00499079
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            switch (widgetIndex)
            {
                case Common::widx::caption:
                    Common::renameTownPrompt(self, widgetIndex);
                    break;

                case Common::widx::close_button:
                    WindowManager::close(&self);
                    break;

                case Common::widx::tab_town:
                case Common::widx::tab_population:
                case Common::widx::tab_company_ratings:
                case Common::widx::tab_stations:
                    Common::switchTab(self, widgetIndex);
                    break;

                // 0x0049932D
                case widx::centre_on_viewport:
                    self.viewportCentreMain();
                    break;

                // 0x004990B9
                case widx::expand_town:
                {
                    auto town = TownManager::get(TownId(self.number));

                    const uint32_t ebx = (town->numBuildings >> 3) + 5;
                    const int16_t currentYear = getCurrentYear();
                    int16_t tempYear = currentYear - 51;
                    setCurrentYear(tempYear);

                    for (uint8_t i = 8; i > 0; i--)
                    {
                        for (uint32_t j = ebx; j > 0; j--)
                        {
                            town->grow(TownGrowFlags::all);
                            town->recalculateSize();
                        }

                        tempYear += 7;
                        setCurrentYear(tempYear);
                    }

                    setCurrentYear(currentYear);

                    // Set new history entry.
                    uint8_t historyEntry = std::min<uint8_t>(town->population / 50, 255);
                    town->history[town->historySize - 1] = historyEntry;

                    // Play construction sound at the town centre.
                    int16_t tileZ = World::TileManager::getHeight({ town->x, town->y }).landHeight;
                    Audio::playSound(Audio::SoundId::construct, Audio::ChannelId::effects, World::Pos3(town->x + 16, town->y + 16, tileZ));
                    break;
                }

                // 0x0049916A
                case widx::demolish_town:
                {
                    GameCommands::setErrorTitle(StringIds::cant_remove_town);

                    GameCommands::TownRemovalArgs args{};
                    args.townId = static_cast<TownId>(self.number);

                    if (GameCommands::doCommand(args, GameCommands::Flags::apply) != GameCommands::kFailure)
                    {
                        Audio::playSound(Audio::SoundId::demolish, Audio::ChannelId::effects, GameCommands::getPosition());
                    }

                    break;
                }
            }
        }

        static void initViewport(Window& self);

        // 0x004993A5
        static void onResize(Window& self)
        {
            // Call to sub_498E9B has been deliberately omitted.

            self.setSize({ 192, 161 }, { 600, 440 });

            if (self.viewports[0] != nullptr)
            {
                uint16_t newWidth = self.width - 30;
                if (!SceneManager::isEditorMode() && !SceneManager::isSandboxMode())
                {
                    newWidth += 22;
                }

                uint16_t newHeight = self.height - 59;

                auto& viewport = self.viewports[0];
                if (newWidth != viewport->width || newHeight != viewport->height)
                {
                    viewport->width = newWidth;
                    viewport->height = newHeight;
                    viewport->viewWidth = newWidth << viewport->zoom;
                    viewport->viewHeight = newHeight << viewport->zoom;
                    self.savedView.clear();
                }
            }

            initViewport(self);
        }

        // 0x00499A87
        static void initViewport(Window& self)
        {
            if (self.currentTab != 0)
            {
                return;
            }

            self.callPrepareDraw();

            // Figure out the town's position on the map.
            auto town = TownManager::get(TownId(self.number));
            int16_t tileZ = World::TileManager::getHeight({ town->x, town->y }).landHeight;

            // Compute views.
            SavedView view = {
                town->x,
                town->y,
                ZoomLevel::quarter,
                static_cast<int8_t>(self.viewports[0]->getRotation()),
                tileZ,
            };

            ViewportFlags flags = ViewportFlags::none;
            if (self.viewports[0] != nullptr)
            {
                if (self.savedView == view)
                {
                    return;
                }

                flags = self.viewports[0]->flags;
                self.viewportRemove(0);
            }
            else
            {
                if (Config::get().gridlinesOnLandscape)
                {
                    flags |= ViewportFlags::gridlines_on_landscape;
                }
            }

            self.savedView = view;

            // 0x00499B39 start
            if (self.viewports[0] == nullptr)
            {
                auto widget = &self.widgets[widx::viewport];
                auto tile = World::Pos3({ town->x, town->y, tileZ });
                auto origin = Ui::Point(widget->left + self.x + 1, widget->top + self.y + 1);
                auto size = Ui::Size(widget->width() - 2, widget->height() - 2);
                ViewportManager::create(&self, 0, origin, size, self.savedView.zoomLevel, tile);
                self.invalidate();
                self.flags |= WindowFlags::viewportNoScrolling;
            }
            // 0x00499B39 end

            if (self.viewports[0] != nullptr)
            {
                self.viewports[0]->flags = flags;
                self.invalidate();
            }
        }

        static constexpr WindowEventList kEvents = {
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onUpdate = Common::update,
            .textInput = Common::textInput,
            .viewportRotate = initViewport,
            .prepareDraw = prepareDraw,
            .draw = draw,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    // 0x00499B7E
    Window* open(uint16_t townId)
    {
        auto window = WindowManager::bringToFront(WindowType::town, townId);
        if (window != nullptr)
        {
            if (ToolManager::isToolActive(window->type, window->number))
            {
                ToolManager::toolCancel();
            }

            window = WindowManager::bringToFront(WindowType::town, townId);
        }

        if (window == nullptr)
        {
            // 0x00499C0D start
            const WindowFlags newFlags = WindowFlags::viewportNoShiftPixels | WindowFlags::resizable;
            window = WindowManager::createWindow(WindowType::town, kWindowSize, newFlags, Town::getEvents());
            window->number = townId;
            window->minWidth = 192;
            window->minHeight = 161;
            window->maxWidth = 600;
            window->maxHeight = 440;

            auto skin = ObjectManager::get<InterfaceSkinObject>();
            if (skin != nullptr)
            {
                window->setColour(WindowColour::primary, skin->windowTitlebarColour);
                window->setColour(WindowColour::secondary, skin->windowColour);
            }
            // 0x00499C0D end

            window->savedView.clear();
        }

        window->currentTab = 0;
        window->rowHover = -1;
        window->invalidate();

        window->setWidgets(Town::widgets);
        window->holdableWidgets = 0;
        window->eventHandlers = &Town::getEvents();
        window->activatedWidgets = 0;
        window->disabledWidgets = 0;
        window->initScrollWidgets();
        Town::initViewport(*window);

        return window;
    }

    namespace Population
    {
        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(223, 161, StringIds::title_town_population)

        );

        // 0x00499469
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);
        }

        // 0x004994F9
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            const auto& rt = drawingCtx.currentRenderTarget();

            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto clipped = Gfx::clipRenderTarget(rt, Ui::Rect(self.x, self.y + 44, self.width, self.height - 44));
            if (!clipped)
            {
                return;
            }

            drawingCtx.pushRenderTarget(*clipped);

            auto town = TownManager::get(TownId(self.number));

            // Draw Y label and grid lines.
            int32_t yTick = town->historyMinPopulation;
            for (int16_t yPos = self.height - 57; yPos >= 14; yPos -= 20)
            {
                FormatArguments args{};
                args.push(yTick);

                const uint16_t xPos = 39;
                drawingCtx.drawRect(xPos, yPos, 241, 1, Colours::getShade(self.getColour(WindowColour::secondary).c(), 4), Gfx::RectFlags::none);

                auto point = Point(xPos, yPos - 6);
                tr.drawStringRight(point, Colour::black, StringIds::population_graph_people, args);

                yTick += 1000;
            }

            int8_t month = static_cast<int8_t>(getCurrentMonth());
            int16_t year = getCurrentYear();
            int8_t yearSkip = 0;

            for (uint8_t i = town->historySize - 1; i > 0; i--)
            {
                const uint16_t xPos = 41 + i;
                const uint16_t yPos = 2;

                // Draw horizontal year and vertical grid lines.
                if (month == 0)
                {
                    if (yearSkip == 0)
                    {
                        FormatArguments args{};
                        args.push(year);

                        auto point = Point(xPos, yPos);
                        tr.drawStringCentred(point, Colour::black, StringIds::population_graph_year, args);
                    }

                    drawingCtx.drawRect(xPos, 11, 1, self.height - 66, Colours::getShade(self.getColour(WindowColour::secondary).c(), 4), Gfx::RectFlags::none);
                }

                // Draw population graph
                uint16_t yPos1 = -town->history[i] + (self.height - 57);
                uint16_t yPos2 = -town->history[i + 1] + (self.height - 57);

                // Do not draw current segment yet; it may be zeroed.
                if (i < town->historySize - 1)
                {
                    drawingCtx.drawLine(Ui::Point(xPos, yPos1), Ui::Point(xPos + 1, yPos2), Colours::getShade(self.getColour(WindowColour::secondary).c(), 7));
                }

                month--;
                if (month < 0)
                {
                    month = 11;
                    year--;

                    yearSkip++;
                    if (yearSkip >= 3)
                    {
                        yearSkip = 0;
                    }
                }
            }

            drawingCtx.popRenderTarget();
        }

        // 0x004996AC
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            switch (widgetIndex)
            {
                case Common::widx::caption:
                    Common::renameTownPrompt(self, widgetIndex);
                    break;

                case Common::widx::close_button:
                    WindowManager::close(&self);
                    break;

                case Common::widx::tab_town:
                case Common::widx::tab_population:
                case Common::widx::tab_company_ratings:
                case Common::widx::tab_stations:
                    Common::switchTab(self, widgetIndex);
                    break;
            }
        }

        // 0x004996F6
        static void onResize(Window& self)
        {
            // Call to sub_498E9B has been deliberately omitted.

            self.setSize({ 299, 172 }, { 299, 327 });
        }

        static constexpr WindowEventList kEvents = {
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onUpdate = Common::update,
            .textInput = Common::textInput,
            .prepareDraw = prepareDraw,
            .draw = draw,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace CompanyRatings
    {
        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(340, 208, StringIds::title_town_local_authority)

        );

        // 0x00499761
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);
        }

        // 0x004997F1
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto point = Point(self.x + 4, self.y + 46);
            tr.drawStringLeft(point, Colour::black, StringIds::local_authority_ratings_transport_companies);

            point.x += 4;
            point.y += 14;
            auto town = TownManager::get(TownId(self.number));
            for (uint8_t i = 0; i < std::size(town->companyRatings); i++)
            {
                if ((town->companiesWithRating & (1 << i)) == 0)
                {
                    continue;
                }

                int16_t rating = (std::clamp<int16_t>(town->companyRatings[i], -1000, 1000) + 1000) / 20;
                StringId rank{};
                if (rating >= 70)
                {
                    rank = StringIds::town_rating_excellent;
                }
                else if (rating >= 60)
                {
                    rank = StringIds::town_rating_good;
                }
                else if (rating >= 50)
                {
                    rank = StringIds::town_rating_average;
                }
                else if (rating >= 25)
                {
                    rank = StringIds::town_rating_poor;
                }
                else
                {
                    rank = StringIds::town_rating_appalling;
                }

                FormatArguments args{};
                args.push(CompanyManager::get(CompanyId(i))->name);
                args.push<int16_t>(0);
                args.push(rating);
                args.push(rank);

                tr.drawStringLeftClipped(point, self.width - 12, Colour::black, StringIds::town_rating_company_percentage_rank, args);

                point.y += 10;
            }
        }

        // 0x004998E7
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            switch (widgetIndex)
            {
                case Common::widx::caption:
                    Common::renameTownPrompt(self, widgetIndex);
                    break;

                case Common::widx::close_button:
                    WindowManager::close(&self);
                    break;

                case Common::widx::tab_town:
                case Common::widx::tab_population:
                case Common::widx::tab_company_ratings:
                case Common::widx::tab_stations:
                    Common::switchTab(self, widgetIndex);
                    break;
            }
        }

        // 0x00499936
        static void onResize(Window& self)
        {
            // Call to sub_498E9B has been deliberately omitted.

            self.setSize({ 340, 208 }, { 340, 208 });
        }

        static constexpr WindowEventList kEvents = {
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onUpdate = Common::update,
            .textInput = Common::textInput,
            .prepareDraw = prepareDraw,
            .draw = draw,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    // 28.12.2026: all stops of this town. Since the names of plain stops are hidden when zoomed out
    // (World/StationLabels.h), there was no way left to find one in a grown town. A click jumps to
    // the stop, and while this list is open every stop of the town shows its name on the map.
    // Own stops at roads can be marked and pulled down together: one replicated command for each, the
    // same as a right click on the map. Stations at tracks, airports and harbours only one by one there.
    namespace Stations
    {
        static constexpr Ui::Size kSize = { 440, 240 };
        static constexpr Ui::Size kMinSize = { 390, 140 };
        static constexpr Ui::Size kMaxSize = { 640, 800 };
        static constexpr uint8_t kRowHeight = 10;

        enum widx
        {
            sort_name = 8,
            sort_company,
            sort_waiting,
            scrollview,
            status_bar,
            build_or_remove,
            remove_marked,
        };

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(440, 240, StringIds::title_town_stops),
            Widgets::TableHeader({ 4, 43 }, { 180, 12 }, WindowColour::secondary, Widget::kContentNull, StringIds::tooltip_sort_by_name),
            Widgets::TableHeader({ 184, 43 }, { 110, 12 }, WindowColour::secondary, Widget::kContentNull, StringIds::tooltip_sort_company_name),
            Widgets::TableHeader({ 294, 43 }, { 140, 12 }, WindowColour::secondary, Widget::kContentNull, StringIds::tooltip_sort_by_station_status),
            Widgets::ScrollView({ 3, 56 }, { 434, 160 }, WindowColour::secondary, Scrollbars::vertical, StringIds::tooltip_town_stops_list),
            Widgets::Label({ 4, 224 }, { 280, 10 }, WindowColour::secondary, ContentAlign::left, StringIds::black_stringid),
            Widgets::Button({ 300, 222 }, { 120, 14 }, WindowColour::secondary, StringIds::town_stops_build, StringIds::tooltip_town_stops_build),
            Widgets::Button({ 176, 222 }, { 120, 14 }, WindowColour::secondary, StringIds::town_stops_remove, StringIds::tooltip_town_stops_remove)

        );

        // The ticked stops, for each town window on its own.
        static std::map<WindowNumber_t, std::set<StationId>> _marked;
        static constexpr int16_t kCheckBoxWidth = 12;

        enum SortMode : uint16_t
        {
            byName,
            byCompany,
            byWaiting,
        };

        static uint32_t unitsWaiting(const OpenLoco::Station& station)
        {
            uint32_t units = 0;
            for (const auto& stats : station.cargoStats)
            {
                units += stats.quantity;
            }
            return units;
        }

        static std::string nameOf(const OpenLoco::Station& station)
        {
            char buffer[256]{};
            auto argsBuf = FormatArgumentsBuffer{};
            auto args = FormatArguments{ argsBuf };
            args.push(station.town);
            StringManager::formatString(buffer, station.name, args);
            return buffer;
        }

        static const OpenLoco::Station* stationInRow(const Window& self, int32_t row)
        {
            if (row < 0 || row >= self.rowCount)
            {
                return nullptr;
            }
            // It may have been pulled down since the list was made.
            const auto* station = StationManager::get(StationId(self.rowInfo[row]));
            return station == nullptr || station->empty() || station->town != TownId(self.number) ? nullptr : station;
        }

        static bool canBeMarked(const OpenLoco::Station& station)
        {
            return station.owner == CompanyManager::getControllingId() && (station.flags & StationFlags::transportModeRoad) != StationFlags::none;
        }

        // Everything of a stop that stands on a road, as a right click on it would find it.
        static std::vector<RoadStationRemovalArgs> partsOf(const OpenLoco::Station& station)
        {
            std::vector<RoadStationRemovalArgs> parts;
            for (uint16_t i = 0; i < station.stationTileSize; i++)
            {
                const World::Pos2 pos = station.stationTiles[i];
                const auto baseZ = World::heightFloor(station.stationTiles[i].z);
                const World::TileElement* before = nullptr;
                for (const auto& el : World::TileManager::get(pos))
                {
                    const auto* stop = el.as<World::StationElement>();
                    const auto* road = before != nullptr ? before->as<World::RoadElement>() : nullptr;
                    before = &el;
                    if (stop == nullptr || road == nullptr || stop->isGhost() || stop->stationId() != station.id() || stop->baseHeight() != baseZ)
                    {
                        continue;
                    }
                    RoadStationRemovalArgs args;
                    args.pos = World::Pos3(pos, road->baseHeight());
                    args.rotation = road->rotation();
                    args.roadId = road->roadId();
                    args.index = road->sequenceIndex();
                    args.roadObjectId = road->roadObjectId();
                    parts.push_back(args);
                }
            }
            return parts;
        }

        static std::vector<RoadStationRemovalArgs> partsOf(const std::set<StationId>& stops)
        {
            std::vector<RoadStationRemovalArgs> parts;
            for (const auto id : stops)
            {
                if (const auto* station = StationManager::get(id); station != nullptr && !station->empty() && canBeMarked(*station))
                {
                    const auto more = partsOf(*station);
                    parts.insert(parts.end(), more.begin(), more.end());
                }
            }
            return parts;
        }

        static void askAndRemoveMarked(const WindowNumber_t town)
        {
            const auto& marked = _marked[town];
            currency32_t cost = 0;
            for (const auto& args : partsOf(marked))
            {
                if (const auto price = doCommand(args, 0); price != kFailure)
                {
                    cost += static_cast<currency32_t>(price);
                }
            }
            int32_t vehicles = 0;
            for (const auto* head : VehicleManager::VehicleList())
            {
                if (head->sizeOfOrderTable <= 1)
                {
                    continue;
                }
                for (auto& order : Vehicles::OrderRingView(head->orderTableOffset))
                {
                    const auto* stop = order.as<Vehicles::OrderStopAt>();
                    if (stop != nullptr && marked.count(stop->getStation()) != 0)
                    {
                        vehicles++;
                        break;
                    }
                }
            }
            FormatArguments args{};
            args.push<int32_t>(static_cast<int32_t>(marked.size()));
            args.push(cost < 0 ? StringIds::town_stops_remove_refund : StringIds::town_stops_remove_cost); // part of the price comes back
            args.push<currency32_t>(std::abs(cost));
            args.push<int32_t>(vehicles);
            // Looked up again after the question, so that nothing depends on what stood there before it.
            if (!marked.empty() && PromptOkCancel::open(StringIds::town_stops_remove_title, StringIds::town_stops_remove_text, args, StringIds::town_stops_remove_ok))
            {
                removeStops(std::set(marked)); // a copy: the list forgets what is gone
            }
        }

        static void populate(Window& self)
        {
            std::erase_if(_marked[self.number], [&](StationId id) {
                const auto* station = StationManager::get(id);
                return station == nullptr || station->empty() || station->town != TownId(self.number) || !canBeMarked(*station);
            });
            struct Row
            {
                std::string name;
                const OpenLoco::Station* station;
            };
            std::vector<Row> rows;
            for (const auto& station : StationManager::stations())
            {
                // A stop that was pulled down keeps its name for a while but has no kind any more; the
                // list of all stations leaves those out as well.
                if (station.town == TownId(self.number) && (station.flags & StationFlags::flag_5) == StationFlags::none && (station.flags & StationFlags::allModes) != StationFlags::none)
                {
                    rows.push_back({ nameOf(station), &station });
                }
            }
            const auto own = CompanyManager::getControllingId();
            std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
                if (self.sortMode == SortMode::byCompany && a.station->owner != b.station->owner)
                {
                    return std::tuple(a.station->owner != own, enumValue(a.station->owner)) < std::tuple(b.station->owner != own, enumValue(b.station->owner));
                }
                if (self.sortMode == SortMode::byWaiting)
                {
                    if (const auto ua = unitsWaiting(*a.station), ub = unitsWaiting(*b.station); ua != ub)
                    {
                        return ua > ub;
                    }
                }
                return std::tuple(a.name, enumValue(a.station->id())) < std::tuple(b.name, enumValue(b.station->id()));
            });
            self.rowCount = static_cast<uint16_t>(std::min(rows.size(), std::size(self.rowInfo)));
            for (uint16_t i = 0; i < self.rowCount; i++)
            {
                self.rowInfo[i] = enumValue(rows[i].station->id());
            }
        }

        // The kind of stop the construction window starts with. Whatever it is, with that window
        // open a right click removes any kind of stop.
        static std::optional<size_t> kindToBuild()
        {
            for (const size_t kind : { 2, 3, 1, 0 })
            {
                if (StationPicker::isAvailable(kind))
                {
                    return kind;
                }
            }
            return std::nullopt;
        }

        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            const auto place = [&self](widx index, int32_t left, int32_t right) {
                self.widgets[index].left = left;
                self.widgets[index].right = right;
            };
            const int32_t names = 4 + (self.width - 8) * 42 / 100;
            const int32_t companies = names + (self.width - 8) * 27 / 100;
            place(widx::sort_name, 4, names - 1);
            place(widx::sort_company, names, companies - 1);
            place(widx::sort_waiting, companies, self.width - 5);
            self.widgets[widx::sort_name].text = self.sortMode == SortMode::byName ? StringIds::table_header_name_desc : StringIds::table_header_name;
            self.widgets[widx::sort_company].text = self.sortMode == SortMode::byCompany ? StringIds::table_header_company_name_desc : StringIds::table_header_company_name;
            self.widgets[widx::sort_waiting].text = self.sortMode == SortMode::byWaiting ? StringIds::table_header_status_desc : StringIds::table_header_status;

            place(widx::scrollview, 3, self.width - 4);
            self.widgets[widx::scrollview].bottom = self.height - 20;

            place(widx::build_or_remove, self.width - 138, self.width - 19);
            self.widgets[widx::build_or_remove].top = self.height - 17;
            self.widgets[widx::build_or_remove].bottom = self.height - 4;
            if (kindToBuild())
            {
                self.disabledWidgets &= ~(1ULL << widx::build_or_remove);
            }
            else
            {
                self.disabledWidgets |= 1ULL << widx::build_or_remove;
            }

            // Only there when it has something to do.
            auto& removal = self.widgets[widx::remove_marked];
            const auto& marked = _marked[self.number];
            removal.hidden = marked.empty();
            place(widx::remove_marked, self.width - 262, self.width - 142);
            removal.top = self.height - 17;
            removal.bottom = self.height - 4;

            auto& status = self.widgets[widx::status_bar];
            place(widx::status_bar, 4, self.width - (marked.empty() ? 142 : 266));
            status.top = self.height - 15;
            status.bottom = self.height - 6;
            auto args = FormatArguments{ status.textArgs };
            args.push(marked.empty() ? StringIds::status_town_stops : StringIds::status_town_stops_marked);
            args.push<uint16_t>(marked.empty() ? self.rowCount : static_cast<uint16_t>(marked.size()));
        }

        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);
        }

        static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
        {
            const auto& rt = drawingCtx.currentRenderTarget();
            auto tr = Gfx::TextRenderer(drawingCtx);
            drawingCtx.clearSingle(Colours::getShade(self.getColour(WindowColour::secondary).c(), 4));

            const auto column = [&](widx index) { return static_cast<int16_t>(self.widgets[index].left - 4); };
            const auto widthOf = [&](widx index) { return static_cast<uint16_t>(self.widgets[index].width() - 4); };
            for (int32_t row = 0; row < self.rowCount; row++)
            {
                const int16_t y = row * kRowHeight;
                const auto* station = stationInRow(self, row);
                if (y + kRowHeight < rt.y || y > rt.y + rt.height || station == nullptr)
                {
                    continue;
                }
                StringId textColour = StringIds::black_stringid;
                if (self.rowInfo[row] == self.rowHover)
                {
                    drawingCtx.drawRect(0, y, self.width, kRowHeight, enumValue(ExtColour::unk30), Gfx::RectFlags::transparent);
                    textColour = StringIds::wcolour2_stringid;
                }
                if (canBeMarked(*station))
                {
                    const auto colour = self.getColour(WindowColour::secondary).c();
                    drawingCtx.fillRect(1, y + 1, 9, y + 9, PaletteIndex::black0, Gfx::RectFlags::none);
                    drawingCtx.fillRect(2, y + 2, 8, y + 8, Colours::getShade(colour, 9), Gfx::RectFlags::none);
                    if (_marked[self.number].count(station->id()) != 0)
                    {
                        drawingCtx.fillRect(3, y + 3, 7, y + 7, Colours::getShade(Colour::darkGreen, 5), Gfx::RectFlags::none);
                    }
                }
                {
                    FormatArguments args{};
                    args.push(StringIds::stringid_stringid);
                    args.push(station->name);
                    args.push<uint16_t>(enumValue(station->town));
                    args.push<uint16_t>(getTransportIconsFromStationFlags(station->flags));
                    tr.drawStringLeftClipped(Point(column(widx::sort_name) + kCheckBoxWidth, y), widthOf(widx::sort_name) - kCheckBoxWidth, Colour::black, textColour, args);
                }
                if (const auto* company = CompanyManager::get(station->owner); company != nullptr)
                {
                    FormatArguments args{};
                    args.push(company->name);
                    tr.drawStringLeftClipped(Point(column(widx::sort_company), y), widthOf(widx::sort_company), Colour::black, textColour, args);
                }
                {
                    char* buffer = const_cast<char*>(StringManager::getString(StringIds::buffer_1250));
                    const_cast<OpenLoco::Station*>(station)->getStatusString(buffer);
                    FormatArguments args{};
                    args.push(StringIds::buffer_1250);
                    tr.drawStringLeftClipped(Point(column(widx::sort_waiting), y), widthOf(widx::sort_waiting), Colour::black, textColour, args);
                }
            }
        }

        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            switch (widgetIndex)
            {
                case Common::widx::caption:
                    Common::renameTownPrompt(self, widgetIndex);
                    break;

                case Common::widx::close_button:
                    WindowManager::close(&self);
                    break;

                case Common::widx::tab_town:
                case Common::widx::tab_population:
                case Common::widx::tab_company_ratings:
                case Common::widx::tab_stations:
                    Common::switchTab(self, widgetIndex);
                    break;

                case widx::sort_name:
                case widx::sort_company:
                case widx::sort_waiting:
                    self.sortMode = widgetIndex - widx::sort_name;
                    populate(self);
                    self.invalidate();
                    break;

                case widx::build_or_remove:
                    if (const auto kind = kindToBuild(); kind)
                    {
                        StationPicker::build(*kind);
                    }
                    break;

                case widx::remove_marked:
                {
                    const auto town = self.number; // the window may be gone after the question
                    askAndRemoveMarked(town);
                    if (auto* window = WindowManager::find(WindowType::town, town); window != nullptr)
                    {
                        window->invalidate();
                    }
                    break;
                }
            }
        }

        static void onResize(Window& self)
        {
            self.setSize(kMinSize, kMaxSize);
        }

        static void onUpdate(Window& self)
        {
            if (self.frameNo % 8 == 0)
            {
                populate(self);
            }
            Common::update(self);
        }

        static void onScrollMouseDown(Window& self, int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
        {
            const auto* station = stationInRow(self, y / kRowHeight);
            auto* main = WindowManager::getMainWindow();
            if (station == nullptr || main == nullptr)
            {
                return;
            }
            if (x < kCheckBoxWidth && canBeMarked(*station))
            {
                if (auto& marked = _marked[self.number]; marked.erase(station->id()) == 0)
                {
                    marked.insert(station->id());
                }
                self.invalidate();
                return;
            }
            // Or the view would go back to the vehicle it was following.
            Main::viewportFocusOnEntity(*main, EntityId::null);
            main->viewportCentreOnTile({ station->x, station->y, station->z });
        }

        static void onScrollMouseOver(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
        {
            self.flags &= ~WindowFlags::notScrollView;
            const auto* station = stationInRow(self, y / kRowHeight);
            const int16_t hover = station != nullptr ? enumValue(station->id()) : -1;
            if (hover != self.rowHover)
            {
                self.rowHover = hover;
                self.invalidate();
            }
        }

        // These two together notice that the mouse has left the list, see StationList.cpp.
        static void event_08(Window& self)
        {
            self.flags |= WindowFlags::notScrollView;
        }

        static void event_09(Window& self)
        {
            if (self.hasFlags(WindowFlags::notScrollView) && self.rowHover != -1)
            {
                self.rowHover = -1;
                self.invalidate();
            }
        }

        static void getScrollSize(Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
        {
            scrollHeight = kRowHeight * self.rowCount;
        }

        static Ui::CursorId cursor(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] int16_t x, int16_t y, Ui::CursorId fallback)
        {
            return widgetIndex == widx::scrollview && stationInRow(self, y / kRowHeight) != nullptr ? CursorId::handPointer : fallback;
        }

        static constexpr WindowEventList kEvents = {
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onUpdate = onUpdate,
            .event_08 = event_08,
            .event_09 = event_09,
            .getScrollSize = getScrollSize,
            .scrollMouseDown = onScrollMouseDown,
            .scrollMouseOver = onScrollMouseOver,
            .textInput = Common::textInput,
            .cursor = cursor,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .drawScroll = drawScroll,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    // Without asking. Every part is a command of its own, in a network game sent to both sides. Stops at
    // the first that fails: no money, or it was declined; the message is on the screen then.
    size_t removeStops(const std::set<StationId>& stops)
    {
        size_t removed = 0;
        for (const auto& part : Stations::partsOf(stops))
        {
            setErrorTitle(StringIds::cant_remove_station);
            if (doCommand(part, Flags::apply) == kFailure)
            {
                break;
            }
            removed++;
        }
        if (removed != 0)
        {
            Audio::playSound(Audio::SoundId::demolish, Audio::ChannelId::effects, getPosition());
        }
        return removed;
    }

    Window* openStations(uint16_t townId)
    {
        auto* window = open(townId);
        if (window != nullptr)
        {
            Common::switchTab(*window, Common::widx::tab_stations);
        }
        return window;
    }

    namespace Common
    {
        struct TabInformation
        {
            std::span<const Widget> widgets;
            const widx widgetIndex;
            const WindowEventList& events;
        };

        // clang-format off
        static TabInformation tabInformationByTabOffset[] = {
            { Town::widgets,           widx::tab_town,            Town::getEvents()           },
            { Population::widgets,     widx::tab_population,      Population::getEvents()     },
            { CompanyRatings::widgets, widx::tab_company_ratings, CompanyRatings::getEvents() },
            { Stations::widgets,       widx::tab_stations,        Stations::getEvents()       }
        };
        // clang-format on

        static void prepareDraw(Window& self)
        {
            // Activate the current tab.
            self.activatedWidgets &= ~((1 << widx::tab_town) | (1 << widx::tab_population) | (1 << widx::tab_company_ratings) | (1 << widx::tab_stations));
            widx widgetIndex = tabInformationByTabOffset[self.currentTab].widgetIndex;
            self.activatedWidgets |= (1ULL << widgetIndex);

            // Put town name in place.
            auto args = FormatArguments(self.widgets[Common::widx::caption].textArgs);
            args.push(TownManager::get(TownId(self.number))->name);

            // Resize common widgets.
            self.widgets[Common::widx::frame].right = self.width - 1;
            self.widgets[Common::widx::frame].bottom = self.height - 1;

            self.widgets[Common::widx::caption].right = self.width - 2;

            self.widgets[Common::widx::close_button].left = self.width - 15;
            self.widgets[Common::widx::close_button].right = self.width - 3;

            self.widgets[Common::widx::panel].right = self.width - 1;
            self.widgets[Common::widx::panel].bottom = self.height - 1;
        }

        // 0x00499287
        static void textInput(Window& self, WidgetIndex_t callingWidget, [[maybe_unused]] const WidgetId id, const char* input)
        {
            if (callingWidget != Common::widx::caption)
            {
                return;
            }

            if (strlen(input) == 0)
            {
                return;
            }

            GameCommands::setErrorTitle(StringIds::error_cant_rename_town);

            GameCommands::RenameTownArgs args{};

            args.townId = TownId(self.number);
            args.nameBufferIndex = 1;
            std::memcpy(args.buffer, input, 36);

            GameCommands::doCommand(args, GameCommands::Flags::apply);

            args.nameBufferIndex = 2;

            GameCommands::doCommand(args, GameCommands::Flags::apply);

            args.nameBufferIndex = 0;

            GameCommands::doCommand(args, GameCommands::Flags::apply);
        }

        static void update(Window& self)
        {
            self.frameNo++;
            self.callPrepareDraw();
            WindowManager::invalidate(WindowType::town, self.number);
        }

        static void renameTownPrompt(Window& self, WidgetIndex_t widgetIndex)
        {
            auto town = TownManager::get(TownId(self.number));

            FormatArguments args{};
            args.skip(8);
            args.push(town->name);
            args.push(town->name);

            TextInput::openTextInput(&self, StringIds::title_town_name, StringIds::prompt_type_new_town_name, town->name, widgetIndex, args);
        }

        // 0x004991BC
        static void switchTab(Window& self, WidgetIndex_t widgetIndex)
        {
            if (ToolManager::isToolActive(self.type, self.number))
            {
                ToolManager::toolCancel();
            }

            TextInput::sub_4CE6C9(self.type, self.number);

            self.currentTab = widgetIndex - widx::tab_town;
            self.frameNo = 0;
            self.flags &= ~(WindowFlags::maximised);
            self.var_85C = -1;

            self.viewportRemove(0);

            auto tabInfo = tabInformationByTabOffset[widgetIndex - widx::tab_town];

            self.holdableWidgets = 0;
            self.eventHandlers = &tabInfo.events;
            self.activatedWidgets = 0;
            self.setWidgets(tabInfo.widgets);
            self.disabledWidgets = 0;
            self.rowCount = 0;
            self.rowHover = -1;
            if (widgetIndex == widx::tab_stations)
            {
                self.sortMode = 0;
                Stations::_marked.erase(self.number); // nothing ticked from another time or another game
                Stations::populate(self);
            }

            self.invalidate();

            self.setSize(widgetIndex == widx::tab_stations ? Stations::kSize : kWindowSize);
            self.callOnResize();
            self.callPrepareDraw();
            self.initScrollWidgets();
            self.invalidate();
            self.moveInsideScreenEdges();
        }

        // 0x004999E1
        void drawTabs(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto skin = ObjectManager::get<InterfaceSkinObject>();

            // Town tab
            {
                const uint32_t imageId = skin->img + InterfaceSkin::ImageIds::toolbar_menu_towns;
                Widget::drawTab(self, drawingCtx, imageId, widx::tab_town);
            }

            // Population tab
            {
                static constexpr uint32_t populationTabImageIds[] = {
                    InterfaceSkin::ImageIds::tab_population_frame0,
                    InterfaceSkin::ImageIds::tab_population_frame1,
                    InterfaceSkin::ImageIds::tab_population_frame2,
                    InterfaceSkin::ImageIds::tab_population_frame3,
                    InterfaceSkin::ImageIds::tab_population_frame4,
                    InterfaceSkin::ImageIds::tab_population_frame5,
                    InterfaceSkin::ImageIds::tab_population_frame6,
                    InterfaceSkin::ImageIds::tab_population_frame7,
                };

                uint32_t imageId = Gfx::recolour(skin->img, self.getColour(WindowColour::secondary).c());
                if (self.currentTab == widx::tab_population - widx::tab_town)
                {
                    imageId += populationTabImageIds[(self.frameNo / 4) % std::size(populationTabImageIds)];
                }
                else
                {
                    imageId += populationTabImageIds[0];
                }

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_population);
            }

            // Company ratings tab
            {
                static constexpr uint32_t ratingsTabImageIds[] = {
                    InterfaceSkin::ImageIds::tab_ratings_frame0,
                    InterfaceSkin::ImageIds::tab_ratings_frame1,
                    InterfaceSkin::ImageIds::tab_ratings_frame2,
                    InterfaceSkin::ImageIds::tab_ratings_frame3,
                    InterfaceSkin::ImageIds::tab_ratings_frame4,
                    InterfaceSkin::ImageIds::tab_ratings_frame5,
                    InterfaceSkin::ImageIds::tab_ratings_frame6,
                    InterfaceSkin::ImageIds::tab_ratings_frame7,
                    InterfaceSkin::ImageIds::tab_ratings_frame8,
                    InterfaceSkin::ImageIds::tab_ratings_frame9,
                    InterfaceSkin::ImageIds::tab_ratings_frame10,
                    InterfaceSkin::ImageIds::tab_ratings_frame11,
                    InterfaceSkin::ImageIds::tab_ratings_frame12,
                    InterfaceSkin::ImageIds::tab_ratings_frame13,
                    InterfaceSkin::ImageIds::tab_ratings_frame14,
                    InterfaceSkin::ImageIds::tab_ratings_frame15,
                };

                uint32_t imageId = skin->img;
                if (self.currentTab == widx::tab_company_ratings - widx::tab_town)
                {
                    imageId += ratingsTabImageIds[(self.frameNo / 4) % std::size(ratingsTabImageIds)];
                }
                else
                {
                    imageId += ratingsTabImageIds[0];
                }

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_company_ratings);
            }

            // Stops tab
            {
                const uint32_t imageId = Gfx::recolour(skin->img + InterfaceSkin::ImageIds::road_stations, CompanyManager::getPlayerCompanyColour());
                Widget::drawTab(self, drawingCtx, imageId, widx::tab_stations);
            }
        }
    }
}
