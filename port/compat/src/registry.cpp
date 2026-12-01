// The registry as a text file in the game folder (gta2_registry.ini), one [key] section per key:
//   name = dword:<hex> | sz:<text> | hex:<bytes>   (read with or without the spaces around '=')
// Keys and value names ignore case, as in the Windows registry.
#include <windows.h>
#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#undef fopen

namespace
{
const char kFileName[] = "gta2_registry.ini";

struct Value
{
    DWORD mType;
    std::vector<BYTE> mData;
};

struct Key
{
    std::string mName; // as first written
    std::map<std::string, std::pair<std::string, Value>> mValues; // lower case name -> (name, value)
};

// Function-local: global constructors of the game read the registry.
std::map<std::string, Key>& Keys() // lower case path -> key
{
    static std::map<std::string, Key> sKeys;
    return sKeys;
}
bool sLoaded;
unsigned sGeneration; // port_RegistryGeneration

std::string Lower(const std::string& s)
{
    std::string r(s);
    for (char& c : r)
    {
        c = (char)tolower((unsigned char)c);
    }
    return r;
}

std::string RootName(HKEY root)
{
    if (root == HKEY_LOCAL_MACHINE)
    {
        return "HKLM";
    }
    if (root == HKEY_CURRENT_USER)
    {
        return "HKCU";
    }
    return "";
}

// Opened keys are pointers to Key; the predefined roots are not.
Key* FromHandle(HKEY h)
{
    if (!h || RootName(h) != "")
    {
        return NULL;
    }
    return reinterpret_cast<Key*>(h);
}

// While a menu is open its changes are saved as it closes: a save rewrites the file, tens of
// milliseconds on the 3DS, for each step of a setting.
bool sDeferSaves;
bool sUnsaved;
bool sReadOnly;

void Save()
{
    if (sReadOnly)
    {
        return;
    }
    if (sDeferSaves)
    {
        sUnsaved = true;
        return;
    }
    sUnsaved = false;
    FILE* f = fopen(kFileName, "w");
    if (!f)
    {
        return;
    }
    for (auto& k : Keys())
    {
        fprintf(f, "[%s]\n", k.second.mName.c_str());
        for (auto& v : k.second.mValues)
        {
            const Value& val = v.second.second;
            fprintf(f, "%s = ", v.second.first.c_str());
            if (val.mType == REG_DWORD && val.mData.size() == 4)
            {
                DWORD d;
                memcpy(&d, val.mData.data(), 4);
                fprintf(f, "dword:%08x\n", d);
            }
            else if (val.mType == REG_SZ)
            {
                fprintf(f, "sz:%s\n", reinterpret_cast<const char*>(val.mData.data()));
            }
            else
            {
                fprintf(f, "hex(%u):", val.mType);
                for (size_t i = 0; i < val.mData.size(); i++)
                {
                    fprintf(f, "%s%02x", i ? "," : "", val.mData[i]);
                }
                fprintf(f, "\n");
            }
        }
        fprintf(f, "\n");
    }
    fclose(f);
}

Key& GetKey(const std::string& path)
{
    Key& k = Keys()[Lower(path)];
    if (k.mName.empty())
    {
        k.mName = path;
    }
    return k;
}

void SetValue(Key& k, const std::string& name, DWORD type, const void* data, size_t size)
{
    sGeneration++;
    Value v;
    v.mType = type;
    v.mData.assign(static_cast<const BYTE*>(data), static_cast<const BYTE*>(data) + size);
    k.mValues[Lower(name)] = std::make_pair(name, v);
}

// What GTA2's installer writes and the game does not create itself, also in a file another program made (RecompLauncher's
// settings). True if it changed the settings.
bool SetDefaults()
{
    Key& freeloader = GetKey("HKLM\\Software\\freeloader.com\\GTA2");
    if (freeloader.mValues.count("cityinstalled"))
    {
        return false;
    }
    DWORD cities = 3;
    SetValue(freeloader, "CityInstalled", REG_DWORD, &cities, 4);
    return true;
}

// The intro on, once per profile (port_movie_default), as soon as the game has it; do_play_movie = 0
// set afterwards stays. True if it changed the settings.
bool EnableMovieOnce()
{
    Key& screen = GetKey("HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Screen");
    if (screen.mValues.count("port_movie_default") || GetFileAttributesA("data\\Movie\\intro.bik") == INVALID_FILE_ATTRIBUTES)
    {
        return false;
    }
    DWORD on = 1;
    SetValue(screen, "do_play_movie", REG_DWORD, &on, 4);
    SetValue(screen, "port_movie_default", REG_DWORD, &on, 4);
    return true;
}

// Unless the stored language has its data\<code>.gxt: the system's first one there, else English, else
// the first there. True if it changed the settings.
bool ChooseLanguage()
{
    Key& option = GetKey("HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Option");
    const auto installed = [](char code)
    {
        char path[] = "data\\?.gxt";
        path[5] = code;
        return code && strchr("efgisjr", code) && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    };
    auto it = option.mValues.find("language");
    if (it != option.mValues.end() && !it->second.second.mData.empty() && installed(it->second.second.mData[0]))
    {
        return false;
    }
    std::string order;
    if (SDL_Locale** ppLocales = SDL_GetPreferredLocales(NULL))
    {
        for (int i = 0; ppLocales[i]; i++)
        {
            for (const char* pCode : {"ene", "frf", "deg", "iti", "ess"})
            {
                if (strncmp(ppLocales[i]->language, pCode, 2) == 0)
                {
                    order += pCode[2];
                }
            }
        }
        SDL_free(ppLocales);
    }
    for (const char code : order + "efgis")
    {
        if (installed(code))
        {
            const char value[2] = {code, 0};
            SetValue(option, "language", REG_SZ, value, sizeof(value));
            return true;
        }
    }
    return false;
}

void Load()
{
    if (sLoaded)
    {
        return;
    }
    sLoaded = true;
    FILE* f = fopen(kFileName, "r");
    if (!f)
    {
        SetDefaults();
        EnableMovieOnce();
        ChooseLanguage();
        Save();
        return;
    }
    char line[4096];
    Key* pKey = NULL;
    while (fgets(line, sizeof(line), f))
    {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '[')
        {
            char* end = strrchr(line, ']');
            if (end)
            {
                *end = 0;
            }
            pKey = &GetKey(line + 1);
            continue;
        }
        char* eq = strchr(line, '=');
        if (!pKey || !eq)
        {
            continue;
        }
        const char* v = eq + 1 + strspn(eq + 1, " ");
        while (eq > line && eq[-1] == ' ')
        {
            eq--;
        }
        *eq = 0;
        const std::string name(line);
        if (strncmp(v, "dword:", 6) == 0)
        {
            DWORD d = strtoul(v + 6, NULL, 16);
            SetValue(*pKey, name, REG_DWORD, &d, 4);
        }
        else if (strncmp(v, "sz:", 3) == 0)
        {
            SetValue(*pKey, name, REG_SZ, v + 3, strlen(v + 3) + 1);
        }
        else if (strncmp(v, "hex(", 4) == 0)
        {
            char* p;
            const DWORD type = strtoul(v + 4, &p, 10);
            std::vector<BYTE> bytes;
            if (*p == ')' && p[1] == ':')
            {
                p += 2;
                while (*p)
                {
                    bytes.push_back((BYTE)strtoul(p, &p, 16));
                    if (*p == ',')
                    {
                        p++;
                    }
                }
            }
            SetValue(*pKey, name, type, bytes.data(), bytes.size());
        }
    }
    fclose(f);
    if (SetDefaults() | EnableMovieOnce() | ChooseLanguage())
    {
        Save();
    }
}

