// SDL's main library on Android (android/README.md): the setup, then the game. The setup's dialogs can't run in the
// game's global constructors there: those run while the system's loader is locked, which the dialogs' threads need.
#include "setup.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <dlfcn.h>
#include <stdlib.h>

int main(int argc, char** argv)
{
    // The app's "Import GTA2 files" shortcut (GameActivity.java): the setup's screens even with the game's data there.
    const bool forceSetup = getenv("REG2_SETUP") != NULL;
    unsetenv("REG2_SETUP");
    if (!port_PrepareGameFolder(forceSetup, false, NULL))
    {
        return 0; // the player left the setup
    }
    void* pGame = dlopen("libmain.so", RTLD_NOW | RTLD_GLOBAL);
    SDL_main_func gameMain = pGame ? reinterpret_cast<SDL_main_func>(dlsym(pGame, "SDL_main")) : NULL;
    if (!gameMain)
    {
        SDL_Log("libmain.so: %s", dlerror());
        return 1;
    }
    return gameMain(argc, argv);
}
