#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Town name lists for landscape generation. Instead of the syllable generator of the town
// names object, towns of a newly generated map can be named after real places - a built-in
// list (e.g. North Rhine-Westphalia) or a JSON/text file the player imported.
//
// Only ever used while generating a map, i.e. before a network game exists: the names end up
// in the save as ordinary user strings, so a joining client gets them with the world and
// nobody else needs the list file.
namespace OpenLoco::TownNameLists
{
    struct Entry
    {
        std::string id;          // "" (generator), "builtin:<x>" or a file name in townlists\.
        std::string displayName; // Loco encoding, ready for drawing.
    };

    // First entry is always the original generator.
    std::vector<Entry> list();

    const std::string& selectedId();
    void select(const std::string& id);
    std::string selectedDisplayName();

    // Loco-encoded names of the selected list; empty for the original generator or when the
    // file could not be read. Cached until the selection changes.
    const std::vector<std::string>& selectedNames();

    // Loco-encoded names of any list by id (uncached), e.g. the one picked for scenarios.
    std::vector<std::string> loadNames(const std::string& id);

    struct ImportResult
    {
        bool cancelled = false;
        bool ok = false;
        size_t count = 0;
    };
    // File dialog, validation, copy into <user dir>\townlists and selection of the new list.
    ImportResult importWithDialog();
}
