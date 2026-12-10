#pragma once

// v4.13 beta 5 (experimental, a developer tool): --lamptrack builds a test layout for the
// vehicle lights into the loaded save - one small loop of matching track or road per vehicle
// model that has an engine (locomotives, multiple units, buses, trams, trucks), each with its
// vehicle running round it - and saves the result as "Lichter-Teststrecke.SV5" in the save
// folder. The loaded save itself is not overwritten.
namespace OpenLoco::LampTrack
{
    // Called every frame from Showcase::update; does its work once the game has settled.
    void update();
}
