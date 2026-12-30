#include "Viewport.hpp"
#include "Config.h"
#include "Graphics/DayNight.h"
#include "Graphics/Gfx.h"
#include "Graphics/Lights.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/SoftwareDrawingContext.h"
#include "Graphics/SoftwareDrawingEngine.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Map/MapSelection.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Paint/Paint.h"
#include "SceneManager.h"
#include "Ui/Cinema.h"
#include "Ui/ViewportInteraction.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Vehicles/OrderManager.h"
#include "Vehicles/Orders.h"
#include <exception>
#include "Vehicles/VehicleManager.h"
#include "World/CompanyManager.h"
#include "World/StationLabels.h"
#include "World/StationManager.h"
#include "World/TownManager.h"

#include <execution>
#include <mutex>
#include <vector>

using namespace OpenLoco::World;

namespace OpenLoco::Ui
{
    int Viewport::getRotation() const
    {
        return WindowManager::getCurrentRotation(); // Eventually this should become a variable of the viewport
    }

    void Viewport::setRotation(int32_t value)
    {
        WindowManager::setCurrentRotation(value); // Eventually this should become a variable of the viewport
    }

    // 0x0045A0E7
    void Viewport::render(Gfx::DrawingContext& drawingCtx)
    {
        const auto& rt = drawingCtx.currentRenderTarget();

        auto uiRect = rt.getUiRect();
        auto viewRect = getUiRect();

        if (!uiRect.intersects(viewRect))
        {
            return;
        }
        auto intersection = uiRect.intersection(viewRect);
        paint(drawingCtx, screenToViewport(intersection));
    }

    // 0x0048DE97
    static void drawStationNames(Gfx::DrawingContext& drawingCtx, bool night)
    {
        const auto& rt = drawingCtx.currentRenderTarget();

        Gfx::RenderTarget unZoomedRt = rt;
        unZoomedRt.zoomLevel = 0;
        unZoomedRt.x >>= rt.zoomLevel;
        unZoomedRt.y >>= rt.zoomLevel;
        unZoomedRt.width >>= rt.zoomLevel;
        unZoomedRt.height >>= rt.zoomLevel;

        drawingCtx.pushRenderTarget(unZoomedRt);

        for (const auto& station : StationManager::stations())
        {
            if ((station.flags & StationFlags::flag_5) != StationFlags::none || !StationLabels::isShown(station, rt.zoomLevel))
            {
                continue;
            }

            const bool isHovered = (World::hasMapSelectionFlag(World::MapSelectionFlags::hoveringOverStation) && station.id() == Input::getHoveredStationId())
                || StationLabels::isMarked(station);

            drawStationName(drawingCtx, station, rt.zoomLevel, isHovered, night);
        }

        drawingCtx.popRenderTarget();
    }

    // 0x004977E5
    static void drawTownNames(Gfx::DrawingContext& drawingCtx)
    {
        const auto& rt = drawingCtx.currentRenderTarget();

        Gfx::RenderTarget unZoomedRt = rt;
        unZoomedRt.zoomLevel = 0;
        unZoomedRt.x >>= rt.zoomLevel;
        unZoomedRt.y >>= rt.zoomLevel;
        unZoomedRt.width >>= rt.zoomLevel;
        unZoomedRt.height >>= rt.zoomLevel;

        drawingCtx.pushRenderTarget(unZoomedRt);

        for (auto& town : TownManager::towns())
        {
            town.drawLabel(drawingCtx, rt);
        }

        drawingCtx.popRenderTarget();
    }

