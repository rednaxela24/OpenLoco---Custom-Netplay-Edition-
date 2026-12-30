#pragma once

#include <string_view>

// Pictures for the trailer (30.12.2026): host and client build one railway from both ends, meet in
// the middle and send the first train over it, while each side writes what it shows to PNG files
// named after the simulation tick. The two rows of pictures can so be put side by side exactly.
// Only with OPENLOCO_FILM=<folder> on both sides; without it none of this does anything.
namespace OpenLoco::Network::Film
{
    // Once per frame, where a player's commands come from (like SelfTest::update).
    void update();

    // Lines "SELFTEST film ...", which are never shown to players.
    void onChatMessage(std::string_view message);
}
