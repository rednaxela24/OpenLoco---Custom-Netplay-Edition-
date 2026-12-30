#include "VehicleLamps.h"
#include "Entities/Entity.h"
#include "Environment.h"
#include "Graphics/Colour.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageId.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/SoftwareDrawingEngine.h"
#include "Graphics/TextRenderer.h"
#include "Logging.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "Ui/Screenshot.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleDraw.h"
#include <OpenLoco/Math/Trigonometry.hpp>
#include <OpenLoco/Platform/Platform.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <yaml-cpp/yaml.h>

using namespace OpenLoco::Diagnostics;
namespace fs = std::filesystem;

namespace OpenLoco::VehicleLamps
{
    // One step along a world axis that runs at 45 degrees on screen moves sqrt(2) pixels.
    constexpr float kDiagonal = 1.41421356f;

    static std::string_view trimmed(std::string_view name)
    {
        while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
        {
            name.remove_suffix(1);
        }
        return name;
    }

    const char* layoutName(Layout layout)
    {
        switch (layout)
        {
            case Layout::single: return "single";
            case Layout::pair: return "pair";
            case Layout::triangle: return "triangle";
            case Layout::quad: return "quad";
            case Layout::none: return "none";
        }
        return "pair";
    }

    static Layout layoutFromName(const std::string& name)
    {
        for (const auto l : { Layout::single, Layout::pair, Layout::triangle, Layout::quad, Layout::none })
        {
            if (name == layoutName(l))
            {
                return l;
            }
        }
        return Layout::pair;
    }

    // How the front of a locomotive is lit (beta 1, after the players' photos): German and Swiss
    // engines - steam included - carry the three-light "Spitzensignal", early American engines
    // one big lamp high in the middle, British engines a pair low, the HST/APT two pairs.
    Layout defaultLayout(std::string_view objectName, uint16_t designed, bool isRail)
    {
        if (!isRail)
        {
            return Layout::pair;
        }
        static const std::unordered_map<std::string_view, Layout> kByObject = {
            // Switzerland
            { "AE47", Layout::triangle }, { "CE68", Layout::triangle }, { "EB35", Layout::triangle },
            { "HG23", Layout::triangle }, { "HGE44", Layout::triangle }, { "HGE442", Layout::triangle },
            { "RBE24", Layout::triangle }, { "RE441", Layout::triangle }, { "RE442", Layout::triangle },
            { "C56", Layout::triangle },
            // USA: early engines one big lamp, the modern SD70MAC adds two ditch lights low
            { "BALDWIN1", Layout::single }, { "USPACIF", Layout::single }, { "ALCOCENT", Layout::single },
            { "F7", Layout::single }, { "E8", Layout::single }, { "GE442", Layout::single },
            { "GE443", Layout::single }, { "SD70MAC", Layout::triangle },
            // Great Britain: lamps low on the buffer beam, the high-speed trains two pairs
            { "A3", Layout::pair }, { "A4", Layout::pair }, { "A5", Layout::pair },
            { "BLACK5", Layout::pair }, { "4F", Layout::pair }, { "4MT", Layout::pair },
            { "JINTY", Layout::pair }, { "JUBILEE", Layout::pair }, { "V2", Layout::pair },
            { "STANCORR", Layout::pair }, { "CL20", Layout::pair }, { "CL37", Layout::pair },
            { "CL47", Layout::pair }, { "CL55", Layout::pair }, { "CL58", Layout::pair },
            { "CL67", Layout::pair }, { "CL71", Layout::pair }, { "CL85", Layout::pair },
            { "CL86", Layout::pair }, { "CL90", Layout::pair }, { "114", Layout::pair },
            { "142", Layout::pair }, { "158", Layout::pair }, { "2EPB", Layout::pair },
            { "508", Layout::pair }, { "460", Layout::pair }, { "EMU1", Layout::pair },
            { "HST", Layout::quad }, { "APT1", Layout::quad }, { "APT2", Layout::quad }, { "APT3", Layout::quad },
            // France / Channel tunnel
            { "TGV1", Layout::pair }, { "TGV2", Layout::pair }, { "ESTAR1", Layout::pair }, { "ESTAR2", Layout::pair },
        };
        if (const auto it = kByObject.find(trimmed(objectName)); it != kByObject.end())
        {
            return it->second;
        }
        return designed < 1940 ? Layout::single : Layout::triangle;
    }

