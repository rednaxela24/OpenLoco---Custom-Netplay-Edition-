// Multiplayer edition: the mod manager.
//
// Mods are custom objects (.DAT files) in the OpenLoco objects folder. A join brings the host's
// mods along and installs them, so the folder grows on its own, and one broken file there was
// enough to make every join fail (fourth internet game: "Failed to load: RPE426DB", twice).
// Players had no way to see what was installed or to get rid of a broken file short of
// digging through %AppData%. This window lists every .DAT file in that folder, marks the ones
// that do not load, and deletes the selected one.
//
// Opened from the title screen only: deleting an object while a world that uses it is running
// would pull it out from under that world on the next save/reload.

#include "Environment.h"
#include "Graphics/Colour.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "SceneManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ButtonWidget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/Widgets/TableHeaderWidget.h"
#include "Ui/WindowManager.h"
#include <OpenLoco/Diagnostics/Logging.h>
#include <OpenLoco/Utility/String.hpp>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace OpenLoco::Ui::Windows::ModManager
{
    static constexpr Ui::Size kWindowSize = { 460, 300 };
    static constexpr uint8_t kRowHeight = 12;

    enum class ModStatus : uint8_t
    {
        broken,
        joinFailed,
        duplicate,
        ok,
    };

    struct ModEntry
    {
        fs::path path;
        std::string id;
        std::string name;
        ObjectHeader header{};
        ModStatus status = ModStatus::ok;
        std::string reason;
    };

    static std::vector<ModEntry> _mods;
    static int32_t _selected = -1;
    static bool _confirmDelete = false;
    static int32_t _numBroken = 0;

    enum Widx
    {
        frame,
        title,
        close,
        panel,
        idHeader,
        nameHeader,
        statusHeader,
        scrollview,
        deleteButton,
    };

    static constexpr auto _widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, kWindowSize, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { kWindowSize.width - 2, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::mod_manager_title),
        Widgets::ImageButton({ kWindowSize.width - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { kWindowSize.width, kWindowSize.height - 15 }, WindowColour::secondary),
        Widgets::TableHeader({ 4, 56 }, { 80, 12 }, WindowColour::secondary, StringIds::mod_manager_header_id),
        Widgets::TableHeader({ 84, 56 }, { 240, 12 }, WindowColour::secondary, StringIds::mod_manager_header_name),
        Widgets::TableHeader({ 324, 56 }, { 132, 12 }, WindowColour::secondary, StringIds::mod_manager_header_status),
        Widgets::ScrollView({ 4, 70 }, { kWindowSize.width - 8, 176 }, WindowColour::secondary, Scrollbars::vertical),
        Widgets::Button({ kWindowSize.width - 124, kWindowSize.height - 18 }, { 120, 14 }, WindowColour::secondary, StringIds::mod_manager_delete)

    );

    static const WindowEventList& getEvents();

    static std::string trimmedId(const ObjectHeader& header)
    {
        std::string id(header.getName());
        while (!id.empty() && (id.back() == ' ' || id.back() == '\0'))
        {
            id.pop_back();
        }
        return id;
    }

    static void scan()
    {
        // Rebuilds the index when the folder changed (a join installed something, or we just
        // deleted a file); otherwise it is the cached one and costs nothing.
        ObjectManager::loadIndex();

        _mods.clear();
        _numBroken = 0;
        const auto dir = Environment::getPathNoWarning(Environment::PathId::customObjects);
        std::error_code ec;
        if (!fs::exists(dir, ec))
        {
            return;
        }

        const auto& failures = ObjectManager::getInstallFailures();
        for (const auto& file : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec))
        {
            if (!file.is_regular_file() || !Utility::iequals(file.path().extension().u8string(), ".DAT"))
            {
                continue;
            }

            ModEntry entry;
            entry.path = file.path();

            std::ifstream in(file.path(), std::ios::binary);
            if (!in.read(reinterpret_cast<char*>(&entry.header), sizeof(entry.header)))
            {
                entry.id = file.path().stem().u8string();
                entry.name = file.path().filename().u8string();
                entry.status = ModStatus::broken;
                entry.reason = "file too short to be an object";
                _mods.push_back(std::move(entry));
                continue;
            }
            entry.id = trimmedId(entry.header);

            // The index only takes objects that load: a file that fails validation (for example
            // "Object has too few images for body sprites!") is left out of it. So "not in the
            // index" is exactly "the game cannot use this file".
            const auto indexed = ObjectManager::findObjectInIndex(entry.header);
            if (indexed.has_value() && fs::path(indexed->_filepath) == entry.path)
            {
                entry.name = indexed->_name;
                entry.status = ModStatus::ok;
            }
            else if (indexed.has_value())
            {
                entry.name = indexed->_name;
                entry.status = ModStatus::duplicate;
                entry.reason = "same object as " + fs::path(indexed->_filepath).filename().u8string();
            }
            else
            {
                entry.name = file.path().filename().u8string();
                entry.status = ModStatus::broken;
                entry.reason = "the game refuses to load this file";
            }

            if (entry.status != ModStatus::ok)
            {
                auto it = std::ranges::find_if(failures, [&](const ObjectManager::InstallFailure& f) {
                    return std::memcmp(f.header.name, entry.header.name, sizeof(entry.header.name)) == 0;
                });
                if (it != failures.end())
                {
                    entry.status = ModStatus::joinFailed;
                    entry.reason = it->reason;
                }
                _numBroken++;
            }
            _mods.push_back(std::move(entry));
        }

        // Problems first, they are what the player came for.
        std::ranges::sort(_mods, [](const ModEntry& a, const ModEntry& b) {
            if (a.status != b.status)
            {
                return a.status < b.status;
            }
            return a.id < b.id;
        });
        Diagnostics::Logging::info("MOD-MANAGER: {} mod file(s) in {}, {} do not load", _mods.size(), dir.u8string(), _numBroken);
    }

    Window* open()
    {
        Window* window = WindowManager::bringToFront(WindowType::modManager);
        if (window != nullptr)
        {
            return window;
        }

        _selected = -1;
        _confirmDelete = false;
        scan();

        window = WindowManager::createWindowCentred(WindowType::modManager, kWindowSize, WindowFlags::none, getEvents());
        window->setWidgets(_widgets);
        window->initScrollWidgets();

        auto interface = ObjectManager::get<InterfaceSkinObject>();
        window->setColour(WindowColour::primary, interface->windowTitlebarColour);
        window->setColour(WindowColour::secondary, interface->windowOptionsColour);

        window->rowCount = static_cast<uint16_t>(_mods.size());
        window->rowHover = -1;
        return window;
    }

    static void prepareDraw(Window& self)
    {
        self.widgets[Widx::deleteButton].text = _confirmDelete ? StringIds::mod_manager_delete_confirm : StringIds::mod_manager_delete;
        self.disabledWidgets = 0;
        if (_selected < 0 || _selected >= static_cast<int32_t>(_mods.size()) || !SceneManager::isTitleMode())
        {
            self.disabledWidgets |= (1ULL << Widx::deleteButton);
        }
    }

    static void copyToBuffer(std::string_view text)
    {
        auto* buffer = const_cast<char*>(StringManager::getString(StringIds::buffer_2039));
        const auto len = std::min<size_t>(text.size(), 500);
        std::memcpy(buffer, text.data(), len);
        buffer[len] = '\0';
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        self.draw(drawingCtx);
        auto tr = Gfx::TextRenderer(drawingCtx);
        const auto colour = self.getColour(WindowColour::secondary);

        tr.drawStringLeftWrapped(Point(self.x + 4, self.y + 19), self.width - 8, colour, StringIds::mod_manager_explanation);

        // The selected file and, for a problem, why: the one line that tells the player what
        // they are about to delete.
        const auto& scroll = self.widgets[Widx::scrollview];
        if (_selected >= 0 && _selected < static_cast<int32_t>(_mods.size()))
        {
            const auto& mod = _mods[_selected];
            std::string line = mod.path.filename().u8string();
            if (!mod.reason.empty())
            {
                line += ": " + mod.reason;
            }
            copyToBuffer(line);
            FormatArguments args{};
            args.push(StringIds::buffer_2039);
            tr.drawStringLeftClipped(Point(self.x + 4, self.y + scroll.bottom + 4), self.width - 8, colour, StringIds::black_stringid, args);
        }

        FormatArguments args{};
        args.push<int32_t>(static_cast<int32_t>(_mods.size()));
        args.push<int32_t>(_numBroken);
        tr.drawStringLeft(Point(self.x + 4, self.y + self.height - 16), colour, StringIds::mod_manager_count, args);
    }

    static StringId statusString(ModStatus status)
    {
        switch (status)
        {
            case ModStatus::ok: return StringIds::mod_status_ok;
            case ModStatus::duplicate: return StringIds::mod_status_duplicate;
            case ModStatus::joinFailed: return StringIds::mod_status_join_failed;
            case ModStatus::broken:
            default: return StringIds::mod_status_broken;
        }
    }

    static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
    {
        const auto& rt = drawingCtx.currentRenderTarget();
        auto tr = Gfx::TextRenderer(drawingCtx);
        const auto colour = self.getColour(WindowColour::secondary);
        drawingCtx.clearSingle(Colours::getShade(colour.c(), 4));

        const auto nameLeft = self.widgets[Widx::nameHeader].left - 4;
        const auto statusLeft = self.widgets[Widx::statusHeader].left - 4;

        int32_t y = 0;
        for (int32_t i = 0; i < static_cast<int32_t>(_mods.size()); i++, y += kRowHeight)
        {
            if (y + kRowHeight < rt.y)
            {
                continue;
            }
            if (y > rt.y + rt.height)
            {
                break;
            }

            const auto& mod = _mods[i];
            StringId textColour = mod.status == ModStatus::ok ? StringIds::black_stringid : StringIds::red_stringid;
            if (i == _selected)
            {
                drawingCtx.fillRect(0, y, 800, y + kRowHeight - 1, enumValue(ExtColour::unk2E), Gfx::RectFlags::transparent);
                textColour = StringIds::wcolour2_stringid;
            }
            else if (i == self.rowHover)
            {
                drawingCtx.drawRect(0, y, 800, kRowHeight, enumValue(ExtColour::unk30), Gfx::RectFlags::transparent);
            }

            FormatArguments args{};
            args.push(StringIds::buffer_2039);

            copyToBuffer(mod.id);
            tr.drawStringLeftClipped(Point(1, y), nameLeft - 4, colour, textColour, args);

            copyToBuffer(mod.name);
            tr.drawStringLeftClipped(Point(nameLeft, y), statusLeft - nameLeft - 4, colour, textColour, args);

            FormatArguments statusArgs{};
            statusArgs.push(statusString(mod.status));
            tr.drawStringLeftClipped(Point(statusLeft, y), self.widgets[Widx::statusHeader].width() - 4, colour, textColour, statusArgs);
        }
    }

    static void getScrollSize(Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
    {
        scrollHeight = kRowHeight * self.rowCount;
    }

    static void onScrollMouseOver(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        const int16_t row = y / kRowHeight;
        if (row >= self.rowCount || row == self.rowHover)
        {
            return;
        }
        self.rowHover = row;
        self.invalidate();
    }

    static void onScrollMouseDown(Window& self, [[maybe_unused]] int16_t x, int16_t y, [[maybe_unused]] uint8_t scrollIndex)
    {
        const int32_t row = y / kRowHeight;
        if (row < 0 || row >= static_cast<int32_t>(_mods.size()))
        {
            return;
        }
        _selected = row;
        _confirmDelete = false;
        self.invalidate();
    }

    static void deleteSelected(Window& self)
    {
        if (_selected < 0 || _selected >= static_cast<int32_t>(_mods.size()) || !SceneManager::isTitleMode())
        {
            return;
        }
        const auto mod = _mods[_selected];
        std::error_code ec;
        fs::remove(mod.path, ec);
        if (ec)
        {
            Diagnostics::Logging::error("MOD-DELETE: could not delete {}: {}", mod.path.u8string(), ec.message());
        }
        else
        {
            Diagnostics::Logging::info("MOD-DELETE: deleted {} ({}, status {})", mod.path.u8string(), mod.id, static_cast<int>(mod.status));
        }

        _selected = -1;
        _confirmDelete = false;
        scan();
        self.rowCount = static_cast<uint16_t>(_mods.size());
        self.rowHover = -1;
        self.invalidate();
    }

    static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        switch (widgetIndex)
        {
            case Widx::close:
                WindowManager::close(&self);
                break;
            case Widx::deleteButton:
                // Two clicks: a deleted mod is gone for good (a join can bring it back, but only
                // if the host still uses it).
                if (!_confirmDelete)
                {
                    _confirmDelete = true;
                    self.invalidate();
                }
                else
                {
                    deleteSelected(self);
                }
                break;
        }
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .getScrollSize = getScrollSize,
        .scrollMouseDown = onScrollMouseDown,
        .scrollMouseOver = onScrollMouseOver,
        .prepareDraw = prepareDraw,
        .draw = draw,
        .drawScroll = drawScroll,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
