// port/net (port/docs/netcode.md, "Running"): see maps.hpp.
#include "maps.hpp"
#include "cmdline.hpp"
#include "core/map_players.hpp"
#include "core/player_limit.hpp"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
std::string GameFolder()
{
    char* dir = SDL_GetCurrentDirectory();
    const std::string s = dir ? dir : "the game folder";
    SDL_free(dir);
    return s;
}

// The PLAYER_PEDs of data/<scr> (-1: unreadable)
int ScriptPlayerPeds(const std::string& scr)
{
    FILE* f = fopen(("data/" + scr).c_str(), "rb"); // the port's: whatever the case, as the game opens it
    if (!f)
    {
        return -1;
    }
    std::vector<uint8_t> data(6000 * 2 + 65536);
    const size_t n = fread(data.data(), 1, data.size(), f);
    fclose(f);
    return net::ScriptPlayerPeds(data.data(), n);
}

// data/<name>.mmp's files into <g> ([MapFiles] GMPFile, STYFile, SCRFile) and the players it is made for into <players>
// (net::MapPlayers); false: no such map (printed if <required>), one of its files missing, names a client would refuse
// (net::BareFileName) or a script without players, printed
bool ReadMmp(const std::string& name, net::engine::NetworkGame& g, bool required, int* players)
{
    if (!net::BareFileName(name, ""))
    {
        fprintf(stderr, "net: %s: a map's name is letters, digits, - and _ (at most %u)\n", name.c_str(), (unsigned)net::kMaxFileName);
        return false;
    }
    FILE* f = fopen(("data/" + name + ".mmp").c_str(), "r");
    if (!f)
    {
        if (required)
        {
            fprintf(stderr, "net: no map data/%s.mmp in %s\n", name.c_str(), GameFolder().c_str());
        }
        return false;
    }
    char line[512];
    int playerCount = 0;
    while (fgets(line, sizeof(line), f))
    {
        char key[64], value[260];
        if (sscanf(line, " %63[^= ] = %259[^\r\n]", key, value) == 2)
        {
            for (size_t n = strlen(value); n && isspace((unsigned char)value[n - 1]); n--)
            {
                value[n - 1] = 0; // "redneck_arena.gmp "
            }
            if (!strcmp(key, "PlayerCount"))
            {
                playerCount = atoi(value);
            }
            else if (!strcmp(key, "GMPFile"))
            {
                g.gmp = value;
            }
            else if (!strcmp(key, "STYFile"))
            {
                g.sty = value;
            }
            else if (!strcmp(key, "SCRFile"))
            {
                g.scr = value;
            }
        }
    }
    fclose(f);
    if (g.gmp.empty() || g.sty.empty() || g.scr.empty())
    {
        fprintf(stderr, "net: data/%s.mmp in %s: no GMPFile, STYFile or SCRFile\n", name.c_str(), GameFolder().c_str());
        return false;
    }
    const std::string bad = net::BadMapName(name, g.gmp, g.sty, g.scr);
    if (!bad.empty())
    {
        fprintf(stderr, "net: data/%s.mmp: its %s file isn't a plain file name in data/ (letters, digits, - and _, at most %u, and its extension)\n",
                name.c_str(), bad.c_str(), (unsigned)net::kMaxFileName);
        return false;
    }
    bool found = true;
    for (const std::string* file : {&g.gmp, &g.sty, &g.scr})
    {
        FILE* data = fopen(("data/" + *file).c_str(), "rb"); // the port's: whatever the case, as the game opens it
        if (data)
        {
            fclose(data);
        }
        else
        {
            fprintf(stderr, "net: data/%s.mmp's data/%s isn't in %s\n", name.c_str(), file->c_str(), GameFolder().c_str());
            found = false;
        }
    }
    if (!found)
    {
        return false;
    }
    const int peds = ScriptPlayerPeds(g.scr);
    *players = net::MapPlayers(peds, playerCount);
    if (*players < 1)
    {
        fprintf(stderr, "net: data/%s.mmp's script data/%s %s\n", name.c_str(), g.scr.c_str(), peds < 0 ? "isn't a script" : "has no PLAYER_PED");
        return false;
    }
    return true;
}

// Every playable map of data/, once each (net::OneOfEachMap), by name
std::vector<net::MapFiles> DataMaps()
{
    std::vector<net::MapFiles> all;
    std::vector<net::MapChoice> choices;
    int count = 0;
    char** files = SDL_GlobDirectory("data", "*.mmp", SDL_GLOB_CASEINSENSITIVE, &count);
    for (int i = 0; files && i < count; i++)
    {
        const std::string name = std::string(files[i]).substr(0, strlen(files[i]) - 4);
        net::engine::NetworkGame g;
        int players = 0;
        if (ReadMmp(name, g, false, &players) && net::Playable(name, g.gmp, "left out"))
        {
            all.push_back(net::MapFiles{name, g.gmp, g.sty, g.scr, players});
            choices.push_back(net::MapChoice{name, g.gmp, g.sty, players});
        }
    }
    SDL_free(files);
    std::vector<net::MapFiles> maps;
    for (size_t i : net::OneOfEachMap(choices))
    {
        maps.push_back(all[i]);
    }
    return maps;
}
} // namespace

