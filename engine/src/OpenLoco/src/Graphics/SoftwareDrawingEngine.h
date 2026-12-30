#pragma once

#include "Graphics/Gfx.h"
#include "Graphics/RenderTarget.h"
#include "InvalidationGrid.h"
#include "SoftwareDrawingContext.h"
#include <OpenLoco/Engine/Ui/Rect.hpp>
#include <SDL3/SDL_pixels.h>
#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

struct SDL_Palette;
struct SDL_Surface;
struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace OpenLoco::Ui
{
    struct ScreenInfo;
}

namespace OpenLoco::Gfx
{
    struct RenderTarget;

    class SoftwareDrawingEngine
    {
    public:
        SoftwareDrawingEngine();
        ~SoftwareDrawingEngine();

        void initialize(SDL_Window* window);

        void resize(int32_t width, int32_t height);

        // Renders all invalidated regions.
        void render();

        // Renders a specific region.
        void render(const Ui::Rect& rect);

        // Presents the final image to the screen.
        void present();

        // Invalidates a region, this forces it to be rendered next frame.
        void invalidateRegion(int32_t left, int32_t top, int32_t right, int32_t bottom);

        void createPalette();
        SDL_Palette* getPalette() { return _palette; }
        void updatePalette(const PaletteEntry* entries, int32_t index, int32_t count);

        DrawingContext& getDrawingContext();

        const RenderTarget& getScreenRT();
        // Everything will be painted anew: moving pixels of the old picture would be of no use.
        bool isAllInvalid() const { return _invalidationGrid.isAllDirty(); }

        // Moves the pixels in the specified render target.
        void movePixels(
            const RenderTarget& rt,
            int16_t dstX,
            int16_t dstY,
            int16_t width,
            int16_t height,
            int16_t srcX,
            int16_t srcY);

        const Ui::ScreenInfo& getScreenInfo() const;

        // v5.0 sharp world (Graphics/HdSprites.h): the main view is drawn into a buffer with
        // twice the pixels of the interface in each direction; the interface stays as it is
        // and is doubled into that buffer where it covers the view. A mask per interface pixel
        // says which of the two is on top. The 2x buffer is what reaches the window.
        bool isHdActive() const { return _hdActive; }
        // The whole 2x buffer as plain picture (hd = 0, e.g. for screenshots and lights).
        const RenderTarget& getHdRT() const { return _hdRT; }
        // The same screen area as 'screenPart', but in the 2x buffer (hd = 1).
        RenderTarget hdTargetFor(const RenderTarget& screenPart) const;
        // Called after a window was drawn into the screen area 'rect': the main view (hdWorld)
        // leaves its 2x picture on top, any other window covers it with the interface.
        // seeThrough: the window leaves parts of the view as they are; those stay sharp.
        void noteWindowDrawn(const RenderTarget& drawnTarget, bool hdWorld, bool seeThrough);
        // Whether a target points into the normal screen buffer.
        bool isScreenTarget(const RenderTarget& rt) const;

        bool setVSync(bool state);

    private:
        void renderDirtyRegions();
        void compositeHd(const Ui::Rect& rect);
        void presentHd();

        SDL_Renderer* _renderer{};
        SDL_Window* _window{};
        SDL_Palette* _palette{};
        SDL_Surface* _screenSurface{};
        SDL_Surface* _screenRGBASurface{};

        SDL_Texture* _screenTexture{};
        SDL_Texture* _scaledScreenTexture{};

        SDL_Texture* _screenRGBATexture{};

        SoftwareDrawingContext _ctx;
        InvalidationGrid _invalidationGrid;

        bool _vsync = false;

        std::vector<uint8_t> _hdBits;
        std::vector<uint8_t> _hdMask;
        RenderTarget _hdRT{};
        bool _hdActive = false;
        SDL_Surface* _hdSurface{};
        SDL_Surface* _hdRGBASurface{};
        SDL_Texture* _hdTexture{};
    };
}