LONG Open(HKEY root, LPCSTR subKey, PHKEY pResult, bool create)
{
    Load();
    std::string path;
    if (Key* pParent = FromHandle(root))
    {
        path = pParent->mName;
    }
    else
    {
        path = RootName(root);
    }
    if (subKey && *subKey)
    {
        path += "\\";
        path += subKey;
    }
    auto it = Keys().find(Lower(path));
    if (it == Keys().end())
    {
        if (!create)
        {
            *pResult = NULL;
            return ERROR_FILE_NOT_FOUND;
        }
        *pResult = reinterpret_cast<HKEY>(&GetKey(path));
        Save();
        return ERROR_SUCCESS;
    }
    *pResult = reinterpret_cast<HKEY>(&it->second);
    return ERROR_SUCCESS;
}
void SaveUnsaved()
{
    sDeferSaves = false;
    if (sUnsaved)
    {
        Save();
    }
}
} // namespace

unsigned port_RegistryGeneration()
{
    return sGeneration;
}

void port_RegistryReadOnly()
{
    sReadOnly = true;
}

void port_FlushRegistry()
{
    if (sUnsaved)
    {
        const bool defer = sDeferSaves;
        sDeferSaves = false;
        Save();
        sDeferSaves = defer;
    }
}

void port_DeferRegistrySaves(bool defer)
{
    static bool sAtExit;
    if (defer && !sAtExit)
    {
        sAtExit = true;
        atexit(SaveUnsaved);
    }
    sDeferSaves = defer;
    if (!defer)
    {
        SaveUnsaved();
    }
}