    // 0x00470A62
    static void drawRoutingNumbers(Gfx::DrawingContext& drawingCtx)
    {
        if (!World::hasMapSelectionFlag(World::MapSelectionFlags::unk_04))
        {
            return;
        }

        const auto& rt = drawingCtx.currentRenderTarget();

        Gfx::RenderTarget unZoomedRt = rt;
        unZoomedRt.zoomLevel = 0;
        unZoomedRt.x >>= rt.zoomLevel;
        unZoomedRt.y >>= rt.zoomLevel;
        unZoomedRt.width >>= rt.zoomLevel;
        unZoomedRt.height >>= rt.zoomLevel;

        drawingCtx.pushRenderTarget(unZoomedRt);

        auto tr = Gfx::TextRenderer(drawingCtx);

        auto orderNum = 0;
        for (auto& orderFrame : Vehicles::OrderManager::displayFrames())
        {
            // These offsets were cached when the labels were built and the order table can
            // have moved since. Walking a ring view from a stale offset lands mid-order,
            // reads a nonsense order type and throws out of the middle of the renderer -
            // which ends the process, because nothing up here is prepared to catch it.
            if (orderFrame.orderOffset >= Vehicles::OrderManager::orderTableLength())
            {
                continue;
            }

            try
            {
                auto orderRing = Vehicles::OrderRingView(orderFrame.orderOffset);
                auto* order = orderRing.atIndex(0);
                if (!order || !order->hasFlags(Vehicles::OrderFlags::HasNumber))
                {
                    continue;
                }
                orderNum++;
                if (!orderFrame.frame.contains(rt.getDrawableRect(), rt.zoomLevel))
                {
                    continue;
                }
                auto res = Vehicles::OrderManager::generateOrderUiStringAndLoc(orderFrame.orderOffset, orderNum);
                auto& orderString = res.second;
                if (orderString.empty())
                {
                    continue;
                }

                tr.setCurrentFont(Gfx::Font::medium_normal);

                auto point = Point(orderFrame.frame.left[rt.zoomLevel] + 1, orderFrame.frame.top[rt.zoomLevel]);
                tr.drawString(point, AdvancedColour(Colour::white).outline(), const_cast<char*>(orderString.c_str()));
            }
            catch (const std::exception&)
            {
                // A label we cannot read is worth skipping, never worth taking the game down for.
                continue;
            }
        }

        drawingCtx.popRenderTarget();
    }

    // The part of the picture that shows this part of the world, in world units.
    static Gfx::RenderTarget worldTarget(const Viewport& view, const Gfx::RenderTarget& rt, const Rect& rect)
    {
        const auto zoom = view.zoom;
        const uint32_t bitmask = 0xFFFFFFFF << zoom;

        // rt is in terms of the ui we need a target setup for the viewport zoom level
        Gfx::RenderTarget zoomViewRt{};
        zoomViewRt.width = rect.width();
        zoomViewRt.height = rect.height();
        zoomViewRt.x = rect.origin.x;
        zoomViewRt.y = rect.origin.y;

        zoomViewRt.width &= bitmask;
        zoomViewRt.height &= bitmask;
        zoomViewRt.x &= bitmask;
        zoomViewRt.y &= bitmask;

        auto unkX = ((zoomViewRt.x - static_cast<int32_t>(view.viewX & bitmask)) >> zoom) + view.x;

        auto unkY = ((zoomViewRt.y - static_cast<int32_t>(view.viewY & bitmask)) >> zoom) + view.y;

        // v5.0 sharp world (rt.hd): the target has two pixels per unit. Zoomed out, the world is
        // simply drawn one zoom level closer into it (full detail of the existing images);
        // at the closest zoom it needs the 2x images (zoom "-1", Graphics/HdSprites.h).
        if (rt.hd != 0)
        {
            const int32_t rowPixels = rt.width * 2 + rt.pitch;
            zoomViewRt.bits = rt.bits + (unkX - rt.x) * 2 + (unkY - rt.y) * 2 * rowPixels;
            zoomViewRt.zoomLevel = zoom > 0 ? zoom - 1 : 0;
            zoomViewRt.hd = zoom > 0 ? 0 : 1;
            zoomViewRt.pitch = static_cast<int16_t>(rowPixels - zoomViewRt.pixelWidth());
        }
        else
        {
            zoomViewRt.pitch = rt.width + rt.pitch - (zoomViewRt.width >> zoom);
            zoomViewRt.bits = rt.bits + (unkX - rt.x) + ((unkY - rt.y) * (rt.width + rt.pitch));
            zoomViewRt.zoomLevel = zoom;
        }
        return zoomViewRt;
    }

