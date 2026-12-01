// The game folder, and the first-start setup that fills it.
#pragma once

#include <string>

// Enters the game folder: dataDir (--data: the game folder or its data folder), else $GTA2_DIR, else
// $RECOMPLAUNCHER_DATA, else the current folder or the executable's when it holds the game's data, else the
// per-user folder. In RecompLauncher's or the per-user one the setup runs if it has no game data (or with
// forceSetup). A server never runs the setup: it checks for its own files only and logs the missing ones.
// Before the game's global constructors, which read files from it. False: quit.
bool port_PrepareGameFolder(bool forceSetup, bool server, const char* dataDir);

// --prepare, RecompLauncher's setup step: the game folder (as above) filled from source without a window, with
// "progress <0 to 1> <text>" lines on stdout. Without source, only checked. The exit code, and why it failed.
int port_Prepare(const char* dataDir, const char* source, std::string* pError);
// For a caller of port_Prepare in the same process (the Android app's import): its progress lines go here instead of
// stdout, and the copy stops once cancel turns true.
struct PortPrepareHooks
{
    void (*mProgress)(float fraction, const char* text);
    const volatile bool* mCancel;
};
extern PortPrepareHooks gPortPrepareHooks;

struct SDL_Window;

// The reG2 logo as the window's icon on Linux. On Windows windows take the exe's icon, on macOS
// the bundle's, which a window icon would replace in the Dock.
void port_SetWindowIcon(SDL_Window* pWindow);