    // --- The file -------------------------------------------------------------------------

    using ModelMap = std::unordered_map<std::string, Model>;
    // find() runs on every viewport paint thread at once (Viewport::paint paints the columns in
    // parallel). The first call used to load the file on each thread that arrived together, all
    // writing into one map: the map broke and two paint threads spun forever in a lookup
    // (HANG 09.12.2026, VehicleLamps.cpp find). Loading and the reload check now run under a
    // mutex and publish a finished map. Replaced maps are kept: another thread may still hold a
    // Model pointer into one, and reloads only happen while lamps are tuned by hand.
    static std::mutex _modelsMutex;
    static std::vector<std::unique_ptr<ModelMap>> _generations;
    static std::atomic<const ModelMap*> _models{ nullptr };
    static bool _loaded = false;
    static fs::file_time_type _stamp{};
    static uint32_t _lastCheckMs = 0;

    static fs::path dataFile()
    {
        return Platform::getCurrentExecutablePath().parent_path() / "data" / "vehicle-lights.yml";
    }

    static End readEnd(const YAML::Node& node)
    {
        End e{};
        if (node && node.IsSequence() && node.size() >= 4)
        {
            e.reach = node[0].as<float>();
            e.side = node[1].as<float>();
            e.low = node[2].as<float>();
            e.top = node[3].as<float>();
            e.valid = e.reach > 0;
        }
        return e;
    }

    static Aircraft readAircraft(const YAML::Node& node)
    {
        Aircraft a{};
        const auto& tip = node["tip"];
        const auto& tail = node["tail"];
        const auto& top = node["top"];
        const auto& nose = node["nose"];
        if (tip && tip.size() >= 3 && tail && tail.size() >= 2 && top && top.size() >= 2 && nose && nose.size() >= 2)
        {
            a.tipForward = tip[0].as<float>();
            a.tipSide = tip[1].as<float>();
            a.tipUp = tip[2].as<float>();
            a.tailForward = tail[0].as<float>();
            a.tailUp = tail[1].as<float>();
            a.topForward = top[0].as<float>();
            a.topUp = top[1].as<float>();
            a.noseForward = nose[0].as<float>();
            a.noseUp = nose[1].as<float>();
            a.shift = node["shift"] ? node["shift"].as<int>() : 0;
            a.strobes = node["strobes"] && node["strobes"].as<bool>();
            a.valid = true;
        }
        return a;
    }

    // Caller holds _modelsMutex.
    static void load()
    {
        auto models = std::make_unique<ModelMap>();
        const auto publish = [&models]() {
            _models = models.get();
            _generations.push_back(std::move(models));
        };
        const auto path = dataFile();
        std::error_code ec;
        _stamp = fs::last_write_time(path, ec);
        if (ec)
        {
            Logging::info("LAMPS: no {} - every vehicle uses the general formula", path.u8string());
            publish();
            return;
        }
        try
        {
            const auto root = YAML::LoadFile(path.u8string());
            for (const auto& entry : root)
            {
                Model model{};
                const auto& node = entry.second;
                if (node["layout"])
                {
                    model.layout = layoutFromName(node["layout"].as<std::string>());
                }
                if (node["air"])
                {
                    model.air = readAircraft(node["air"]);
                }
                if (const auto& sign = node["sign"]; sign && sign.IsSequence() && sign.size() >= 4)
                {
                    model.sign = { sign[0].as<float>(), sign[1].as<float>(), sign[2].as<float>(), sign[3].as<float>(), true };
                }
                if (const auto& bodies = node["bodies"]; bodies && bodies.IsSequence())
                {
                    for (size_t i = 0; i < bodies.size() && i < kMaxBodies; i++)
                    {
                        model.bodies[i].nose = readEnd(bodies[i]["nose"]);
                        model.bodies[i].back = readEnd(bodies[i]["back"]);
                    }
                }
                (*models)[entry.first.as<std::string>()] = model;
            }
            Logging::info("LAMPS: {} vehicle models from {}", models->size(), path.u8string());
        }
        catch (const std::exception& e)
        {
            // A typo while tuning by hand must not take the game down; the old formula stays.
            Logging::error("LAMPS: {} could not be read ({}) - every vehicle uses the general formula", path.u8string(), e.what());
            models->clear();
        }
        publish();
    }

