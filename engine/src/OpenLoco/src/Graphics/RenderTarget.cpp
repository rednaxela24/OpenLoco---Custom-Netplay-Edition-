#include "RenderTarget.h"

namespace OpenLoco::Gfx
{
    Ui::Rect RenderTarget::getDrawableRect() const
    {
        auto zoom = zoomLevel;
        auto left = x >> zoom;
        auto top = y >> zoom;
        auto right = (width >> zoom) + left;
        auto bottom = (height >> zoom) + top;
        return Ui::Rect::fromLTRB(left, top, right, bottom);
    }

    Ui::Rect RenderTarget::getUiRect() const
    {
        return Ui::Rect::fromLTRB(x, y, x + width, y + height);
    }

    // 0x004CEC50
    std::optional<RenderTarget> clipRenderTarget(const RenderTarget& src, const Ui::Rect& newRect)
    {
        const Ui::Rect oldRect = src.getUiRect();
        Ui::Rect intersect = oldRect.intersection(newRect);
        const int scale = src.hd ? 2 : 1;
        const auto stride = oldRect.size.width * scale + src.pitch;
        const int16_t newPitch = static_cast<int16_t>(stride - intersect.size.width * scale);
        auto* newBits = src.bits + (stride * (intersect.origin.y - oldRect.origin.y) * scale + (intersect.origin.x - oldRect.origin.x) * scale);
        intersect.origin.x = std::max(0, oldRect.origin.x - newRect.origin.x);
        intersect.origin.y = std::max(0, oldRect.origin.y - newRect.origin.y);
        RenderTarget newRT{ newBits, static_cast<int16_t>(intersect.origin.x), static_cast<int16_t>(intersect.origin.y), static_cast<int16_t>(intersect.size.width), static_cast<int16_t>(intersect.size.height), newPitch, 0 };
        newRT.hd = src.hd;

        if (newRT.width <= 0 || newRT.height <= 0)
        {
            return {};
        }
        return { newRT };
    }
}
