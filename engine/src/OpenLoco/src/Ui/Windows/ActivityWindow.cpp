// Multiplayer edition: activity ticker and per player balance.
//
// Both players share company 0, so neither the finances window nor the news ever say who
// bought that train. Network::Activity counts per sender on each machine; these two windows
// show it. Nothing here touches game state.

#include "Graphics/Colour.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Network/Activity.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/WindowManager.h"
#include "Graphics/ImageIds.h"
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace OpenLoco::Ui::Windows
{
    static void copyToBuffer(const std::string& text)
    {
        auto* buffer = const_cast<char*>(StringManager::getString(StringIds::buffer_2039));
        const auto len = std::min<size_t>(text.size(), 500);
        std::memcpy(buffer, text.data(), len);
        buffer[len] = '\0';
    }
}

namespace OpenLoco::Ui::Windows::ActivityTicker
{
    // How long a line about the other player stays in the ticker.
    static constexpr uint32_t kShowMs = 12000;
    static constexpr size_t kMaxLines = 4;
    static constexpr int16_t kWidth = 320;
    static constexpr int16_t kLineHeight = 11;

    static constexpr auto _widgets = makeWidgets(
        Widgets::Panel({ 0, 0 }, { kWidth, 20 }, WindowColour::primary)

    );

    static const WindowEventList& getEvents();

    static std::vector<const Network::Activity::Line*> visibleLines()
    {
        std::vector<const Network::Activity::Line*> lines;
        const auto now = Platform::getTime();
        const auto& recent = Network::Activity::getRecentLines();
        for (auto it = recent.rbegin(); it != recent.rend() && lines.size() < kMaxLines; ++it)
        {
            if (now - it->timeMs > kShowMs)
            {
                break;
            }
            if (!it->own && !it->text.empty())
            {
                lines.push_back(&*it);
            }
        }
        std::reverse(lines.begin(), lines.end());
        return lines;
    }

    void show()
    {
        const auto lines = visibleLines();
        WindowManager::close(WindowType::activityTicker);
        if (lines.empty())
        {
            return;
        }
        const int16_t height = static_cast<int16_t>(lines.size() * kLineHeight + 6);
        // Bottom left, above the status bar: out of the way of the build tools at the top
        // and of the chat and error messages in the middle.
        const Ui::Point pos{ 4, static_cast<int16_t>(Ui::height() - 27 - height - 4) };
        auto* window = WindowManager::createWindow(
            WindowType::activityTicker,
            pos,
            { kWidth, height },
            WindowFlags::stickToFront | WindowFlags::transparent | WindowFlags::ignoreInFindAt,
            getEvents());
        window->setWidgets(_widgets);
        window->widgets[0].bottom = height - 1;
        window->setColour(WindowColour::primary, AdvancedColour(Colour::darkGreen).translucent());
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);
        auto tr = Gfx::TextRenderer(drawingCtx);

        char partner[64]{};
        StringManager::formatString(partner, sizeof(partner), StringIds::chat_window_partner);

        int16_t y = self.y + 3;
        for (const auto* line : visibleLines())
        {
            copyToBuffer(std::string(partner) + ": " + line->text);
            tr.drawStringLeftClipped(Point(self.x + 4, y), kWidth - 8, AdvancedColour(Colour::white), StringIds::buffer_2039);
            y += kLineHeight;
        }
    }

    static void onPeriodicUpdate(Window& self)
    {
        if (visibleLines().empty())
        {
            WindowManager::close(&self);
            return;
        }
        self.invalidate();
    }

    static constexpr WindowEventList kEvents = {
        .onPeriodicUpdate = onPeriodicUpdate,
        .draw = draw,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}

namespace OpenLoco::Ui::Windows::PlayerBalance
{
    static constexpr Ui::Size kWindowSize = { 380, 280 };
    static constexpr uint8_t kRowHeight = 12;
    static constexpr int16_t kTableTop = 20;
    static constexpr int16_t kListTop = kTableTop + 7 * kRowHeight + 22;

    enum Widx
    {
        frame,
        title,
        close,
        panel,
        scrollview,
    };

    static constexpr auto _widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, kWindowSize, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { kWindowSize.width - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::menu_player_balance),
        Widgets::ImageButton({ kWindowSize.width - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { kWindowSize.width, kWindowSize.height - 15 }, WindowColour::secondary),
        Widgets::ScrollView({ 4, kListTop + 12 }, { kWindowSize.width - 8, kWindowSize.height - kListTop - 16 }, WindowColour::secondary, Scrollbars::vertical)

    );

    static const WindowEventList& getEvents();

    Window* open()
    {
        Window* window = WindowManager::bringToFront(WindowType::playerBalance);
        if (window != nullptr)
        {
            return window;
        }
        window = WindowManager::createWindowCentred(WindowType::playerBalance, kWindowSize, WindowFlags::none, getEvents());
        window->setWidgets(_widgets);
        window->initScrollWidgets();

        auto interface = ObjectManager::get<InterfaceSkinObject>();
        window->setColour(WindowColour::primary, interface->windowTitlebarColour);
        window->setColour(WindowColour::secondary, interface->windowOptionsColour);
        return window;
    }

