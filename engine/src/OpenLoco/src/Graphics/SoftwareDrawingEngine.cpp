#include "SoftwareDrawingEngine.h"
#include "Config.h"
#include "Graphics/FPSCounter.h"
#include "Graphics/HdSprites.h"
#include "Logging.h"
#include "RenderTarget.h"
#include "Rows.h"
#include "Ui.h"
#include "Ui/WindowManager.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

using namespace OpenLoco::Gfx;
using namespace OpenLoco::Ui;
using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Gfx
{
    using SetPaletteFunc = void (*)(const PaletteEntry* palette, int32_t index, int32_t count);

    // TODO: Move into the renderer.
    // 0x0050B884
    static RenderTarget _screenRT{};
    // 0x0050B894
    static Ui::ScreenInfo _screenInfo;

    SoftwareDrawingEngine::SoftwareDrawingEngine()
    {
        RenderTarget rtDummy{};
        _ctx.pushRenderTarget(rtDummy);
    }

    SoftwareDrawingEngine::~SoftwareDrawingEngine()
    {
        if (_palette != nullptr)
        {
            SDL_DestroyPalette(_palette);
            _palette = nullptr;
        }
        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
            _screenTexture = nullptr;
        }
        if (_scaledScreenTexture != nullptr)
        {
            SDL_DestroyTexture(_scaledScreenTexture);
            _screenTexture = nullptr;
        }
    }

    void SoftwareDrawingEngine::initialize(SDL_Window* window)
    {
        _renderer = SDL_CreateRenderer(window, nullptr);
        if (_renderer == nullptr)
        {
            // Try to fallback to software renderer.
            Logging::warn("Hardware acceleration not available, falling back to software renderer.");

            _renderer = SDL_CreateRenderer(window, "software");
            if (_renderer == nullptr)
            {
                Logging::error("Unable to create software renderer: {}", SDL_GetError());
                std::abort();
            }
        }

        _window = window;
        createPalette();
    }

    void SoftwareDrawingEngine::resize(const int32_t width, const int32_t height)
    {
        // Scale the width and height by configured scale factor
        const auto scaleFactor = Config::get().scaleFactor;
        const auto scaledWidth = (int32_t)(width / scaleFactor);
        const auto scaledHeight = (int32_t)(height / scaleFactor);

        // Release old resources.
        if (_screenSurface != nullptr)
        {
            SDL_DestroySurface(_screenSurface);
        }
        if (_screenRGBASurface != nullptr)
        {
            SDL_DestroySurface(_screenRGBASurface);
        }

        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
            _screenTexture = nullptr;
        }

        if (_scaledScreenTexture != nullptr)
        {
            SDL_DestroyTexture(_scaledScreenTexture);
            _scaledScreenTexture = nullptr;
        }

        SDL_PixelFormat outputFormat = SDL_GetWindowPixelFormat(_window);
        if (outputFormat == SDL_PIXELFORMAT_UNKNOWN)
        {
            Logging::error("SDL_GetWindowPixelFormat failed: {}", SDL_GetError());
            return;
        }

        // Surfaces.
        _screenSurface = SDL_CreateSurface(scaledWidth, scaledHeight, SDL_PIXELFORMAT_INDEX8);
        if (_screenSurface == nullptr)
        {
            Logging::error("SDL_CreateRGBSurface (_screenSurface) failed: {}", SDL_GetError());
            return;
        }

        _screenRGBASurface = SDL_CreateSurface(scaledWidth, scaledHeight, outputFormat);
        if (_screenRGBASurface == nullptr)
        {
            Logging::error("SDL_CreateRGBSurface (_screenRGBASurface) failed: {}", SDL_GetError());
            return;
        }

        if (!SDL_SetSurfaceBlendMode(_screenRGBASurface, SDL_BLENDMODE_NONE))
        {
            Logging::error("SDL_SetSurfaceBlendMode (_screenRGBASurface) failed: {}", SDL_GetError());
        }
        if (!SDL_SetSurfacePalette(_screenSurface, _palette))
        {
            Logging::error("SDL_SetSurfacePalette (_screenSurface) failed: {}", SDL_GetError());
        }

        _screenTexture = SDL_CreateTexture(_renderer, outputFormat, SDL_TEXTUREACCESS_STREAMING, scaledWidth, scaledHeight);
        if (_screenTexture == nullptr)
        {
            Logging::error("SDL_CreateTexture (_screenTexture) failed: {}", SDL_GetError());
            return;
        }

        // Keep the palette buffer crisp when scaling the software-rendered frame.
        if (!SDL_SetTextureScaleMode(_screenTexture, SDL_SCALEMODE_NEAREST))
        {
            Logging::error("SDL_SetTextureScaleMode (_screenTexture) failed: {}", SDL_GetError());
        }

        if (scaleFactor > 1.0f)
        {
            const auto scale = std::ceil(scaleFactor);

            _scaledScreenTexture = SDL_CreateTexture(_renderer, outputFormat, SDL_TEXTUREACCESS_TARGET, width * scale, height * scale);
            if (_scaledScreenTexture == nullptr)
            {
                Logging::error("SDL_CreateTexture (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }

            if (!SDL_SetTextureScaleMode(_scaledScreenTexture, SDL_SCALEMODE_LINEAR))
            {
                Logging::error("SDL_SetTextureScaleMode (_scaledScreenTexture) failed: {}", SDL_GetError());
            }
        }

        int32_t pitch = _screenSurface->pitch;

        RenderTarget& rt = _screenRT;
        if (rt.bits != nullptr)
        {
            delete[] rt.bits;
        }
        rt.bits = new uint8_t[pitch * scaledHeight];
        rt.width = scaledWidth;
        rt.height = scaledHeight;
        rt.pitch = pitch - scaledWidth;

        _screenInfo.width = scaledWidth;
        _screenInfo.height = scaledHeight;
        _screenInfo.width_2 = scaledWidth;
        _screenInfo.height_2 = scaledHeight;
        _screenInfo.width_3 = scaledWidth;
        _screenInfo.height_3 = scaledHeight;

        int32_t widthShift = 6;
        int16_t blockWidth = 1 << widthShift;
        int32_t heightShift = 3;
        int16_t blockHeight = 1 << heightShift;

        _invalidationGrid.reset(scaledWidth, scaledHeight, blockWidth, blockHeight);

        // v5.0 sharp world: 2x buffer, mask, and their own surfaces/texture.
        if (_hdSurface != nullptr)
        {
            SDL_DestroySurface(_hdSurface);
            _hdSurface = nullptr;
        }
        if (_hdRGBASurface != nullptr)
        {
            SDL_DestroySurface(_hdRGBASurface);
            _hdRGBASurface = nullptr;
        }
        if (_hdTexture != nullptr)
        {
            SDL_DestroyTexture(_hdTexture);
            _hdTexture = nullptr;
        }
        _hdBits.assign(static_cast<size_t>(scaledWidth) * 2 * scaledHeight * 2, PaletteIndex::black0);
        _hdMask.assign(static_cast<size_t>(scaledWidth) * scaledHeight, 0);
        _hdRT = RenderTarget{};
        _hdRT.bits = _hdBits.data();
        _hdRT.width = static_cast<int16_t>(scaledWidth * 2);
        _hdRT.height = static_cast<int16_t>(scaledHeight * 2);
        _hdRT.pitch = 0;
        _hdSurface = SDL_CreateSurface(scaledWidth * 2, scaledHeight * 2, SDL_PIXELFORMAT_INDEX8);
        _hdRGBASurface = SDL_CreateSurface(scaledWidth * 2, scaledHeight * 2, outputFormat);
        _hdTexture = SDL_CreateTexture(_renderer, outputFormat, SDL_TEXTUREACCESS_STREAMING, scaledWidth * 2, scaledHeight * 2);
        if (_hdSurface == nullptr || _hdRGBASurface == nullptr || _hdTexture == nullptr)
        {
            Logging::error("HD: 2x surfaces could not be created: {}", SDL_GetError());
            _hdBits.clear();
        }
        else
        {
            SDL_SetSurfacePalette(_hdSurface, _palette);
            SDL_SetSurfaceBlendMode(_hdRGBASurface, SDL_BLENDMODE_NONE);
            // The 2x picture is scaled to the window smoothly (usually down, e.g. to 1.75x).
            SDL_SetTextureScaleMode(_hdTexture, SDL_SCALEMODE_LINEAR);
        }
        _hdActive = false;

        // Reset the drawing context, this holds the old screen render target.
        _ctx.reset();

        // Push the screen render target so that by default we render to that.
        _ctx.pushRenderTarget(rt);

        // Set the normal background colour.
        _ctx.clearSingle(PaletteIndex::black0);
    }

    /**
     * 0x004C5C69
     *
     * @param left @<ax>
     * @param top @<bx>
     * @param right @<dx>
     * @param bottom @<bp>
     */
    void SoftwareDrawingEngine::invalidateRegion(int32_t left, int32_t top, int32_t right, int32_t bottom)
    {
        _invalidationGrid.invalidate(left, top, right, bottom);
    }

    void SoftwareDrawingEngine::createPalette()
    {
        // Create a palette for the window
        _palette = SDL_CreatePalette(256);
        if (_palette == nullptr)
        {
            Logging::error("SDL_CreatePalette failed: {}", SDL_GetError());
            return;
        }
    }

    void SoftwareDrawingEngine::updatePalette(const PaletteEntry* entries, int32_t index, int32_t count)
    {
        assert(index + count < 256);

        SDL_Color base[256]{};
        SDL_Color* basePtr = &base[index];
        auto* entryPtr = &entries[index];
        for (int i = 0; i < count; ++i, basePtr++, entryPtr++)
        {
            basePtr->r = entryPtr->r;
            basePtr->g = entryPtr->g;
            basePtr->b = entryPtr->b;
            basePtr->a = 255;
        }

        if (!SDL_SetPaletteColors(_palette, &base[index], index, count))
        {
            Logging::error("SDL_SetPaletteColors failed: {}", SDL_GetError());
        }
    }

    // 0x004C5CFA
    void SoftwareDrawingEngine::render()
    {
        const bool wantHd = Hd::enabled() && !_hdBits.empty();
        if (wantHd != _hdActive)
        {
            _hdActive = wantHd;
            std::fill(_hdMask.begin(), _hdMask.end(), uint8_t{ 0 });
            _invalidationGrid.invalidate(0, 0, Ui::width(), Ui::height());
            Logging::info("HD: sharp world {}", _hdActive ? "on" : "off");
        }

        // Need to first render the current dirty regions before updating the viewports.
        // This is needed to ensure it will copy the correct pixels when the viewport will be moved.
        // Not when the whole screen is painted anew, as in every picture at night: then the viewports
        // only take their new place, and no picture is painted for the old one.
        if (!isAllInvalid())
        {
            renderDirtyRegions();
        }

        // Updating the viewports will potentially move pixels and mark previously invisible regions as dirty.
        WindowManager::updateViewports();

        // Render the uncovered regions.
        renderDirtyRegions();

        // Draw FPS counter.
        if (Config::get().showFPS)
        {
            Gfx::drawFPS(_ctx);
        }
    }

    void SoftwareDrawingEngine::renderDirtyRegions()
    {
        _invalidationGrid.traverseDirtyCells([this](int32_t left, int32_t top, int32_t right, int32_t bottom) {
            this->render(Rect::fromLTRB(left, top, right, bottom));
        });
    }

    void SoftwareDrawingEngine::render(const Rect& _rect)
    {
        auto max = Rect(0, 0, Ui::width(), Ui::height());
        auto rect = _rect.intersection(max);

        RenderTarget rt;
        rt.width = rect.width();
        rt.height = rect.height();
        rt.x = rect.left();
        rt.y = rect.top();
        rt.bits = _screenRT.bits + rect.left() + ((_screenRT.width + _screenRT.pitch) * rect.top());
        rt.pitch = _screenRT.width + _screenRT.pitch - rect.width();
        rt.zoomLevel = 0;

        // Set the render target to the screen rt.
        _ctx.pushRenderTarget(rt);

        // TODO: Remove main window and draw that independent from UI.

        // Draw UI.
        Ui::WindowManager::render(_ctx, rect);

        // Restore state.
        _ctx.popRenderTarget();

        if (_hdActive)
        {
            compositeHd(rect);
        }
    }

    bool SoftwareDrawingEngine::isScreenTarget(const RenderTarget& rt) const
    {
        const auto* begin = _screenRT.bits;
        const auto* end = begin + static_cast<size_t>(_screenRT.width + _screenRT.pitch) * _screenRT.height;
        return begin != nullptr && rt.bits >= begin && rt.bits < end && rt.hd == 0;
    }

    RenderTarget SoftwareDrawingEngine::hdTargetFor(const RenderTarget& screenPart) const
    {
        auto out = screenPart;
        const int32_t stride = _hdRT.width + _hdRT.pitch;
        out.bits = _hdBits.empty() ? nullptr : const_cast<uint8_t*>(_hdBits.data()) + static_cast<size_t>(screenPart.y) * 2 * stride + static_cast<size_t>(screenPart.x) * 2;
        out.pitch = static_cast<int16_t>(stride - screenPart.width * 2);
        out.hd = 1;
        out.zoomLevel = 0;
        return out;
    }

    void SoftwareDrawingEngine::noteWindowDrawn(const RenderTarget& drawnTarget, bool hdWorld, bool seeThrough)
    {
        if (!_hdActive || _hdMask.empty())
        {
            return;
        }
        const int32_t screenW = _screenRT.width;
        const int32_t screenStride = _screenRT.width + _screenRT.pitch;
        const int32_t hdStride = _hdRT.width + _hdRT.pitch;
        const int32_t x0 = std::max<int32_t>(0, drawnTarget.x);
        const int32_t y0 = std::max<int32_t>(0, drawnTarget.y);
        const int32_t x1 = std::min<int32_t>(screenW, drawnTarget.x + drawnTarget.width);
        const int32_t y1 = std::min<int32_t>(_screenRT.height, drawnTarget.y + drawnTarget.height);
        if (x0 >= x1)
        {
            return;
        }
        Gfx::forRows(y1 - y0, x1 - x0, [&](int row) {
            const int32_t y = y0 + row;
            if (seeThrough && !hdWorld)
            {
                // Between the buttons of a toolbar the view shows through untouched. Only whole stretches
                // count: a single pixel of a button may have the colour of the land behind it by chance.
                constexpr int32_t kStretch = 8;
                uint8_t* mask = &_hdMask[static_cast<size_t>(y) * screenW];
                const uint8_t* world = &_hdBits[static_cast<size_t>(y) * 2 * hdStride];
                const uint8_t* shown = &_screenRT.bits[static_cast<size_t>(y) * screenStride];
                for (int32_t x = x0; x < x1;)
                {
                    int32_t end = x;
                    while (end < x1 && mask[end] != 0 && shown[end] == world[end * 2])
                    {
                        end++;
                    }
                    // Drawn in parts: a stretch may go on beyond the edge of this one.
                    if (end - x < (x == x0 || end == x1 ? kStretch / 2 : kStretch))
                    {
                        end = std::max(end, x + 1);
                        std::fill_n(mask + x, end - x, uint8_t{ 0 });
                    }
                    x = end;
                }
                return;
            }
            std::fill_n(&_hdMask[static_cast<size_t>(y) * screenW + x0], x1 - x0, static_cast<uint8_t>(hdWorld ? 1 : 0));
            if (hdWorld)
            {
                // Keep the normal screen buffer meaningful (translucent windows, moving the
                // view, screenshots of the 1x picture): one pixel of every 2x2 block.
                const uint8_t* src = &_hdBits[static_cast<size_t>(y) * 2 * hdStride];
                uint8_t* dst = &_screenRT.bits[static_cast<size_t>(y) * screenStride];
                for (int32_t x = x0; x < x1; x++)
                {
                    dst[x] = src[x * 2];
                }
            }
        });
    }

    // Everything of the interface that is not the main view goes into the 2x buffer doubled.
    void SoftwareDrawingEngine::compositeHd(const Rect& rect)
    {
        const int32_t screenW = _screenRT.width;
        const int32_t screenStride = _screenRT.width + _screenRT.pitch;
        const int32_t hdStride = _hdRT.width + _hdRT.pitch;
        const int32_t x0 = std::max<int32_t>(0, rect.left());
        const int32_t y0 = std::max<int32_t>(0, rect.top());
        const int32_t x1 = std::min<int32_t>(screenW, rect.right());
        const int32_t y1 = std::min<int32_t>(_screenRT.height, rect.bottom());
        Gfx::forRows(y1 - y0, x1 - x0, [&](int row) {
            const int32_t y = y0 + row;
            const uint8_t* mask = &_hdMask[static_cast<size_t>(y) * screenW];
            const uint8_t* src = &_screenRT.bits[static_cast<size_t>(y) * screenStride];
            uint8_t* row0 = &_hdBits[static_cast<size_t>(y) * 2 * hdStride];
            uint8_t* row1 = row0 + hdStride;
            for (int32_t x = x0; x < x1; x++)
            {
                if (mask[x] == 0)
                {
                    const uint8_t c = src[x];
                    row0[x * 2] = c;
                    row0[x * 2 + 1] = c;
                    row1[x * 2] = c;
                    row1[x * 2 + 1] = c;
                }
            }
        });
    }

    // The palette colours as pixels of the surface, on all cores: SDL_BlitSurface does it on one.
    static bool toRgba(const uint8_t* bits, int32_t stride, const SDL_Palette& palette, SDL_Surface& surface)
    {
        const auto* format = SDL_GetPixelFormatDetails(surface.format);
        if (format == nullptr || format->bytes_per_pixel != 4 || palette.ncolors < 256 || SDL_MUSTLOCK(&surface))
        {
            return false;
        }
        std::array<uint32_t, 256> colours{};
        for (size_t i = 0; i < colours.size(); i++)
        {
            const auto& c = palette.colors[i];
            colours[i] = SDL_MapRGBA(format, nullptr, c.r, c.g, c.b, c.a);
        }
        Gfx::forRows(surface.h, surface.w, [&](int y) {
            const auto* from = bits + static_cast<size_t>(y) * stride;
            auto* to = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(surface.pixels) + static_cast<size_t>(y) * surface.pitch);
            for (int x = 0; x < surface.w; x++)
            {
                to[x] = colours[from[x]];
            }
        });
        return true;
    }

    void SoftwareDrawingEngine::presentHd()
    {
        const int32_t hdStride = _hdRT.width + _hdRT.pitch;
        if (!toRgba(_hdBits.data(), hdStride, *_palette, *_hdRGBASurface))
        {
            if (SDL_MUSTLOCK(_hdSurface) && !SDL_LockSurface(_hdSurface))
            {
                return;
            }
            for (int32_t y = 0; y < _hdRT.height; y++)
            {
                std::memcpy(static_cast<uint8_t*>(_hdSurface->pixels) + static_cast<size_t>(y) * _hdSurface->pitch, &_hdBits[static_cast<size_t>(y) * hdStride], _hdRT.width);
            }
            if (SDL_MUSTLOCK(_hdSurface))
            {
                SDL_UnlockSurface(_hdSurface);
            }
            if (!SDL_BlitSurface(_hdSurface, nullptr, _hdRGBASurface, nullptr))
            {
                Logging::error("SDL_BlitSurface (HD) {}", SDL_GetError());
                return;
            }
        }
        if (!SDL_UpdateTexture(_hdTexture, nullptr, _hdRGBASurface->pixels, _hdRGBASurface->pitch))
        {
            Logging::error("SDL_UpdateTexture (HD) {}", SDL_GetError());
            return;
        }
        SDL_SetRenderTarget(_renderer, nullptr);
        if (!SDL_RenderTexture(_renderer, _hdTexture, nullptr, nullptr))
        {
            Logging::error("SDL_RenderTexture (HD) failed: {}", SDL_GetError());
            return;
        }
        if (!SDL_RenderPresent(_renderer))
        {
            Logging::error("SDL_RenderPresent failed: {}", SDL_GetError());
        }
    }

    void SoftwareDrawingEngine::present()
    {
        if (_hdActive)
        {
            presentHd();
            return;
        }
        // Lock the surface before setting its pixels
        if (SDL_MUSTLOCK(_screenSurface))
        {
            if (!SDL_LockSurface(_screenSurface))
            {
                return;
            }
        }

        // Copy pixels from the virtual screen buffer to the surface
        auto& rt = getScreenRT();
        if (rt.bits != nullptr)
        {
            std::memcpy(_screenSurface->pixels, rt.bits, _screenSurface->pitch * _screenSurface->h);
        }

        // Unlock the surface
        if (SDL_MUSTLOCK(_screenSurface))
        {
            SDL_UnlockSurface(_screenSurface);
        }

        // Convert colours via palette mapping onto the RGBA surface.
        if (!SDL_BlitSurface(_screenSurface, nullptr, _screenRGBASurface, nullptr))
        {
            Logging::error("SDL_BlitSurface {}", SDL_GetError());
            return;
        }

        // Copy the RGBA pixels into screen texture.
        if (!SDL_UpdateTexture(_screenTexture, nullptr, _screenRGBASurface->pixels, _screenRGBASurface->pitch))
        {
            Logging::error("SDL_UpdateTexture {}", SDL_GetError());
            return;
        }

        const auto scaleFactor = Config::get().scaleFactor;
        if (scaleFactor > 1.0f)
        {
            // Copy screen texture to the scaled texture.
            if (!SDL_SetRenderTarget(_renderer, _scaledScreenTexture))
            {
                Logging::error("SDL_SetRenderTarget (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }
            if (!SDL_RenderTexture(_renderer, _screenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_screenTexture) failed: {}", SDL_GetError());
                return;
            }

            // Copy scaled texture to primary render target.
            if (!SDL_SetRenderTarget(_renderer, nullptr))
            {
                Logging::error("SDL_SetRenderTarget (nullptr) failed: {}", SDL_GetError());
                return;
            }
            if (!SDL_RenderTexture(_renderer, _scaledScreenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }
        }
        else
        {
            if (!SDL_RenderTexture(_renderer, _screenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_screenTexture) failed: {}", SDL_GetError());
                return;
            }
        }

        // Display buffers.
        if (!SDL_RenderPresent(_renderer))
        {
            Logging::error("SDL_RenderPresent failed: {}", SDL_GetError());
        }
    }

    DrawingContext& SoftwareDrawingEngine::getDrawingContext()
    {
        return _ctx;
    }

    const RenderTarget& SoftwareDrawingEngine::getScreenRT()
    {
        return _screenRT;
    }

    void SoftwareDrawingEngine::movePixels(
        const RenderTarget& rt,
        int16_t dstX,
        int16_t dstY,
        int16_t width,
        int16_t height,
        int16_t srcX,
        int16_t srcY)
    {
        if (dstX == 0 && dstY == 0)
        {
            return;
        }
        // The view scrolls: its 2x picture has to move along (same move, doubled).
        if (_hdActive && rt.bits == _screenRT.bits)
        {
            movePixels(_hdRT, static_cast<int16_t>(dstX * 2), static_cast<int16_t>(dstY * 2), static_cast<int16_t>(width * 2), static_cast<int16_t>(height * 2), static_cast<int16_t>(srcX * 2), static_cast<int16_t>(srcY * 2));
        }

        // Adjust for move off canvas.
        // NOTE: when zooming, there can be x, y, dx, dy combinations that go off the
        // canvas; hence the checks. This code should ultimately not be called when
        // zooming because this function is specific to updating the screen on move
        int32_t lmargin = std::min(dstX - srcX, 0);
        int32_t rmargin = std::min((int32_t)rt.width - (dstX - srcX + width), 0);
        int32_t tmargin = std::min(dstY - srcY, 0);
        int32_t bmargin = std::min((int32_t)rt.height - (dstY - srcY + height), 0);

        dstX -= lmargin;
        dstY -= tmargin;
        width += lmargin + rmargin;
        height += tmargin + bmargin;

        int32_t stride = rt.width + rt.pitch;
        uint8_t* to = rt.bits + dstY * stride + dstX;
        uint8_t* from = rt.bits + (dstY - srcY) * stride + dstX - srcX;

        if (srcY > 0)
        {
            // If positive dy, reverse directions
            to += (height - 1) * stride;
            from += (height - 1) * stride;
            stride = -stride;
        }

        // Move bytes
        for (int32_t i = 0; i < height; i++)
        {
            std::memmove(to, from, width);
            to += stride;
            from += stride;
        }
    }

    const Ui::ScreenInfo& SoftwareDrawingEngine::getScreenInfo() const
    {
        return _screenInfo;
    }

    bool SoftwareDrawingEngine::setVSync(bool state)
    {
        if (_vsync == state)
        {
            return true;
        }

        if (SDL_SetRenderVSync(_renderer, state ? 1 : 0))
        {
            _vsync = state;
            return true;
        }

        return false;
    }
}