bool net::Playable(const std::string& name, const std::string& gmp, const char* then)
{
    FILE* f = fopen(("data/" + gmp).c_str(), "rb"); // the port's: whatever the case, as the game opens it
    std::vector<uint8_t> data;
    if (f)
    {
        std::vector<uint8_t> buffer(1 << 16);
        size_t n;
        while ((n = fread(buffer.data(), 1, buffer.size(), f)) > 0)
        {
            data.insert(data.end(), buffer.begin(), buffer.begin() + n);
        }
        fclose(f);
    }
    const int zones = net::GmpRestartZones(data.data(), data.size());
    if (zones > 0)
    {
        return true;
    }
    if (then)
    {
        fprintf(stderr, "net: warning: %s (data/%s) %s, not playable: %s\n", name.c_str(), gmp.c_str(),
                zones < 0 ? "isn't a map" : "has no restart zone", then);
    }
    return false;
}

int net::MapOwnPlayers(const std::string& name)
{
    engine::NetworkGame g;
    int players = 0;
    return ReadMmp(name, g, false, &players) ? players : 0;
}

std::string net::MapTitle(const std::string& name)
{
    if (!BareFileName(name, ""))
    {
        return name;
    }
    FILE* f = fopen(("data/" + name + ".mmp").c_str(), "r");
    if (!f)
    {
        return name;
    }
    std::string title;
    char line[512];
    while (fgets(line, sizeof(line), f) && title.empty())
    {
        char key[64], value[260];
        if (sscanf(line, " %63[^= ] = %259[^\r\n]", key, value) == 2 && !strcmp(key, "Description"))
        {
            title = value;
        }
    }
    fclose(f);
    while (!title.empty() && isspace((unsigned char)title.back()))
    {
        title.pop_back();
    }
    // " 6player", " 3Player", " 10player", " 4 player"
    std::string lower = title;
    for (char& c : lower)
    {
        c = (char)tolower((unsigned char)c);
    }
    if (lower.size() > 6 && lower.compare(lower.size() - 6, 6, "player") == 0)
    {
        size_t end = lower.size() - 6;
        end -= end && lower[end - 1] == ' ';
        size_t start = end;
        while (start && isdigit((unsigned char)lower[start - 1]))
        {
            start--;
        }
        if (start < end && start && lower[start - 1] == ' ')
        {
            title.erase(start - 1);
        }
    }
    return title.empty() ? name : title;
}

bool net::SetUpMaps(const std::string& firstMap, const std::string& maps, ServerConfig& sc)
{
    std::string map = firstMap;
    // The rotation: each a map's files, the first played first
    for (const std::string& name : maps.empty() ? std::vector<std::string>() : SplitCommas(maps))
    {
        engine::NetworkGame files;
        int players = 0;
        if (!ReadMmp(name, files, true, &players))
        {
            return false;
        }
        if (Playable(name, files.gmp, "left out of the rotation"))
        {
            sc.maps.push_back(MapFiles{name, files.gmp, files.sty, files.scr, players});
        }
    }
    if (!maps.empty() && sc.maps.empty())
    {
        fprintf(stderr, "net: --maps %s: no map there is playable\n", maps.c_str());
        return false;
    }
    // Neither --maps nor --map: every map there is, in turn
    if (maps.empty() && map.empty())
    {
        sc.maps = DataMaps();
        if (sc.maps.empty())
        {
            fprintf(stderr, "net: no playable map (data/*.mmp) in %s\n", GameFolder().c_str());
            return false;
        }
    }
    if (!sc.maps.empty())
    {
        map = sc.maps[0].name;
    }
    const int asked = sc.game.players;
    int firstPlayers = 0;
    if (!ReadMmp(map, sc.game, true, &firstPlayers) || !Playable(map, sc.game.gmp, "the server can't play it"))
    {
        return false;
    }
    // What a vote chooses from: the rotation, else every map there is
    sc.voteMaps = sc.maps.size() < 2 ? DataMaps() : sc.maps;
    // By name, else by script (Mini City's .mmp files share one, each its own player count)
    sc.currentMap = -1;
    for (size_t m = 0; m < sc.voteMaps.size(); m++)
    {
        sc.currentMap = sc.currentMap < 0 && sc.voteMaps[m].scr == sc.game.scr ? (int)m : sc.currentMap;
    }
    for (size_t m = 0; m < sc.voteMaps.size(); m++)
    {
        sc.currentMap = SDL_strcasecmp(sc.voteMaps[m].name.c_str(), map.c_str()) == 0 ? (int)m : sc.currentMap;
    }
    if (sc.currentMap < 0) // a map of its own: in the list too
    {
        sc.voteMaps.insert(sc.voteMaps.begin(), MapFiles{map, sc.game.gmp, sc.game.sty, sc.game.scr, firstPlayers});
        sc.currentMap = 0;
    }
    // Every map has the server's slots: past its PLAYER_PEDs, players start at its restart zones (engine/starts.cpp)
    sc.slots = asked ? asked : kMaxPlayers;
    sc.game.players = sc.slots;
    std::string fewer;
    for (const MapFiles& m : sc.maps.empty() ? std::vector<MapFiles>{sc.voteMaps[sc.currentMap]} : sc.maps)
    {
        if (m.players < sc.slots)
        {
            fewer += (fewer.empty() ? "" : ", ") + MapTitle(m.name) + " (" + std::to_string(m.players) + ")";
        }
    }
    if (!fewer.empty())
    {
        printf("net: warning: maps made for fewer than %d players, whose scripts may leave the others out: %s\n", sc.slots, fewer.c_str());
    }
    std::string rotation;
    for (const MapFiles& m : sc.maps)
    {
        rotation += (rotation.empty() ? "" : ", ") + m.name;
    }
    if (sc.maps.size() > 1)
    {
        printf("net: maps in turn: %s\n", rotation.c_str());
    }
    return true;
}
