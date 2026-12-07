#include "gl_context.hpp"
#include "gl_funcs.hpp"
#include "present_log.hpp"
#include <SDL3/SDL.h>
#include <string>

#if defined(__EMSCRIPTEN__)
// The browser shows the canvas once the game's loop yields (port/web/src/web_platform.cpp).
extern "C" void port_WebMarkPresented();
#endif

namespace
{
class SDLGLContext : public IGLContext
{
  public:
    SDLGLContext(SDL_Window* pWindow, SDL_GLContext ctx)
        : mWindow(pWindow), mContext(ctx), mFlush(reinterpret_cast<void (*)()>(SDL_GL_GetProcAddress("glFlush")))
    {
    }

    ~SDLGLContext()
    {
        SDL_GL_MakeCurrent(mWindow, NULL);
        SDL_GL_DestroyContext(mContext);
    }

    void* GetProcAddress(const char* name) override
    {
        return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
    }
    void GetDrawableSize(int* pW, int* pH) override
    {
        SDL_GetWindowSizeInPixels(mWindow, pW, pH);
    }
    void SwapBuffers() override
    {
        PresentLog::BeforeSwap();
        // SDL's Wayland swap waits for the frame callback before the commands go out: send them first, so the GPU draws during the wait.
#if defined(__EMSCRIPTEN__)
        port_WebMarkPresented();
#else
        mFlush();
        SDL_GL_SwapWindow(mWindow);
#endif
        PresentLog::AfterSwap();
    }
    void MakeCurrent() override
    {
        SDL_GL_MakeCurrent(mWindow, mContext);
    }
    void AdoptCurrent() override
    {
        if (SDL_GLContext ctx = SDL_GL_GetCurrentContext())
        {
            mContext = ctx;
        }
    }
    void ReleaseCurrent() override
    {
        SDL_GL_MakeCurrent(mWindow, NULL);
    }

  private:
    SDL_Window* mWindow;
    SDL_GLContext mContext;
    void (*mFlush)();
};
} // namespace

namespace
{
// OpenGL ES 3.0, else 3.3 core (the reverse on Windows and macOS), for drivers and wine that lack one of them.
struct Attempt
{
    const char* name;
    int profile, major, minor;
};
const Attempt kAttempts[2] = {
#if defined(_WIN32) || defined(__APPLE__)
    // The Steam overlay draws with desktop GL and shows nothing in an ES context; macOS has OpenGL ES only through ANGLE.
    {"OpenGL 3.3 core", SDL_GL_CONTEXT_PROFILE_CORE, 3, 3},
    {"OpenGL ES 3.0", SDL_GL_CONTEXT_PROFILE_ES, 3, 0},
#else
    {"OpenGL ES 3.0", SDL_GL_CONTEXT_PROFILE_ES, 3, 0},
    {"OpenGL 3.3 core", SDL_GL_CONTEXT_PROFILE_CORE, 3, 3},
#endif
};

void SetAttributes(const Attempt& a)
{
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
#if defined(__EMSCRIPTEN__)
    // An opaque canvas: the browser need not blend it with the page behind.
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, a.profile);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, a.major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, a.minor);
}

const char* GLString(GLenum name)
{
    PFNGLGETSTRINGPROC getString = reinterpret_cast<PFNGLGETSTRINGPROC>(SDL_GL_GetProcAddress("glGetString"));
    const char* s = getString ? reinterpret_cast<const char*>(getString(name)) : NULL;
    return s ? s : "?";
}

// The attempt the window is made for: SDL gives a window an EGL surface only if it is made for OpenGL ES.
int sFirst = 0;
bool sWindowTried[2];
// Why the first attempt failed, for the error box.
std::string sFirstError;

