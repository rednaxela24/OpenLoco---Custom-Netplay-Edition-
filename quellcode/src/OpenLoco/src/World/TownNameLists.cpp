#include "TownNameLists.h"
#include "Config.h"
#include "Localisation/Conversion.h"
#include "Localisation/StringManager.h"
#include "Logging.h"
#include <OpenLoco/Platform/Platform.h>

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
#pragma comment(lib, "user32.lib")
#endif

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace OpenLoco::Diagnostics;
namespace fs = std::filesystem;

namespace OpenLoco::TownNameLists
{
    struct BuiltinList
    {
        const char* id;
        const char* displayName; // UTF-8
        std::vector<const char*> names;
    };

    // clang-format off
    static const std::vector<BuiltinList> kBuiltinLists = {
        { "builtin:nrw", "Deutschland - Nordrhein-Westfalen", {
            "Köln", "Düsseldorf", "Dortmund", "Essen", "Duisburg", "Bochum", "Wuppertal", "Bielefeld",
            "Bonn", "Münster", "Mönchengladbach", "Gelsenkirchen", "Aachen", "Krefeld", "Oberhausen",
            "Hagen", "Hamm", "Mülheim an der Ruhr", "Leverkusen", "Solingen", "Herne", "Neuss",
            "Paderborn", "Bottrop", "Recklinghausen", "Remscheid", "Bergisch Gladbach", "Moers",
            "Siegen", "Gütersloh", "Witten", "Iserlohn", "Düren", "Ratingen", "Lünen", "Marl",
            "Velbert", "Minden", "Viersen", "Rheine", "Gladbeck", "Troisdorf", "Dorsten", "Detmold",
            "Castrop-Rauxel", "Arnsberg", "Lüdenscheid", "Bocholt", "Dinslaken", "Lippstadt",
            "Kerpen", "Herford", "Dormagen", "Grevenbroich", "Bergheim", "Wesel", "Unna",
            "Sankt Augustin", "Herten", "Hürth", "Bergkamen", "Langenfeld", "Euskirchen", "Stolberg",
            "Meerbusch", "Hilden", "Pulheim", "Willich", "Ahlen", "Menden", "Erftstadt", "Hennef",
            "Bad Salzuflen", "Frechen", "Kamen", "Wesseling", "Gronau", "Brühl", "Emsdetten", "Kleve",
            "Erkrath", "Ibbenbüren", "Mettmann", "Goch", "Heinsberg", "Soest", "Monheim am Rhein",
            "Bünde", "Rheinberg", "Haltern am See", "Oelde", "Warendorf", "Coesfeld", "Olpe",
            "Meschede", "Höxter", "Brilon", "Xanten", "Emmerich am Rhein", "Geldern", "Kempen",
            "Jülich", "Monschau", "Schleiden", "Winterberg", "Schmallenberg", "Attendorn", "Altena",
            "Gummersbach", "Wipperfürth", "Wermelskirchen", "Overath", "Siegburg", "Königswinter",
            "Bad Honnef", "Rheinbach", "Meckenheim", "Zülpich", "Mechernich", "Bad Münstereifel",
            "Lemgo", "Bad Oeynhausen", "Löhne", "Porta Westfalica", "Lübbecke", "Espelkamp",
            "Rheda-Wiedenbrück", "Harsewinkel", "Steinfurt", "Greven", "Lengerich", "Borken",
            "Dülmen", "Beckum", "Werl", "Schwerte", "Hattingen", "Sprockhövel", "Gevelsberg",
            "Schwelm", "Ennepetal", "Plettenberg", "Hemer", "Sundern", "Warstein", "Bad Driburg",
            "Brakel", "Warburg", "Büren", "Salzkotten", "Delbrück", "Verl", "Halle (Westf.)",
            "Werther", "Enger", "Spenge", "Vlotho", "Blomberg", "Horn-Bad Meinberg", "Lage",
            "Oerlinghausen", "Selm", "Werne", "Datteln", "Waltrop", "Oer-Erkenschwick", "Voerde",
            "Hünxe", "Kamp-Lintfort", "Neukirchen-Vluyn", "Tönisvorst", "Nettetal", "Brüggen",
            "Erkelenz", "Hückelhoven", "Geilenkirchen", "Übach-Palenberg", "Herzogenrath",
            "Alsdorf", "Würselen", "Eschweiler", "Simmerath", "Nideggen", "Linnich", "Bedburg",
            "Elsdorf", "Jüchen", "Korschenbroich", "Kaarst", "Haan", "Wülfrath", "Heiligenhaus",
            "Burscheid", "Leichlingen", "Rösrath", "Lohmar", "Much", "Eitorf", "Windeck",
        } },
        { "builtin:de", "Deutschland - Großstädte", {
            "Berlin", "Hamburg", "München", "Köln", "Frankfurt am Main", "Stuttgart", "Düsseldorf",
            "Leipzig", "Dortmund", "Essen", "Bremen", "Dresden", "Hannover", "Nürnberg", "Duisburg",
            "Bochum", "Wuppertal", "Bielefeld", "Bonn", "Münster", "Mannheim", "Karlsruhe",
            "Augsburg", "Wiesbaden", "Mönchengladbach", "Gelsenkirchen", "Aachen", "Braunschweig",
            "Kiel", "Chemnitz", "Halle (Saale)", "Magdeburg", "Freiburg", "Krefeld", "Mainz",
            "Lübeck", "Erfurt", "Oberhausen", "Rostock", "Kassel", "Hagen", "Potsdam", "Saarbrücken",
            "Hamm", "Ludwigshafen", "Oldenburg", "Mülheim an der Ruhr", "Osnabrück", "Leverkusen",
            "Heidelberg", "Darmstadt", "Solingen", "Regensburg", "Herne", "Paderborn", "Neuss",
            "Ingolstadt", "Offenbach", "Fürth", "Ulm", "Heilbronn", "Pforzheim", "Würzburg",
            "Wolfsburg", "Göttingen", "Bottrop", "Reutlingen", "Erlangen", "Bremerhaven", "Koblenz",
            "Bergisch Gladbach", "Remscheid", "Trier", "Recklinghausen", "Jena", "Moers",
            "Salzgitter", "Siegen", "Gütersloh", "Hildesheim", "Hanau", "Kaiserslautern", "Cottbus",
            "Schwerin", "Zwickau", "Görlitz", "Flensburg", "Konstanz", "Passau", "Bamberg",
            "Bayreuth", "Weimar", "Lüneburg", "Celle", "Stralsund", "Wismar", "Fulda", "Gießen",
            "Marburg", "Landshut", "Rosenheim", "Kempten", "Plauen", "Dessau",
        } },
    };
    // clang-format on