    const Model* find(std::string_view objectName)
    {
        const auto now = Platform::getTime();
        {
            std::lock_guard lock(_modelsMutex);
            if (!_loaded)
            {
                _loaded = true;
                _lastCheckMs = now;
                load();
            }
            else if (now - _lastCheckMs > 2000)
            {
                // Read again when the file was edited, so lamps can be tuned with the game running.
                _lastCheckMs = now;
                std::error_code ec;
                const auto stamp = fs::last_write_time(dataFile(), ec);
                if (!ec && stamp != _stamp)
                {
                    load();
                }
            }
        }
        const auto* models = _models.load();
        if (models == nullptr)
        {
            return nullptr;
        }
        const auto it = models->find(std::string(trimmed(objectName)));
        return it == models->end() ? nullptr : &it->second;
    }

    // --- Measuring a model from its pictures ----------------------------------------------

    // The yaw step whose picture points most closely along a screen direction (rotation 0:
    // screen x = y - x, screen y = (x + y) / 2).
    static uint8_t yawTowards(float sx, float sy)
    {
        uint8_t best = 0;
        float bestDot = -1e9f;
        for (uint8_t yaw = 0; yaw < 64; yaw++)
        {
            const auto v = Math::Trigonometry::computeXYVector(256, yaw);
            const float dx = static_cast<float>(v.y - v.x);
            const float dy = static_cast<float>(v.x + v.y) / 2.0f;
            const float len = std::sqrt(dx * dx + dy * dy);
            const float dot = (dx * sx + dy * sy) / (len > 0 ? len : 1.0f);
            if (dot > bestDot)
            {
                bestDot = dot;
                best = yaw;
            }
        }
        return best;
    }

    struct Canvas
    {
        int width;
        int height;
        std::vector<uint8_t> bits;
        Gfx::RenderTarget rt{};

        Canvas(int w, int h, uint8_t fill = 0)
            : width(w)
            , height(h)
            , bits(static_cast<size_t>(w) * h, fill)
        {
            rt.bits = bits.data();
            rt.x = 0;
            rt.y = 0;
            rt.width = static_cast<int16_t>(w);
            rt.height = static_cast<int16_t>(h);
            rt.pitch = 0;
            rt.zoomLevel = 0;
        }

        uint8_t at(int x, int y) const { return bits[static_cast<size_t>(y) * width + x]; }

        void set(int x, int y, uint8_t colour)
        {
            if (x >= 0 && y >= 0 && x < width && y < height)
            {
                bits[static_cast<size_t>(y) * width + x] = colour;
            }
        }

        void draw(Ui::Point at, const ImageId& image)
        {
            auto& ctx = Gfx::getDrawingEngine().getDrawingContext();
            ctx.pushRenderTarget(rt);
            ctx.drawImage(at, image);
            ctx.popRenderTarget();
        }
    };

    static ImageId bodyImage(const VehicleObject& obj, uint8_t spriteIndex, uint8_t yaw)
    {
        const auto& sprite = obj.bodySprites[spriteIndex];
        return ImageId(getBodyImageIndex(sprite, Pitch::flat, yaw, 0, 0), ColourScheme(Colour::yellow, Colour::grey));
    }

    constexpr int kMeasureW = 320;
    constexpr int kMeasureH = 240;
    constexpr int kPivotX = 160;
    constexpr int kPivotY = 170;

    struct Extent
    {
        int left = 1 << 30, right = -1, top = 1 << 30, bottom = -1;
        bool empty() const { return right < 0; }
    };