    static void prepareDraw(Window& self)
    {
        const auto count = static_cast<uint16_t>(Network::Activity::getRecentLines().size());
        if (count != self.rowCount)
        {
            self.rowCount = count;
            self.initScrollWidgets();
        }
    }

    static void drawMoney(Gfx::TextRenderer& tr, Point pos, AdvancedColour colour, int64_t value, std::optional<uint32_t> count = std::nullopt)
    {
        FormatArguments args{};
        args.push<int32_t>(static_cast<int32_t>(std::clamp<int64_t>(value, INT32_MIN, INT32_MAX)));
        if (count)
        {
            args.push<int32_t>(static_cast<int32_t>(*count));
            tr.drawStringRight(pos, colour, StringIds::balance_currency_count, args);
        }
        else
        {
            tr.drawStringRight(pos, colour, StringIds::balance_currency, args);
        }
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);
        auto tr = Gfx::TextRenderer(drawingCtx);
        // Every text carries its own colour code: labels in the window's light text colour,
        // numbers in black, as in the company window. Plain strings drawn with Colour::black
        // came out as faint, embossed grey on the blue panel and could hardly be read.
        const auto colour = self.getColour(WindowColour::secondary);
        const auto label = [&](Point pos, StringId text, bool alignRight = false) {
            FormatArguments args{};
            args.push(text);
            if (alignRight)
            {
                tr.drawStringRight(pos, colour, StringIds::wcolour2_stringid, args);
            }
            else
            {
                tr.drawStringLeft(pos, colour, StringIds::wcolour2_stringid, args);
            }
        };

        const auto& me = Network::Activity::getTotals(true);
        const auto& partner = Network::Activity::getTotals(false);

        const int16_t xLabel = self.x + 10;
        const int16_t xMe = self.x + 255;
        const int16_t xPartner = self.x + kWindowSize.width - 10;
        int16_t y = self.y + kTableTop;

        label(Point(xMe, y), StringIds::chat_window_me, true);
        label(Point(xPartner, y), StringIds::chat_window_partner, true);
        y += kRowHeight + 2;

        auto row = [&](StringId text, int64_t a, int64_t b, std::optional<uint32_t> ca = std::nullopt, std::optional<uint32_t> cb = std::nullopt) {
            label(Point(xLabel, y), text);
            drawMoney(tr, Point(xMe, y), colour, a, ca);
            drawMoney(tr, Point(xPartner, y), colour, b, cb);
            y += kRowHeight;
        };

        row(StringIds::balance_construction, me.construction, partner.construction);
        row(StringIds::balance_refunds, me.refunds, partner.refunds);
        row(StringIds::balance_vehicles_bought, me.vehiclesBought, partner.vehiclesBought, me.vehiclesBoughtCount, partner.vehiclesBoughtCount);
        row(StringIds::balance_vehicles_sold, me.vehiclesSold, partner.vehiclesSold, me.vehiclesSoldCount, partner.vehiclesSoldCount);
        row(StringIds::balance_net,
            me.construction - me.refunds + me.vehiclesBought - me.vehiclesSold,
            partner.construction - partner.refunds + partner.vehiclesBought - partner.vehiclesSold);

        {
            label(Point(xLabel, y), StringIds::balance_actions);
            FormatArguments a{};
            a.push<int32_t>(static_cast<int32_t>(me.actions));
            tr.drawStringRight(Point(xMe, y), colour, StringIds::balance_int, a);
            FormatArguments b{};
            b.push<int32_t>(static_cast<int32_t>(partner.actions));
            tr.drawStringRight(Point(xPartner, y), colour, StringIds::balance_int, b);
            y += kRowHeight + 4;
        }

        tr.drawStringLeft(Point(xLabel, y), colour, StringIds::balance_since);
        label(Point(xLabel, self.y + kListTop), StringIds::balance_recent);
    }

    static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);
        const auto colour = self.getColour(WindowColour::secondary);
        drawingCtx.clearSingle(Colours::getShade(colour.c(), 4));

        char me[64]{};
        char partner[64]{};
        StringManager::formatString(me, sizeof(me), StringIds::chat_window_me);
        StringManager::formatString(partner, sizeof(partner), StringIds::chat_window_partner);

        // Newest first: what just happened is what one opens the window for.
        const auto& recent = Network::Activity::getRecentLines();
        int32_t y = 0;
        for (auto it = recent.rbegin(); it != recent.rend(); ++it)
        {
            copyToBuffer(std::string(it->own ? me : partner) + ": " + it->text);
            FormatArguments args{};
            args.push(StringIds::buffer_2039);
            tr.drawStringLeftClipped(Point(2, y), self.widgets[Widx::scrollview].width() - 16, colour,
                it->own ? StringIds::black_stringid : StringIds::wcolour2_stringid, args);
            y += kRowHeight;
        }
    }

    static void getScrollSize(Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
    {
        scrollHeight = kRowHeight * std::max<int32_t>(1, self.rowCount);
    }

    static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        if (widgetIndex == Widx::close)
        {
            WindowManager::close(&self);
        }
    }

    static void onPeriodicUpdate(Window& self)
    {
        self.invalidate();
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .onPeriodicUpdate = onPeriodicUpdate,
        .getScrollSize = getScrollSize,
        .prepareDraw = prepareDraw,
        .draw = draw,
        .drawScroll = drawScroll,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
