#pragma once

#include <cstdint>

namespace OpenLoco::Gfx
{
    class DrawingContext;
}

namespace OpenLoco::Ui
{
    struct Window;
}

// Cinema mode (28.12.2026): only the world, no bars, windows or names, and the view travels with a
// vehicle. Purely a way of looking: nothing is closed, the game goes on and in a network game the other
// side notices nothing. With the window of a vehicle open it stays with that one, else it goes on to
// another vehicle on the move every now and then.
namespace OpenLoco::Ui::Cinema
{
    bool isActive();
    void start();
    void stop();
    void toggle();

    // Whether this window is neither drawn nor to be hit by the mouse at the moment.
    bool isHidden(const Window& window);

    // Every other key is swallowed: true if it is used up.
    bool handleKey(uint32_t keyCode);

    // From the main window, every frame.
    void update(Window& main);
    void draw(Gfx::DrawingContext& drawingCtx, const Window& main);
}