    static Extent extentOf(const Canvas& c, int x0, int x1)
    {
        Extent e{};
        for (int y = 0; y < c.height; y++)
        {
            for (int x = std::max(0, x0); x <= std::min(c.width - 1, x1); x++)
            {
                if (c.at(x, y) != 0)
                {
                    e.left = std::min(e.left, x);
                    e.right = std::max(e.right, x);
                    e.top = std::min(e.top, y);
                    e.bottom = std::max(e.bottom, y);
                }
            }
        }
        return e;
    }

    // Width of the end face from a picture that looks straight at it: the median width of the
    // lowest quarter of the picture, which is the face (the rest of the car recedes upwards).
    static float faceHalfWidth(const Canvas& c)
    {
        const auto all = extentOf(c, 0, c.width - 1);
        if (all.empty())
        {
            return 0;
        }
        const int band = std::max(2, (all.bottom - all.top) / 4);
        std::vector<int> spans;
        for (int y = all.bottom - band; y <= all.bottom; y++)
        {
            int l = -1, r = -1;
            for (int x = 0; x < c.width; x++)
            {
                if (c.at(x, y) != 0)
                {
                    if (l < 0)
                    {
                        l = x;
                    }
                    r = x;
                }
            }
            if (l >= 0)
            {
                spans.push_back(r - l + 1);
            }
        }
        if (spans.empty())
        {
            return 0;
        }
        std::sort(spans.begin(), spans.end());
        return spans[spans.size() / 2] / 2.0f / kDiagonal;
    }

    // OPENLOCO_LAMPDUMP=<object name> saves the measuring pictures of that model next to
    // the check sheets, to see what the measurement saw.
    static std::string _dumpName;
    static fs::path _dumpFolder;

    static Body measureBody(const VehicleObject& obj, uint8_t spriteIndex, bool isRail, bool dump = false)
    {
        Body body{};
        // Side view, heading to the right: the nose is the right edge, the back the left one.
        Canvas side(kMeasureW, kMeasureH);
        side.draw({ kPivotX, kPivotY }, bodyImage(obj, spriteIndex, yawTowards(1, 0)));
        const auto all = extentOf(side, 0, kMeasureW - 1);
        if (all.empty())
        {
            return body;
        }
        // Looking at the nose, and at the back.
        Canvas front(kMeasureW, kMeasureH);
        front.draw({ kPivotX, kPivotY }, bodyImage(obj, spriteIndex, yawTowards(0, 1)));
        Canvas rear(kMeasureW, kMeasureH);
        rear.draw({ kPivotX, kPivotY }, bodyImage(obj, spriteIndex, yawTowards(0, -1)));
        if (dump && !_dumpFolder.empty())
        {
            const auto mark = [](Canvas& c) { c.set(kPivotX, kPivotY, Colours::getShade(Colour::red, 9)); };
            mark(side);
            mark(front);
            mark(rear);
            Ui::saveRenderTargetTo(side.rt, (_dumpFolder / fmt::format("dump_{}_side.png", spriteIndex)).u8string());
            Ui::saveRenderTargetTo(front.rt, (_dumpFolder / fmt::format("dump_{}_front.png", spriteIndex)).u8string());
            Ui::saveRenderTargetTo(rear.rt, (_dumpFolder / fmt::format("dump_{}_rear.png", spriteIndex)).u8string());
            side.set(kPivotX, kPivotY, 0);
            front.set(kPivotX, kPivotY, 0);
            rear.set(kPivotX, kPivotY, 0);
        }

        // Height of every column of the side picture. Buffers, couplers and mirrors stick out
        // beyond the end face but are short, so the face is the outermost column that is at
        // least a third as tall as the tallest one (a bus bonnet counts, a buffer does not).
        std::vector<int> colTop(kMeasureW, -1), colBottom(kMeasureW, -1);
        int tallest = 0;
        for (int x = all.left; x <= all.right; x++)
        {
            for (int y = 0; y < kMeasureH; y++)
            {
                if (side.at(x, y) != 0)
                {
                    if (colTop[x] < 0)
                    {
                        colTop[x] = y;
                    }
                    colBottom[x] = y;
                }
            }
            if (colTop[x] >= 0)
            {
                tallest = std::max(tallest, colBottom[x] - colTop[x] + 1);
            }
        }
        const auto tallEnough = [&](int x) { return colTop[x] >= 0 && (colBottom[x] - colTop[x] + 1) * 3 >= tallest; };
        int faceRight = all.right;
        while (faceRight > all.left && !tallEnough(faceRight))
        {
            faceRight--;
        }
        int faceLeft = all.left;
        while (faceLeft < all.right && !tallEnough(faceLeft))
        {
            faceLeft++;
        }

        // Lamps sit low on the face: rail a third of the way up the end, road vehicles at
        // bumper height. Half a unit inside the outline, so they sit on the face, not in front.
        const float lowShare = isRail ? 0.32f : 0.22f;
        const auto endAt = [&](int x0, int x1, float reach, float halfWidth) {
            End e{};
            const auto cols = extentOf(side, x0, x1);
            if (cols.empty() || reach <= 1)
            {
                return e;
            }
            // Seen from the side, the width of the car shows up as height: the near corner of
            // the face is drawn lower and the far corner higher by halfWidth / sqrt(2).
            const float spread = halfWidth * 0.7071f;
            float zBottom = static_cast<float>(kPivotY - cols.bottom) + spread;
            float zTop = static_cast<float>(kPivotY - cols.top) - spread;
            if (zTop - zBottom < 2)
            {
                zTop = zBottom + 2;
            }
            e.reach = reach - 0.5f;
            e.side = std::max(1.0f, halfWidth * 0.55f);
            e.low = zBottom + lowShare * (zTop - zBottom);
            e.top = zBottom + 0.85f * (zTop - zBottom);
            e.valid = true;
            return e;
        };
        body.nose = endAt(faceRight - 1, faceRight, (faceRight + 0.5f - kPivotX) / kDiagonal, faceHalfWidth(front));
        body.back = endAt(faceLeft, faceLeft + 1, (kPivotX - faceLeft + 0.5f) / kDiagonal, faceHalfWidth(rear));
        return body;
    }

