#pragma once

#include <cstdint>
#include <string_view>

namespace OpenLoco
{
    struct VehicleObject;
}

// v4.13 beta 4: where the lamps of each vehicle model sit. Until beta 3 one formula placed them
// for every vehicle from its length and a fixed width; on a diesel with a narrow nose they ended
// up on the corners, on a bus on the windscreen. Now every model has its own entry in
// data/vehicle-lights.yml. The entries were measured from the model's own pictures
// (--lampcalibrate) and can be corrected by hand; the file is read again when it changes.
namespace OpenLoco::VehicleLamps
{
    enum class Layout : uint8_t
    {
        single,   // one big lamp, high in the middle
        pair,     // two lamps low
        triangle, // two low, one on top
        quad,     // two pairs low
        none,
    };

    // One end of a car body picture, measured along the picture's own heading from the point
    // the picture is drawn at (the body pivot). World units: a tile is 32, one unit of height is
    // one screen pixel at the closest zoom.
    struct End
    {
        float reach = 0; // pivot to the lamps along the heading
        float side = 0;  // half the distance between a pair of lamps
        float low = 0;   // height of the low lamps above the pivot
        float top = 0;   // height of a top lamp
        bool valid = false;
    };

    // "nose" is the end the picture points to, "back" the other one. Which of them leads
    // depends on how the car is turned; the painter decides that per frame.
    struct Body
    {
        End nose;
        End back;
    };

    // The lamps of an aircraft, from the point its picture is drawn at: forward, to the side, up.
    struct Aircraft
    {
        float tipForward = 0, tipSide = 0, tipUp = 0; // wing tips
        float tailForward = 0, tailUp = 0;
        float topForward = 0, topUp = 0;   // red beacon on the fuselage
        float noseForward = 0, noseUp = 0; // landing light
        int shift = 0;                     // some originals are drawn beside their reference point (pixels)
        bool strobes = false;              // white flashes, from the jet age on
        bool valid = false;
    };

    // The destination board on the front of a bus: its middle, from the point the picture is drawn at,
    // and its size (Gfx::Hd::SignBoard).
    struct Sign
    {
        float forward = 0, up = 0;
        float width = 0, height = 0;
        bool valid = false;
    };

    constexpr int kMaxBodies = 4;

    struct Model
    {
        Layout layout = Layout::pair;
        Body bodies[kMaxBodies]{};
        Aircraft air{};
        Sign sign{};
    };

    // A lamp relative to the body pivot: along the car towards the end it sits on, to the side,
    // up. Used by the painter and by the check sheets, so both place lamps the same way.
    struct LampPoint
    {
        float forward;
        float side;
        float up;
        bool big;
    };

    // Head lamps by layout, tail lamps always a pair. Returns how many were written (max 5).
    int lampPoints(Layout layout, const End& end, bool head, LampPoint out[5]);

    // Seen from the side both ends of a car are just visible: one yaw step (64 per turn) either
    // way of side-on shows both head and tail lamps, beyond it only the end facing the camera.
    constexpr float kSideOn = 0.1f;

    const char* layoutName(Layout layout);

    // The entry for a vehicle object (name as in its header, trailing blanks ignored), or
    // nullptr: then the painter falls back to the old formula.
    const Model* find(std::string_view objectName);

    // The layout chosen for an object before the file existed (by name, then by age).
    Layout defaultLayout(std::string_view objectName, uint16_t designed, bool isRail);

    // --lampcalibrate: measure every installed rail and road vehicle, write
    // %AppData%\OpenLoco\lampcheck\vehicle-lights.yml and check sheets next to it.
    // Returns once everything is written.
    void runCalibration();

    // --lampcheck: only the check sheets, from the current data/vehicle-lights.yml.
    void runCheckSheets();
}