    static constexpr const char* kBuiltinPrefix = "builtin:";

    static fs::path listFolder()
    {
        return Platform::getUserDirectory() / "townlists";
    }

    static std::string trim(std::string s)
    {
        const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        // UTF-8 byte order mark, as Notepad writes it.
        if (s.rfind("\xEF\xBB\xBF", 0) == 0)
        {
            s.erase(0, 3);
        }
        return s;
    }

    struct ParsedList
    {
        std::string displayName; // UTF-8
        std::vector<std::string> names; // UTF-8
    };

    static void addYamlName(const YAML::Node& node, std::vector<std::string>& out)
    {
        if (node.IsScalar())
        {
            out.push_back(trim(node.as<std::string>()));
        }
        else if (node.IsMap() && node["name"])
        {
            out.push_back(trim(node["name"].as<std::string>()));
        }
    }

    // Accepted layouts, all UTF-8:
    //   ["Köln", "Bonn", ...]
    //   { "name": "NRW", "towns": ["Köln", ...] }     (also "staedte", "städte", "cities")
    //   plain text, one name per line, '#' starts a comment line
    static bool parseFile(const fs::path& path, ParsedList& result, std::string& why)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            why = "cannot open file";
            return false;
        }
        std::stringstream buffer;
        buffer << stream.rdbuf();
        const std::string content = buffer.str();

        result.displayName = path.stem().u8string();
        result.names.clear();

        auto ext = path.extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (ext == ".txt")
        {
            std::istringstream lines(content);
            std::string line;
            while (std::getline(lines, line))
            {
                line = trim(line);
                if (!line.empty() && line[0] != '#')
                {
                    result.names.push_back(line);
                }
            }
        }
        else
        {
            try
            {
                std::string text = content;
                if (text.rfind("\xEF\xBB\xBF", 0) == 0)
                {
                    text.erase(0, 3);
                }
                const auto root = YAML::Load(text);
                YAML::Node towns;
                if (root.IsSequence())
                {
                    towns = root;
                }
                else if (root.IsMap())
                {
                    if (root["name"] && root["name"].IsScalar())
                    {
                        result.displayName = trim(root["name"].as<std::string>());
                    }
                    for (const char* key : { "towns", "staedte", "städte", "Städte", "cities", "names" })
                    {
                        if (root[key] && root[key].IsSequence())
                        {
                            towns = root[key];
                            break;
                        }
                    }
                }
                if (!towns || !towns.IsSequence())
                {
                    why = "no list of towns found (expected [\"A\", \"B\"] or {\"towns\": [...]})";
                    return false;
                }
                for (const auto& entry : towns)
                {
                    addYamlName(entry, result.names);
                }
            }
            catch (const std::exception& e)
            {
                why = std::string("not valid JSON: ") + e.what();
                return false;
            }
        }

        // Drop empties, names the game cannot store and duplicates; keep the order.
        std::vector<std::string> cleaned;
        size_t tooLong = 0;
        for (auto& name : result.names)
        {
            if (name.empty())
            {
                continue;
            }
            if (Localisation::convertUnicodeToLoco(name).size() >= StringManager::kUserStringSize)
            {
                tooLong++;
                continue;
            }
            if (std::find(cleaned.begin(), cleaned.end(), name) == cleaned.end())
            {
                cleaned.push_back(name);
            }
        }
        if (tooLong > 0)
        {
            Logging::info("TOWN-LIST: {} name(s) in '{}' longer than {} characters skipped", tooLong, path.u8string(), StringManager::kUserStringSize - 1);
        }
        result.names = std::move(cleaned);
        if (result.names.empty())
        {
            why = "the list contains no usable town names";
            return false;
        }
        if (result.displayName.empty())
        {
            result.displayName = path.stem().u8string();
        }
        return true;
    }

    std::vector<Entry> list()
    {
        std::vector<Entry> entries;
        entries.push_back({ "", "" }); // drawn with StringIds::town_names_random
        for (const auto& builtin : kBuiltinLists)
        {
            entries.push_back({ builtin.id, Localisation::convertUnicodeToLoco(builtin.displayName) });
        }

        std::error_code ec;
        if (fs::is_directory(listFolder(), ec))
        {
            std::vector<Entry> files;
            for (const auto& file : fs::directory_iterator(listFolder(), ec))
            {
                if (!file.is_regular_file())
                {
                    continue;
                }
                auto ext = file.path().extension().u8string();
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (ext != ".json" && ext != ".txt" && ext != ".yml" && ext != ".yaml")
                {
                    continue;
                }
                files.push_back({ file.path().filename().u8string(), Localisation::convertUnicodeToLoco(file.path().stem().u8string()) });
            }
            std::sort(files.begin(), files.end(), [](const Entry& a, const Entry& b) { return a.displayName < b.displayName; });
            entries.insert(entries.end(), files.begin(), files.end());
        }
        return entries;
    }

    static std::string _cachedId = "\x01"; // never a real id: forces the first load
    static std::vector<std::string> _cachedNames;
    static std::string _cachedDisplayName;

    const std::string& selectedId()
    {
        return Config::get().townNameList;
    }

    void select(const std::string& id)
    {
        Config::get().townNameList = id;
        Config::write();
    }

    static void loadList(const std::string& id, std::vector<std::string>& names, std::string& displayName);

    static void ensureLoaded()
    {
        const auto& id = selectedId();
        if (id == _cachedId)
        {
            return;
        }
        _cachedId = id;
        loadList(id, _cachedNames, _cachedDisplayName);
    }

    std::vector<std::string> loadNames(const std::string& id)
    {
        std::vector<std::string> names;
        std::string displayName;
        loadList(id, names, displayName);
        return names;
    }

    static void loadList(const std::string& id, std::vector<std::string>& names, std::string& displayName)
    {
        names.clear();
        displayName.clear();
        if (id.empty())
        {
            return;
        }

        if (id.rfind(kBuiltinPrefix, 0) == 0)
        {
            for (const auto& builtin : kBuiltinLists)
            {
                if (id == builtin.id)
                {
                    displayName = Localisation::convertUnicodeToLoco(builtin.displayName);
                    for (auto* name : builtin.names)
                    {
                        names.push_back(Localisation::convertUnicodeToLoco(name));
                    }
                }
            }
        }
        else
        {
            ParsedList parsed;
            std::string why;
            if (parseFile(listFolder() / fs::u8path(id), parsed, why))
            {
                displayName = Localisation::convertUnicodeToLoco(parsed.displayName);
                for (auto& name : parsed.names)
                {
                    names.push_back(Localisation::convertUnicodeToLoco(name));
                }
            }
            else
            {
                Logging::error("TOWN-LIST: '{}' unusable ({}), falling back to generated names", id, why);
            }
        }
        if (!names.empty())
        {
            Logging::info("TOWN-LIST: using '{}' with {} town names", id, names.size());
        }
    }

    std::string selectedDisplayName()
    {
        ensureLoaded();
        if (!_cachedDisplayName.empty())
        {
            return _cachedDisplayName;
        }
        // Unreadable file: still show which one is selected.
        return Localisation::convertUnicodeToLoco(fs::u8path(selectedId()).stem().u8string());
    }

    const std::vector<std::string>& selectedNames()
    {
        ensureLoaded();
        return _cachedNames;
    }