#if defined(_WIN32)
// Whether the driver makes an OpenGL 3.3 core context, on a hidden window. Without one, the game window is made for
// OpenGL ES 3.0, which ANGLE (libEGL.dll and libGLESv2.dll next to the exe) runs on Direct3D 11.
void ProbeDesktopGL()
{
    SetAttributes(kAttempts[0]);
    SDL_Window* pWindow = SDL_CreateWindow("reG2", 1, 1, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!pWindow)
    {
        SDL_Log("%s: no window: %s", kAttempts[0].name, SDL_GetError());
        return;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(pWindow);
    if (ctx)
    {
        SDL_GL_DestroyContext(ctx);
    }
    else
    {
        SDL_Log("%s: %s", kAttempts[0].name, SDL_GetError());
        sFirstError = std::string("OpenGL 3.3: ") + SDL_GetError();
        // What the driver offers instead: a context of no particular version.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 1);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        if (SDL_GLContext legacy = SDL_GL_CreateContext(pWindow))
        {
            const std::string version = GLString(GL_VERSION);
            const std::string renderer = GLString(GL_RENDERER);
            SDL_Log("The driver's desktop OpenGL: %s, %s, %s", version.c_str(), GLString(GL_VENDOR), renderer.c_str());
            // Windows' reason is often "The operation completed successfully".
            sFirstError =
                "The graphics driver offers OpenGL " + version + " on " + renderer + ", reG2 needs OpenGL 3.3";
            SDL_GL_DestroyContext(legacy);
        }
        if (SDL_SharedObject* pEgl = SDL_LoadObject("libEGL.dll"))
        {
            SDL_UnloadObject(pEgl);
            sFirst = 1;
        }
        else
        {
            SDL_Log("No libEGL.dll for OpenGL ES 3.0");
        }
    }
    SDL_DestroyWindow(pWindow);
}
#endif

void UseWindowAttempt(int i)
{
    sFirst = i;
    sWindowTried[i] = true;
#if defined(_WIN32)
    // SDL's own OpenGL ES over WGL (WGL_EXT_create_context_es2_profile) has no window surface for ANGLE.
    if (kAttempts[i].profile == SDL_GL_CONTEXT_PROFILE_ES)
    {
        SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    }
    else
    {
        SDL_ResetHint(SDL_HINT_OPENGL_ES_DRIVER);
    }
#endif
    SetAttributes(kAttempts[i]);
}

// A context the game can draw with: some drivers give one with no surface, whose glGetString answers NULL.
bool Usable(SDL_Window* pWindow, SDL_GLContext ctx)
{
    PFNGLGETSTRINGPROC getString = reinterpret_cast<PFNGLGETSTRINGPROC>(SDL_GL_GetProcAddress("glGetString"));
    if (SDL_GL_MakeCurrent(pWindow, ctx) && getString && getString(GL_VERSION))
    {
        return true;
    }
    SDL_SetError("no usable context");
    return false;
}
} // namespace

void SetGLWindowAttributes()
{
#if defined(_WIN32)
    static bool sProbed = false;
    if (!sProbed)
    {
        sProbed = true;
        ProbeDesktopGL();
    }
#endif
    UseWindowAttempt(sFirst);
}

const char* SetGLWindowFallbackAttributes()
{
    for (int i = 0; i < 2; ++i)
    {
        if (!sWindowTried[i])
        {
            UseWindowAttempt(i);
            return kAttempts[i].name;
        }
    }
    return NULL;
}

IGLContext* CreateGLContext(SDL_Window* pWindow, const char** ppError)
{
    SDL_GLContext ctx = NULL;
    for (int i = sFirst; i < 2 && !ctx; ++i)
    {
        const Attempt& a = kAttempts[i];
        if (i > sFirst)
        {
            SDL_GL_UnloadLibrary();
        }
        SetAttributes(a);
        if (i == sFirst || SDL_GL_LoadLibrary(NULL))
        {
            ctx = SDL_GL_CreateContext(pWindow);
        }
        if (ctx && !Usable(pWindow, ctx))
        {
            SDL_GL_DestroyContext(ctx);
            ctx = NULL;
        }
        if (!ctx)
        {
            SDL_Log("%s: %s", a.name, SDL_GetError());
        }
    }
    if (!ctx)
    {
        static std::string sError;
        sError = sFirstError.empty() ? SDL_GetError() : sFirstError;
#if defined(_WIN32)
        sError += ".\nUpdating the graphics driver may help.";
#endif
        *ppError = sError.c_str();
        return NULL;
    }
    SDL_Log("OpenGL: %s, %s, %s, GLSL %s", GLString(GL_VERSION), GLString(GL_VENDOR), GLString(GL_RENDERER),
            GLString(GL_SHADING_LANGUAGE_VERSION));
#if !defined(__EMSCRIPTEN__)
    // In a browser the page's frames pace the game (web/src/web_platform.cpp); SDL's swap interval there sets a
    // main loop timing the port does not use.
    SDL_GL_SetSwapInterval(1);
#endif
    PresentLog::Attach(pWindow);
    return new SDLGLContext(pWindow, ctx);
}
