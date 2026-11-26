#pragma once

#include <cstddef>

// Mods = custom objects (.DAT files) in <user dir>\objects. OpenLoco already reads them, but
// only the scenario editor or the cheat menu's object selection put them into a game. Players
// wanted their own trains in the regular scenarios / career, so:
//  - the scenario selection has an option "use mods": all installed custom vehicles are added
//    to the scenario when it starts, and appear in their design year like the original ones;
//  - an import button copies picked .DAT files into the mod folder.
// In a network game the host's mods travel with the world (S5 packCustomObjects), so the
// friend does not need the files.
namespace OpenLoco::ModSupport
{
    // Installed custom (non-vanilla) vehicle objects.
    size_t countInstalledVehicleMods();

    // Adds every installed custom vehicle object (plus what it depends on) to the loaded
    // objects. Called after a scenario is loaded and before it starts. Returns how many
    // vehicles were added; objects that do not fit any more (object limits) are skipped.
    size_t addInstalledVehicleMods();

    struct ImportResult
    {
        bool cancelled = false;
        size_t copied = 0;       // files copied into the mod folder
        size_t newObjects = 0;   // objects the index knows more than before
        size_t failed = 0;
    };
    // File dialog (no owner window, see MusicImport.cpp for why), copy, re-index. Blocking;
    // the button is only offered outside network games.
    ImportResult importWithDialog();
}