    static Model measure(const VehicleObject& obj, std::string_view name)
    {
        Model model{};
        const bool isRail = obj.mode == TransportMode::rail;
        model.layout = defaultLayout(name, obj.designed, isRail);
        for (uint8_t i = 0; i < kMaxBodies; i++)
        {
            bool used = false;
            for (uint8_t c = 0; c < obj.numCarComponents && c < VehicleObject::kMaxCarComponents; c++)
            {
                const auto ind = obj.carComponents[c].bodySpriteInd;
                if (ind != SpriteIndex::null && (ind & ~SpriteIndex::isReversed) == i)
                {
                    used = true;
                }
            }
            if (used)
            {
                model.bodies[i] = measureBody(obj, i, isRail, !_dumpName.empty() && trimmed(name) == _dumpName);
            }
        }
        return model;
    }

    // --- Lamp points, shared by the painter and the check sheets ----------------------------

    int lampPoints(Layout layout, const End& end, bool head, LampPoint out[5])
    {
        int n = 0;
        const auto add = [&](float side, float up, bool big) { out[n++] = LampPoint{ end.reach, side, up, big }; };
        if (!end.valid)
        {
            return 0;
        }
        if (!head)
        {
            add(end.side, end.low, false);
            add(-end.side, end.low, false);
            return n;
        }
        switch (layout)
        {
            case Layout::single:
                add(0, end.top, true);
                break;
            case Layout::pair:
                add(end.side, end.low, false);
                add(-end.side, end.low, false);
                break;
            case Layout::triangle:
                add(end.side, end.low, false);
                add(-end.side, end.low, false);
                add(0, end.top, false);
                break;
            case Layout::quad:
                add(end.side, end.low, false);
                add(end.side * 0.5f, end.low, false);
                add(-end.side * 0.5f, end.low, false);
                add(-end.side, end.low, false);
                break;
            case Layout::none:
                break;
        }
        return n;
    }