#ifdef _WIN32
    static fs::path pickFile()
    {
        std::vector<wchar_t> buffer(4096, L'\0');
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        // No owner: in exclusive fullscreen the game minimises when the dialog takes the focus,
        // and an owned dialog would be hidden along with it (same as the music import).
        // Blocking is fine here - this only runs in the scenario editor, never in a network game.
        ofn.hwndOwner = nullptr;
        ofn.lpstrFilter = L"Städteliste (*.json;*.txt)\0*.json;*.txt;*.yml;*.yaml\0Alle Dateien (*.*)\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(buffer.size());
        ofn.lpstrTitle = L"Städteliste importieren";
        ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&ofn))
        {
            return {};
        }
        return fs::path(buffer.data());
    }
#else
    static fs::path pickFile()
    {
        Logging::info("TOWN-LIST: import dialog only on Windows - copy the file into {}", listFolder().u8string());
        return {};
    }
#endif

    ImportResult importWithDialog()
    {
        ImportResult result{};
        const auto source = pickFile();
        if (source.empty())
        {
            result.cancelled = true;
            return result;
        }

        ParsedList parsed;
        std::string why;
        if (!parseFile(source, parsed, why))
        {
            Logging::error("TOWN-LIST: import of '{}' failed: {}", source.u8string(), why);
            return result;
        }

        std::error_code ec;
        fs::create_directories(listFolder(), ec);
        const auto target = listFolder() / source.filename();
        if (!fs::equivalent(source, target, ec))
        {
            fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
            if (ec)
            {
                Logging::error("TOWN-LIST: cannot copy '{}' to '{}': {}", source.u8string(), target.u8string(), ec.message());
                return result;
            }
        }

        Logging::info("TOWN-LIST: imported '{}' ({} town names) as '{}'", source.u8string(), parsed.names.size(), target.u8string());
        _cachedId = "\x01"; // same file name may now hold different content
        select(target.filename().u8string());
        result.ok = true;
        result.count = parsed.names.size();
        return result;
    }
}