extern "C" {

LSTATUS WINAPI RegOpenKeyExA(HKEY root, LPCSTR subKey, DWORD, REGSAM, PHKEY pResult)
{
    return Open(root, subKey, pResult, false);
}

LSTATUS WINAPI RegOpenKeyA(HKEY root, LPCSTR subKey, PHKEY pResult)
{
    return Open(root, subKey, pResult, true);
}

LSTATUS WINAPI RegCreateKeyExA(HKEY root, LPCSTR subKey, DWORD, LPSTR, DWORD, REGSAM, LPSECURITY_ATTRIBUTES, PHKEY pResult, LPDWORD pDisposition)
{
    if (pDisposition)
    {
        *pDisposition = REG_OPENED_EXISTING_KEY;
    }
    return Open(root, subKey, pResult, true);
}

LSTATUS WINAPI RegCloseKey(HKEY)
{
    return ERROR_SUCCESS;
}

LSTATUS WINAPI RegQueryValueExA(HKEY h, LPCSTR name, LPDWORD, LPDWORD pType, LPBYTE pData, LPDWORD pSize)
{
    Key* pKey = FromHandle(h);
    if (!pKey)
    {
        return ERROR_INVALID_HANDLE;
    }
    auto it = pKey->mValues.find(Lower(name ? name : ""));
    if (it == pKey->mValues.end())
    {
        return ERROR_FILE_NOT_FOUND;
    }
    const Value& v = it->second.second;
    if (pType)
    {
        *pType = v.mType;
    }
    if (pData)
    {
        if (!pSize || *pSize < v.mData.size())
        {
            if (pSize)
            {
                *pSize = (DWORD)v.mData.size();
            }
            return ERROR_MORE_DATA;
        }
        memcpy(pData, v.mData.data(), v.mData.size());
    }
    if (pSize)
    {
        *pSize = (DWORD)v.mData.size();
    }
    return ERROR_SUCCESS;
}

LSTATUS WINAPI RegSetValueExA(HKEY h, LPCSTR name, DWORD, DWORD type, const BYTE* pData, DWORD size)
{
    Key* pKey = FromHandle(h);
    if (!pKey)
    {
        return ERROR_INVALID_HANDLE;
    }
    // The game writes some values unchanged at each start, and a save rewrites the file.
    const std::map<std::string, std::pair<std::string, Value>>::const_iterator it = pKey->mValues.find(Lower(name ? name : ""));
    if (it != pKey->mValues.end() && it->second.second.mType == type && it->second.second.mData.size() == size &&
        (!size || memcmp(it->second.second.mData.data(), pData, size) == 0))
    {
        return ERROR_SUCCESS;
    }
    SetValue(*pKey, name ? name : "", type, pData, size);
    Save();
    return ERROR_SUCCESS;
}

LSTATUS WINAPI RegDeleteValueA(HKEY h, LPCSTR name)
{
    Key* pKey = FromHandle(h);
    if (!pKey || !pKey->mValues.erase(Lower(name ? name : "")))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    sGeneration++;
    Save();
    return ERROR_SUCCESS;
}

} // extern "C"