    // --- Check sheets -------------------------------------------------------------------------

    constexpr int kViewW = 150;
    constexpr int kViewH = 104;
    constexpr int kLabelH = 12;
    constexpr int kTileH = kViewH + kLabelH;
    constexpr int kModelsPerSheet = 12;
    constexpr int kViews = 4;

    static void drawLampMarker(Canvas& c, int x, int y, uint8_t colour)
    {
        // 2x2 with a dark rim, so it reads on light and dark paint alike.
        const uint8_t rim = Colours::getShade(Colour::black, 0);
        for (int dy = -1; dy <= 2; dy++)
        {
            for (int dx = -1; dx <= 2; dx++)
            {
                const bool inner = dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1;
                if (!inner && c.at(std::clamp(x + dx, 0, c.width - 1), std::clamp(y + dy, 0, c.height - 1)) != colour)
                {
                    c.set(x + dx, y + dy, rim);
                }
            }
        }
        for (int dy = 0; dy <= 1; dy++)
        {
            for (int dx = 0; dx <= 1; dx++)
            {
                c.set(x + dx, y + dy, colour);
            }
        }
    }

    static void drawView(Canvas& sheet, int ox, int oy, const VehicleObject& obj, uint8_t spriteIndex, const Model& model, float sx, float sy)
    {
        const uint8_t yaw = yawTowards(sx, sy);
        const Ui::Point pivot(ox + kViewW / 2, oy + kViewH * 2 / 3);
        sheet.draw(pivot, bodyImage(obj, spriteIndex, yaw));

        const auto v = Math::Trigonometry::computeXYVector(256, yaw);
        const float ux = v.x / 256.0f;
        const float uy = v.y / 256.0f;
        const float facing = (ux + uy) * 0.70710678f;
        const auto& body = model.bodies[spriteIndex];
        const auto plot = [&](const LampPoint& p, float dir, uint8_t colour) {
            const float f = p.forward * dir;
            const float s = p.side * dir;
            const float wx = ux * f - uy * s;
            const float wy = uy * f + ux * s;
            drawLampMarker(sheet, pivot.x + static_cast<int>(std::lround(wy - wx)), pivot.y + static_cast<int>(std::lround((wx + wy) / 2.0f - p.up)), colour);
        };
        LampPoint pts[5];
        if (facing > -kSideOn)
        {
            const int n = lampPoints(model.layout, body.nose, true, pts);
            for (int i = 0; i < n; i++)
            {
                plot(pts[i], 1.0f, Colours::getShade(Colour::white, 9));
            }
        }
        if (facing < kSideOn)
        {
            const int n = lampPoints(model.layout, body.back, false, pts);
            for (int i = 0; i < n; i++)
            {
                plot(pts[i], -1.0f, Colours::getShade(Colour::red, 9));
            }
        }
    }

    struct SheetWriter
    {
        fs::path folder;
        int sheetNo = 0;
        int inSheet = 0;
        Canvas sheet{ kViewW * kViews, kTileH * kModelsPerSheet, Colours::getShade(Colour::grey, 3) };
        std::string index;

        void flush()
        {
            if (inSheet == 0)
            {
                return;
            }
            Ui::saveRenderTargetTo(sheet.rt, (folder / fmt::format("sheet_{:02}.png", sheetNo)).u8string());
            sheetNo++;
            inSheet = 0;
            std::fill(sheet.bits.begin(), sheet.bits.end(), Colours::getShade(Colour::grey, 3));
        }

