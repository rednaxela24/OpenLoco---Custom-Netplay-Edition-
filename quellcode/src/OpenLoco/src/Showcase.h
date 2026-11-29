#pragma once

// Multiplayer edition, tool for building new objects: openloco.exe <save.SV5> --showcase NAME
//
// Loads the save as usual, then adds the building object NAME (from the object folder, e.g. a
// self made house in %AppData%\OpenLoco\objects) to the scenario, builds every variation in
// all four rotations on free land in the middle of the view, zooms in and takes a screenshot.
// The game stays open afterwards to look around. Single player only; the log says what
// happened (SHOWCASE:).
//
// Second tool (v4.10): openloco.exe <save.SV5> --lightshot N follows the fastest moving train
// at zoom 0 and writes N frames to %AppData%\OpenLoco\lightshot\frame_NNN.png (one every
// fourth tick) - to look at the night lights on moving vehicles without touching the desktop
// (the frames come from the game's own picture). Combine with OPENLOCO_FORCE_NIGHT=8.
// LIGHTSHOT: lines in the log.
namespace OpenLoco::Showcase
{
    void update();
}
