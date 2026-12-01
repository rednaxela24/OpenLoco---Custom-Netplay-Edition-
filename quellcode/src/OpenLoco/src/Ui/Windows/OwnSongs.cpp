// Multiplayer edition (v4.11): the player's own songs, with a way to get rid of them again.
//
// Songs imported through the jukebox (Audio/MusicImport.cpp) land as WAV files in
// %AppData%\OpenLoco\music, and until now the only way to remove one was the Explorer. Players
// asked for a list of all songs to pick from. This window lists them (Jukebox's custom tracks),
// plays one on click of "Play", deletes the selected file after a confirmation and reloads the
// list. Purely local: music is not part of the shared game state.

#include "Audio/Audio.h"
#include "Config.h"
#include "Graphics/Colour.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Jukebox.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Logging.h"
#include "Network/Network.h"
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
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Ui::Windows::OwnSongs
{
    static constexpr Ui::Size kWindowSize = { 360, 260 };
    static constexpr uint8_t kRowHeight = 12;

    enum Widx
    {
        frame,
        title,
        close,
        panel,
        scrollview,
        play,
        remove,
        folder,
    };

    static constexpr auto _widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, kWindowSize, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { kWindowSize.width - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::own_songs_title),
        Widgets::ImageButton({ kWindowSize.width - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { kWindowSize.width, kWindowSize.height - 15 }, WindowColour::secondary),
        Widgets::ScrollView({ 4, 34 }, { kWindowSize.width - 8, 204 }, WindowColour::secondary, Scrollbars::vertical),
        Widgets::Button({ 4, 242 }, { 112, 12 }, WindowColour::secondary, StringIds::own_songs_play),
        Widgets::Button({ 120, 242 }, { 112, 12 }, WindowColour::secondary, StringIds::own_songs_delete),
        Widgets::Button({ 236, 242 }, { 120, 12 }, WindowColour::secondary, StringIds::own_songs_folder)

    );

    // Index into the custom tracks (0..count-1), -1 = none selected.
    static int32_t _selected = -1;

    static const WindowEventList& getEvents();

    static int32_t songCount()
    {
        return Jukebox::getNumTracks() - Jukebox::kNumMusicTracks;
    }

    static Jukebox::MusicId trackOf(int32_t index)
    {
        return static_cast<Jukebox::MusicId>(Jukebox::kNumMusicTracks + index);
    }

    Window* open()
    {
        Window* window = WindowManager::bringToFront(WindowType::ownSongs);
        if (window != nullptr)
        {
            return window;
        }
        window = WindowManager::createWindowCentred(WindowType::ownSongs, kWindowSize, WindowFlags::none, getEvents());
        window->setWidgets(_widgets);
        window->initScrollWidgets();
        _selected = -1;

        auto interface = ObjectManager::get<InterfaceSkinObject>();
        window->setColour(WindowColour::primary, interface->windowTitlebarColour);
        window->setColour(WindowColour::secondary, interface->windowOptionsColour);
        return window;
    }

    static void prepareDraw(Window& self)
    {
        const auto count = static_cast<uint16_t>(std::max(0, songCount()));
        if (count != self.rowCount)
        {
            self.rowCount = count;
            self.initScrollWidgets();
        }
        if (_selected >= songCount())
        {
            _selected = -1;
        }
        self.disabledWidgets = 0;
        if (_selected < 0)
        {
            self.disabledWidgets |= (1ULL << Widx::play) | (1ULL << Widx::remove);
        }
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);
        auto tr = Gfx::TextRenderer(drawingCtx);
        FormatArguments args{};
        args.push<int32_t>(songCount());
        tr.drawStringLeftClipped(Point(self.x + 6, self.y + 20), kWindowSize.width - 12, Colour::black, StringIds::own_songs_count, args);
    }

    static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);
        const auto colour = self.getColour(WindowColour::secondary);
        drawingCtx.clearSingle(Colours::getShade(colour.c(), 4));
        const int16_t width = self.widgets[Widx::scrollview].width() - 14;
        const auto current = Jukebox::getCurrentTrack();

        if (songCount() <= 0)
        {
            tr.drawStringLeftClipped(Point(2, 0), width, Colour::black, StringIds::own_songs_none);
            return;
        }
        for (int32_t i = 0; i < songCount(); i++)
        {
            const int16_t y = static_cast<int16_t>(i * kRowHeight);
            if (i == _selected)
            {
                drawingCtx.fillRect(0, y, width + 12, y + kRowHeight - 1, Colours::getShade(colour.c(), 6), Gfx::RectFlags::none);
            }
            FormatArguments args{};
            args.push(Jukebox::getMusicInfo(trackOf(i)).titleId);
            // The song playing right now in white, like the selected entry in the game's lists.
            const auto format = trackOf(i) == current ? StringIds::white_stringid : StringIds::black_stringid;
            tr.drawStringLeftClipped(Point(2, y), width, Colour::black, format, args);
        }
    }

    static void getScrollSize([[maybe_unused]] Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
    {
        scrollHeight = kRowHeight * std::max(1, songCount());
    }

    static void onScrollMouseDown(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        const auto row = y / kRowHeight;
        _selected = row < songCount() ? row : -1;
        self.invalidate();
    }

    static void playSelected()
    {
        if (_selected < 0 || _selected >= songCount())
        {
            return;
        }
        Jukebox::enableMusic();
        Jukebox::requestTrack(trackOf(_selected));
        WindowManager::invalidate(WindowType::musicJukebox);
    }

    static void deleteSelected(Window& self)
    {
        if (_selected < 0 || _selected >= songCount())
        {
            return;
        }
        const auto path = std::filesystem::u8path(Jukebox::getCustomTrackPath(static_cast<int16_t>(_selected)));

        FormatArguments promptArgs{};
        promptArgs.push(Jukebox::getMusicInfo(trackOf(_selected)).titleId);
        if (!PromptOkCancel::open(StringIds::own_songs_delete_title, StringIds::own_songs_delete_prompt, promptArgs, StringIds::own_songs_delete))
        {
            return;
        }

        // The song ids of the own songs shift once one is gone, and a playing file stays open:
        // stop the music while the list changes, then carry on.
        const bool wasPlaying = Config::get().audio.playJukeboxMusic != 0;
        if (Jukebox::isCustomTrack(Jukebox::getCurrentTrack()))
        {
            Jukebox::disableMusic();
        }

        std::error_code ec;
        const bool removed = std::filesystem::remove(path, ec);
        if (!removed || ec)
        {
            Logging::error("MUSIC: could not delete {}: {}", path.u8string(), ec.message());
            Error::open(StringIds::own_songs_delete_failed);
        }
        else
        {
            Logging::info("MUSIC: deleted own song {}", path.u8string());
        }

        Jukebox::loadCustomMusic();
        if (wasPlaying)
        {
            Jukebox::enableMusic();
        }
        // The selection window sized its list when it opened (see MusicJukebox.cpp).
        if (WindowManager::find(WindowType::musicSelection) != nullptr)
        {
            WindowManager::close(WindowType::musicSelection);
            MusicSelection::open();
        }
        WindowManager::invalidate(WindowType::musicJukebox);
        _selected = -1;
        self.invalidate();
    }

    static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        switch (widgetIndex)
        {
            case Widx::close:
                WindowManager::close(&self);
                return;
            case Widx::play:
                playSelected();
                break;
            case Widx::remove:
                deleteSelected(self);
                break;
            case Widx::folder:
                if (_selected >= 0 && _selected < songCount())
                {
                    Network::revealInExplorer(std::filesystem::u8path(Jukebox::getCustomTrackPath(static_cast<int16_t>(_selected))));
                }
                else
                {
                    Network::revealInExplorer(Jukebox::getCustomMusicFolder());
                }
                break;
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
}
