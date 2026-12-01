// SDL's main library on Android (android/README.md): the setup, then the game. The setup's dialogs can't run in the
// game's global constructors there: those run while the system's loader is locked, which the dialogs' threads need.
#include "setup.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

namespace
{
int sLogPipe[2];

void* PumpLog(void*)
{
    FILE* pIn = fdopen(sLogPipe[0], "r");
    char line[1024];
    while (pIn && fgets(line, sizeof(line), pIn))
    {
        __android_log_write(ANDROID_LOG_INFO, "reG2", line);
    }
    return NULL;
}

// stdout and stderr to logcat: an app's go nowhere, and the port's diagnostics print there (GTA2GL_STATS, crashes).
void LogStdio()
{
    pthread_t thread;
    if (pipe(sLogPipe) == 0 && pthread_create(&thread, NULL, PumpLog, NULL) == 0)
    {
        setvbuf(stdout, NULL, _IOLBF, 0);
        setvbuf(stderr, NULL, _IOLBF, 0);
        dup2(sLogPipe[1], STDOUT_FILENO);
        dup2(sLogPipe[1], STDERR_FILENO);
        pthread_detach(thread);
    }
}
} // namespace

int main(int argc, char** argv)
{
    LogStdio();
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
