#pragma once

#include <cstdint>

namespace OpenLoco::Ui
{
    enum class WindowType : uint8_t
    {
        main = 0,
        topToolbar = 1,
        playerInfoToolbar = 2,
        timeToolbar = 3,
        editorToolbar = 4,

        tooltip = 6,
        dropdown = 7,

        about = 9,
        // The Atari credits window is no longer used
        aboutAtari = 10,
        aboutMusic = 11,
        error = 12,
        construction = 13,
        saveGamePrompt = 14,
        terraform = 15,
        titleMenu = 16,
        titleExit = 17,
        scenarioSelect = 18,
        keyboardShortcuts = 19,
        editKeyboardShortcut = 20,
        map = 21,
        title_logo = 22,
        vehicle = 23,
        station = 24,
        dragVehiclePart = 25,
        company = 26,
        vehicleList = 27,
        buildVehicle = 28,
        stationList = 29,
        mapTooltip = 30,
        objectSelection = 31,
        townList = 32,
        town = 33,
        industry = 34,
        industryList = 35,
        news = 36,
        messages = 37,

        multiplayer = 39,
        options = 40,
        musicSelection = 41,
        companyFaceSelection = 42,
        landscapeGeneration = 43,
        // 44 was landscapeGenerationConfirm, which is no longer used
        scenarioOptions = 45,
        musicJukebox = 46,
        progressBar = 47,
        companyList = 48,
        tutorial = 49,
        confirmDisplayModePrompt = 50,
        textInput = 51,
        fileBrowserPrompt = 52,
        previewImage = 53,
        confirmationPrompt = 54,
        openLocoVersion = 55,
        titleOptions = 56,
        tileInspector = 57,
        cheats = 58,
        networkStatus = 59,
        objectLoadError = 60,

        debug = 61,
        stationPicker = 62,
        // Multiplayer edition: installed mods, opened from the title screen (ModManager.cpp).
        modManager = 63,
        // Multiplayer edition: chat history (ChatWindow.cpp).
        chat = 64,
        // Multiplayer edition: what the other player bought or sold, and the balance per player
        // (ActivityWindow.cpp).
        activityTicker = 65,
        playerBalance = 66,
        // Multiplayer edition (v4.9): routes of all own vehicles (RouteManager.cpp).
        routeManager = 67,
        // Multiplayer edition (v4.11): list and delete own songs (OwnSongs.cpp).
        ownSongs = 68,
        // Multiplayer edition: find a town, stop, industry or vehicle by name (SearchWindow.cpp).
        search = 69,

        undefined = 255
    };
}