    // Names, sums of money and order numbers. worldRt: a part of the view, from worldTarget.
    static void drawLabels(Gfx::DrawingContext& drawingCtx, const Gfx::RenderTarget& worldRt, const Viewport& view, bool hdBuffer, const Paint::PaintStringStruct* strings, bool night)
    {
        if (Ui::Cinema::isActive())
        {
            return;
        }
        // Labels keep their size on screen: in the sharp world they get a target with the
        // view's own zoom level and doubled pixels, so names are drawn at the usual place
        // and size, just with finer glyph edges.
        auto labelRt = worldRt;
        if (hdBuffer && view.zoom > 0)
        {
            labelRt.zoomLevel = view.zoom;
            labelRt.hd = 1;
        }
        drawingCtx.pushRenderTarget(labelRt);
        if (!SceneManager::isTitleMode())
        {
            if (!view.hasFlags(ViewportFlags::hideStationNames))
            {
                if (labelRt.zoomLevel <= Config::get().stationNamesMinScale)
                {
                    drawStationNames(drawingCtx, night);
                }
            }
            if (!view.hasFlags(ViewportFlags::hideTownNames))
            {
                drawTownNames(drawingCtx);
            }
        }

        Paint::PaintSession::drawStrings(drawingCtx, strings);
        drawRoutingNumbers(drawingCtx);
        drawingCtx.popRenderTarget();
    }

    // 28.12.2026: at night the labels of the main view are drawn after the darkness (Main.cpp).
    // They used to be darkened with the world, and nobody could read a town's name any more.
    static std::mutex _nightStringsMutex;
    static std::vector<Paint::PaintStringStruct> _nightStrings;

    static bool nightLabels()
    {
        return Lights::isCapturing() && !DayNight::isPlainDay();
    }

    void Viewport::renderNightLabels(Gfx::DrawingContext& drawingCtx)
    {
        std::vector<Paint::PaintStringStruct> strings;
        {
            std::lock_guard lock(_nightStringsMutex);
            strings.swap(_nightStrings);
        }
        const auto rt = drawingCtx.currentRenderTarget();
        const auto uiRect = rt.getUiRect();
        if (DayNight::isPlainDay() || !uiRect.intersects(getUiRect()))
        {
            return;
        }
        // Every column reported the sums of money that reach into it; drawn twice they look the same.
        for (size_t i = 0; i < strings.size(); i++)
        {
            strings[i].next = i + 1 < strings.size() ? &strings[i + 1] : nullptr;
        }
        const auto worldRt = worldTarget(*this, rt, screenToViewport(uiRect.intersection(getUiRect())));
        drawLabels(drawingCtx, worldRt, *this, rt.hd != 0, strings.empty() ? nullptr : strings.data(), Lights::lightsOn(DayNight::currentStep()));
    }

