#include "Ui/Cinema.h"
#include "Entities/EntityManager.h"
#include "Graphics/Colour.h"
#include "Graphics/Gfx.h"
#include "Graphics/SoftwareDrawingContext.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Map/TileManager.h"
#include "SceneManager.h"
#include "Ui.h"
#include "Ui/ToolManager.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Viewport.hpp"
#include "World/CompanyManager.h"
#include "World/StationManager.h"
#include "World/TownManager.h"
#include <OpenLoco/Platform/Platform.h>
#include <SDL3/SDL_keycode.h>
#include <random>
#include <vector>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Ui::Cinema
{
    constexpr uint32_t kSceneTime = 25000; // ms with one vehicle
    constexpr uint32_t kIdleTime = 6000;   // ... if it stands or is in a tunnel
    constexpr uint32_t kHintTime = 5000;

    static bool _active = false;
    static bool _tour = false; // goes on to other vehicles by itself
    static EntityId _head = EntityId::null;
    static EntityId _target = EntityId::null; // the part of the vehicle in the middle of the picture
    static uint32_t _startedAt = 0;
    static uint32_t _sceneAt = 0;
    static uint32_t _movingAt = 0; // when it was last seen on the move
    static uint8_t _zoomBefore = 0;
    static bool _hintShown = false;

    bool isActive()
    {
        return _active;
    }

    bool isHidden(const Window& window)
    {
        return _active && window.type != WindowType::main;
    }

    static bool isWorthSeeing(const Vehicles::VehicleHead& head)
    {
        const Vehicles::Vehicle train(head);
        const auto* front = train.cars.firstCar.front;
        return front != nullptr && World::validCoords(front->position)
            && train.veh2->currentSpeed.getRaw() > 0
            && front->position.z >= World::TileManager::getHeight(front->position).landHeight - 16;
    }

    // Own vehicles first. The game's own random numbers are part of the common world, so not those.
    static EntityId findNext()
    {
        static std::minstd_rand dice(Platform::getTime() | 1);
        std::vector<EntityId> own, all;
        for (const auto* head : VehicleManager::VehicleList())
        {
            if (head->id != _head && isWorthSeeing(*head))
            {
                // Trains are the better actors.
                const size_t chances = head->vehicleType == VehicleType::train ? 4 : 1;
                all.insert(all.end(), chances, head->id);
                if (head->owner == CompanyManager::getControllingId())
                {
                    own.insert(own.end(), chances, head->id);
                }
            }
        }
        const auto& from = own.empty() ? all : own;
        return from.empty() ? EntityId::null : from[dice() % from.size()];
    }

    static void follow(Window& main, EntityId id)
    {
        const auto* head = EntityManager::get<Vehicles::VehicleHead>(id);
        if (head == nullptr)
        {
            return;
        }
        _head = id;
        _target = Vehicles::Vehicle(*head).veh2->id;
        _sceneAt = _movingAt = Platform::getTime();
        Windows::Main::viewportFocusOnEntity(main, _target);
        Gfx::invalidateScreen();
    }

    static void setZoom(Window& main, uint8_t zoom)
    {
        if (main.viewports[0]->zoom != zoom)
        {
            main.viewportZoomSet(static_cast<int8_t>(zoom), false);
            TownManager::updateLabels();
            StationManager::updateLabels();
        }
    }

    void start()
    {
        auto* main = WindowManager::getMainWindow();
        if (_active || SceneManager::isTitleMode() || SceneManager::isEditorMode() || main == nullptr || main->viewports[0] == nullptr)
        {
            return;
        }
        ToolManager::toolCancel();
        // The vehicle whose window is on top.
        _head = EntityId::null;
        for (size_t i = 0; i < WindowManager::count(); i++)
        {
            const auto* window = WindowManager::get(i);
            if (window->type == WindowType::vehicle && EntityManager::get<Vehicles::VehicleHead>(EntityId(window->number)) != nullptr)
            {
                _head = EntityId(window->number);
            }
        }
        _tour = _head == EntityId::null;
        _active = true;
        _startedAt = Platform::getTime();
        _hintShown = true;
        _zoomBefore = main->viewports[0]->zoom;
        setZoom(*main, 0);
        follow(*main, _tour ? findNext() : _head);
        Ui::hideCursor();
        Logging::info("CINEMA: starts with vehicle {}, {}", enumValue(_head), _tour ? "changes by itself" : "stays there");
        Gfx::invalidateScreen();
    }

    void stop()
    {
        if (!_active)
        {
            return;
        }
        _active = false;
        Ui::showCursor();
        if (auto* main = WindowManager::getMainWindow(); main != nullptr && main->viewports[0] != nullptr)
        {
            if (EntityManager::get<EntityBase>(_target) != nullptr && Windows::Main::viewportIsFocusedOnEntity(*main, _target))
            {
                Windows::Main::viewportUnfocusFromEntity(*main);
            }
            setZoom(*main, _zoomBefore);
        }
        Gfx::invalidateScreen();
    }

    void toggle()
    {
        _active ? stop() : start();
    }

    bool handleKey(uint32_t keyCode)
    {
        if (!_active)
        {
            return false;
        }
        if (keyCode == SDLK_ESCAPE)
        {
            stop();
            return true;
        }
        if (keyCode == SDLK_SPACE)
        {
            if (auto* main = WindowManager::getMainWindow(); main != nullptr)
            {
                _tour = true;
                follow(*main, findNext());
            }
            return true;
        }
        return false;
    }

    void update(Window& main)
    {
        if (!_active)
        {
            return;
        }
        // Something needs an answer, or the game was left.
        if (SceneManager::isTitleMode() || WindowManager::getCurrentModalType() != WindowType::undefined || WindowManager::find(WindowType::error) != nullptr)
        {
            stop();
            return;
        }
        const auto now = Platform::getTime();
        if (_hintShown && now - _startedAt > kHintTime)
        {
            _hintShown = false;
            Gfx::invalidateScreen();
        }
        const auto* head = _head != EntityId::null ? EntityManager::get<Vehicles::VehicleHead>(_head) : nullptr;
        if (head == nullptr)
        {
            // Sold, or nothing was on the move.
            if (now - _sceneAt > 1000)
            {
                _sceneAt = now;
                _tour = true;
                follow(main, findNext());
            }
            return;
        }
        if (isWorthSeeing(*head))
        {
            _movingAt = now;
        }
        // Whoever moves the view by hand looks around in peace, until the next vehicle is asked for.
        if (_tour && Windows::Main::viewportIsFocusedOnEntity(main, _target) && (now - _sceneAt > kSceneTime || now - _movingAt > kIdleTime))
        {
            const auto next = findNext();
            follow(main, next != EntityId::null ? next : _head);
        }
    }

    void draw(Gfx::DrawingContext& drawingCtx, const Window& main)
    {
        if (_active && _hintShown)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);
            tr.drawStringCentred(Point(main.x + main.width / 2, main.y + main.height - 28), Colour::white, StringIds::cinema_hint);
        }
    }
}
