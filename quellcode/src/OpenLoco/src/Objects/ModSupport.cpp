#include "ModSupport.h"
#include "Environment.h"
#include "Logging.h"
#include "ObjectIndex.h"
#include "ObjectManager.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h must come first
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#endif

#include <filesystem>
#include <string>
#include <vector>

using namespace OpenLoco::Diagnostics;
namespace fs = std::filesystem;

namespace OpenLoco::ModSupport
{
    static std::vector<ObjectManager::ObjIndexPair> installedVehicleMods()
    {
        std::vector<ObjectManager::ObjIndexPair> mods;
        for (auto& pair : ObjectManager::getAvailableObjects(ObjectType::vehicle))
        {
            if (!pair.object._header.isVanilla())
            {
                mods.push_back(std::move(pair));
            }
        }
        return mods;
    }

    size_t countInstalledVehicleMods()
    {
        return installedVehicleMods().size();
    }

    size_t addInstalledVehicleMods()
    {
        const auto mods = installedVehicleMods();
        if (mods.empty())
        {
            Logging::info("MOD-LOAD: 'use mods' is on, but no custom vehicles are installed in {}", Environment::getPath(Environment::PathId::customObjects).u8string());
            return 0;
        }

        // Same steps as closing the in-game object selection window, minus the window: start
        // from what the scenario has loaded, add the mods (with their dependencies), load.
        auto& selection = ObjectManager::prepareSelectionList(true);
        size_t added = 0;
        size_t already = 0;
        size_t skipped = 0;
        for (const auto& mod : mods)
        {
            if ((selection.objectFlags[mod.index] & ObjectManager::SelectedObjectsFlags::selected) != ObjectManager::SelectedObjectsFlags::none)
            {
                already++;
                continue;
            }
            if (selection.selectObject(ObjectManager::SelectObjectModes::defaultSelect, mod.object._header))
            {
                added++;
            }
            else
            {
                // Object limit reached or a dependency is missing.
                skipped++;
                Logging::info("MOD-LOAD: '{}' not added (object limit or missing dependency)", mod.object._name);
            }
        }

        if (added > 0)
        {
            ObjectManager::unloadUnselectedSelectionListObjects(selection.objectFlags);
            ObjectManager::loadSelectionListObjects(selection.objectFlags);
            ObjectManager::reloadAll();
            ObjectManager::freeTemporaryObject();
        }
        ObjectManager::freeSelectionList();

        Logging::info("MOD-LOAD: {} custom vehicle(s) added to the scenario, {} were already in it, {} skipped", added, already, skipped);
        return added;
    }

#ifdef _WIN32
    static std::vector<fs::path> pickFiles()
    {
        std::vector<wchar_t> buffer(64 * 1024, L'\0');
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        // No owner: in exclusive fullscreen the game minimises when the dialog takes the
        // focus, and an owned dialog would be hidden along with it (see MusicImport.cpp).
        ofn.hwndOwner = nullptr;
        ofn.lpstrFilter = L"Locomotion-Objekte (*.dat)\0*.dat\0Alle Dateien (*.*)\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(buffer.size());
        ofn.lpstrTitle = L"Fahrzeug-Mods importieren";
        ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ENABLESIZING;
        if (!GetOpenFileNameW(&ofn))
        {
            return {};
        }

        // One file: its full path. Several: the folder, then each name, '\0' separated.
        std::vector<std::wstring> parts;
        for (const wchar_t* p = buffer.data(); *p != L'\0'; p += wcslen(p) + 1)
        {
            parts.emplace_back(p);
        }
        std::vector<fs::path> files;
        if (parts.size() == 1)
        {
            files.emplace_back(parts[0]);
        }
        else
        {
            for (size_t i = 1; i < parts.size(); ++i)
            {
                files.push_back(fs::path(parts[0]) / parts[i]);
            }
        }
        return files;
    }
#else
    static std::vector<fs::path> pickFiles()
    {
        Logging::info("MOD-IMPORT: only available on Windows - copy .DAT files into {}", Environment::getPath(Environment::PathId::customObjects).u8string());
        return {};
    }
#endif

    ImportResult importWithDialog()
    {
        ImportResult result{};
        const auto files = pickFiles();
        if (files.empty())
        {
            result.cancelled = true;
            return result;
        }

        const auto folder = Environment::getPath(Environment::PathId::customObjects);
        std::error_code ec;
        fs::create_directories(folder, ec);

        const auto before = ObjectManager::getNumInstalledObjects();
        for (const auto& source : files)
        {
            const auto target = folder / source.filename();
            std::error_code copyError;
            if (fs::equivalent(source, target, copyError))
            {
                result.copied++; // already in the mod folder
                continue;
            }
            copyError.clear();
            fs::copy_file(source, target, fs::copy_options::overwrite_existing, copyError);
            if (copyError)
            {
                result.failed++;
                Logging::error("MOD-IMPORT: '{}' could not be copied: {}", source.u8string(), copyError.message());
                continue;
            }
            result.copied++;
            Logging::info("MOD-IMPORT: '{}' -> '{}'", source.u8string(), target.u8string());
        }

        // Re-index so the new objects show up; files that are not valid objects are ignored
        // by the index and simply do not count.
        ObjectManager::loadIndex();
        const auto after = ObjectManager::getNumInstalledObjects();
        result.newObjects = after > before ? after - before : 0;
        Logging::info("MOD-IMPORT: {} file(s) copied, {} new object(s) in the index, {} custom vehicle(s) installed now", result.copied, result.newObjects, countInstalledVehicleMods());
        return result;
    }
}
