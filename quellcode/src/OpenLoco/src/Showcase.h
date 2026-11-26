#pragma once

// Multiplayer edition, tool for building new objects: openloco.exe <save.SV5> --showcase NAME
//
// Loads the save as usual, then adds the building object NAME (from the object folder, e.g. a
// self made house in %AppData%\OpenLoco\objects) to the scenario, builds every variation in
// all four rotations on free land in the middle of the view, zooms in and takes a screenshot.
// The game stays open afterwards to look around. Single player only; the log says what
// happened (SHOWCASE:).
namespace OpenLoco::Showcase
{
    void update();
}