    // 0x0045A1A4
    void Viewport::paint(Gfx::DrawingContext& drawingCtx, const Rect& rect)
    {
        const auto& rt = drawingCtx.currentRenderTarget();

        Paint::SessionOptions options{};
        if (hasFlags(ViewportFlags::seeThroughScenery | ViewportFlags::seeThroughTracks))
        {
            // TODO: unused
            options.foregroundCullHeight = viewHeight / 2 + viewY;
        }
        PaletteIndex_t fillColour = PaletteIndex::brown2;
        if (hasFlags(ViewportFlags::underground_view | ViewportFlags::flag_7 | ViewportFlags::flag_8))
        {
            fillColour = PaletteIndex::black0;
        }
        options.rotation = getRotation();
        options.viewFlags = flags;

        const auto zoomViewRt = worldTarget(*this, rt, rect);
        const bool hdBuffer = rt.hd != 0;
        const bool labelsLater = nightLabels();
        StationLabels::update(zoom);
        const auto pixelsOf = [&](int32_t units) { return zoomViewRt.hd ? units * 2 : units >> zoomViewRt.zoomLevel; };

        // make sure, the compare operation is done in int32_t to avoid the loop becoming an infinite loop.
        // this as well as the [x += 32] in the loop causes signed integer overflow -> undefined behaviour.
        auto rightBorder = zoomViewRt.x + zoomViewRt.width;
        // Floors to nearest 32
        auto alignedX = zoomViewRt.x & ~0x1F;

        // Drawing is performed in columns of 32 pixels (1 tile wide)
        sfl::small_vector<Gfx::RenderTarget, 512> columns;

        // Generate and sort columns.
        for (auto columnX = alignedX; columnX < rightBorder; columnX += 32)
        {
            Gfx::RenderTarget columnRt = zoomViewRt;
            if (columnX >= columnRt.x)
            {
                auto leftPitch = columnX - columnRt.x;
                columnRt.width -= leftPitch;
                columnRt.pitch += static_cast<int16_t>(pixelsOf(leftPitch));
                columnRt.bits += pixelsOf(leftPitch);
                columnRt.x = columnX;
            }
            auto columnRightX = columnX + 32;
            auto paintRight = columnRt.x + columnRt.width;
            if (paintRight >= columnRightX)
            {
                auto rightPitch = paintRight - columnX - 32;
                paintRight -= rightPitch;
                columnRt.pitch += static_cast<int16_t>(pixelsOf(rightPitch));
            }

            columnRt.width = paintRight - columnRt.x;

            columns.push_back(columnRt);
        }

        std::for_each(std::execution::par, columns.begin(), columns.end(), [&](const auto& columnRt) {
            // TODO: This bypasses the interface currently, needs refactoring to create a new drawing context per thread.
            Gfx::SoftwareDrawingContext columnDrawingCtx;
            columnDrawingCtx.pushRenderTarget(columnRt);

            columnDrawingCtx.clearSingle(fillColour);
            auto sess = Paint::PaintSession(columnRt, options);
            sess.generate();
            sess.arrangeStructs();
            // Night lighting needs to know what is ground and what stands on it (Lights.h).
            Gfx::SoftwareDrawingContext tagDrawingCtx;
            Gfx::RenderTarget tagRt{};
            const bool tagging = Lights::tagTarget(columnRt, tagRt);
            if (tagging)
            {
                tagDrawingCtx.pushRenderTarget(tagRt);
                tagDrawingCtx.clearSingle(0);
            }
            sess.drawStructs(columnDrawingCtx, tagging ? &tagDrawingCtx : nullptr);
            // Climate code used to draw here.

            if (labelsLater)
            {
                std::lock_guard lock(_nightStringsMutex);
                for (const auto* text = sess.strings(); text != nullptr; text = text->next)
                {
                    _nightStrings.push_back(*text);
                }
                return;
            }
            drawLabels(columnDrawingCtx, columnRt, *this, hdBuffer, sess.strings(), false);
        });
    }

    // 0x004CA444
    viewport_pos Viewport::centre2dCoordinates(const Pos3& loc)
    {
        auto centre = World::gameToScreen(loc, getRotation());

        return viewport_pos(centre.x - viewWidth / 2, centre.y - viewHeight / 2);
    }

    SavedViewSimple Viewport::toSavedView() const
    {
        SavedViewSimple result;
        const auto centre = getCentre();
        result.viewX = centre.x;
        result.viewY = centre.y;
        result.zoomLevel = static_cast<ZoomLevel>(zoom);
        result.rotation = getRotation();
        return result;
    }

    viewport_pos Viewport::getCentre() const
    {
        return viewport_pos(viewX + viewWidth / 2, viewY + viewHeight / 2);
    }

    Point Viewport::getUiCentre() const
    {
        return Point(x + width / 2, y + height / 2);
    }

    // 0x0045F997
    Pos2 Viewport::getCentreMapPosition() const
    {
        const viewport_pos initialVPPos = getCentre();

        const auto rotation = getRotation();
        // Vanilla unrolled on rotation at this point

        auto result = viewportCoordToMapCoord(initialVPPos.x, initialVPPos.y, 0, rotation);
        for (auto i = 0; i < 6; i++)
        {
            const auto z = World::TileManager::getHeight(result);
            result = viewportCoordToMapCoord(initialVPPos.x, initialVPPos.y, z.landHeight, rotation);
        }

        return result;
    }

    std::optional<Pos2> Viewport::getCentreScreenMapPosition() const
    {
        auto res = Ui::ViewportInteraction::getSurfaceLocFromUi(getUiCentre());
        if (!res)
        {
            return {};
        }
        return { res->first };
    }
}