        void add(const VehicleObject& obj, std::string_view name, const Model& model)
        {
            // The first body is the one that leads a train or carries the head lamps.
            const uint8_t first = obj.carComponents[0].bodySpriteInd == SpriteIndex::null ? 0 : (obj.carComponents[0].bodySpriteInd & ~SpriteIndex::isReversed);
            const int oy = inSheet * kTileH;
            auto& ctx = Gfx::getDrawingEngine().getDrawingContext();
            ctx.pushRenderTarget(sheet.rt);
            Gfx::TextRenderer tr(ctx);
            tr.drawString(Ui::Point(2, oy + 1), AdvancedColour(Colour::white).outline(),
                fmt::format("{}  ({})", name, layoutName(model.layout)).c_str());
            ctx.popRenderTarget();
            // Front three-quarter both ways, then the back both ways.
            drawView(sheet, 0 * kViewW, oy + kLabelH, obj, first, model, -2, 1);
            drawView(sheet, 1 * kViewW, oy + kLabelH, obj, first, model, 2, 1);
            drawView(sheet, 2 * kViewW, oy + kLabelH, obj, first, model, 2, -1);
            drawView(sheet, 3 * kViewW, oy + kLabelH, obj, first, model, -2, -1);
            index += fmt::format("sheet_{:02}.png row {:2}: {}\n", sheetNo, inSheet, name);
            if (++inSheet == kModelsPerSheet)
            {
                flush();
            }
        }
    };

    static std::string fmtEnd(const End& e)
    {
        return fmt::format("[{:.1f}, {:.1f}, {:.1f}, {:.1f}]", e.reach, e.side, e.low, e.top);
    }

    static void runOverAllModels(bool calibrate)
    {
        const auto folder = Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "lampcheck";
        Environment::autoCreateDirectory(folder);
        SheetWriter sheets;
        sheets.folder = folder;
        if (const char* d = std::getenv("OPENLOCO_LAMPDUMP"); d != nullptr)
        {
            _dumpName = d;
            _dumpFolder = folder;
        }
        std::string yml = "# Lamp positions per vehicle model (v4.13 beta 4). Generated by --lampcalibrate from the\n"
                          "# models' own pictures, then corrected by hand where needed.\n"
                          "# Per body picture: nose = the end the picture points to, back = the other end.\n"
                          "# [reach, side, low, top]: pivot to the lamps along the car, half the distance between\n"
                          "# two lamps, height of the low lamps, height of a top lamp. World units (a tile is 32;\n"
                          "# one unit of height is one pixel at the closest zoom).\n"
                          "# layout: single (one big lamp on top), pair, triangle (pair + top), quad, none.\n"
                          "# The game reads this file again when it changes.\n\n";
        int count = 0;
        if (!calibrate)
        {
            {
                std::lock_guard lock(_modelsMutex);
                _loaded = false;
            }
            find("");
        }
        for (const auto& pair : ObjectManager::getAvailableObjects(ObjectType::vehicle))
        {
            const auto& header = pair.object._header;
            if (!ObjectManager::loadTemporaryObject(header))
            {
                continue;
            }
            const auto* obj = reinterpret_cast<const VehicleObject*>(ObjectManager::getTemporaryObject());
            if (obj != nullptr && (obj->mode == TransportMode::rail || obj->mode == TransportMode::road))
            {
                const std::string name(trimmed(header.getName()));
                Model model{};
                if (calibrate)
                {
                    model = measure(*obj, name);
                    yml += fmt::format("{}:\n  layout: {}\n  bodies:\n", name, layoutName(model.layout));
                    for (int i = 0; i < kMaxBodies; i++)
                    {
                        const auto& b = model.bodies[i];
                        if (!b.nose.valid && !b.back.valid)
                        {
                            yml += "    - {}\n";
                            continue;
                        }
                        yml += fmt::format("    - nose: {}\n      back: {}\n", fmtEnd(b.nose), fmtEnd(b.back));
                    }
                }
                else if (const auto* known = find(name))
                {
                    model = *known;
                }
                sheets.add(*obj, name, model);
                count++;
            }
            ObjectManager::freeTemporaryObject();
        }
        sheets.flush();
        std::ofstream(folder / "sheets.txt") << sheets.index;
        if (calibrate)
        {
            std::ofstream(folder / "vehicle-lights.yml") << yml;
        }
        Logging::info("LAMPS: {} {} models, {} sheet(s) in {}", calibrate ? "measured" : "checked", count, sheets.sheetNo, folder.u8string());
    }

    void runCalibration()
    {
        runOverAllModels(true);
    }

    void runCheckSheets()
    {
        runOverAllModels(false);
    }
}
