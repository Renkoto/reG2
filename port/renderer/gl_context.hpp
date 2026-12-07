// The window's OpenGL ES 3.0 context, as the video layer uses it.
#pragma once

class IGLContext
{
  public:
    virtual ~IGLContext() {}
    virtual void* GetProcAddress(const char* name) = 0;
    virtual void GetDrawableSize(int* pW, int* pH) = 0;
    virtual void SwapBuffers() = 0;
    virtual void MakeCurrent() = 0;
    // A new context SDL made current in place of a lost one (Android), which this one now stands for.
    virtual void AdoptCurrent() = 0;
    // No context current: what is drawn or deleted after it goes nowhere.
    virtual void ReleaseCurrent() = 0;
};

struct SDL_Window;

// Before the window is made: the attributes the first context asks for. SDL picks the window surface's EGL config
// from them, also when Android makes the surface again on return to the foreground, and the context needs the same.
void SetGLWindowAttributes();
// After the window failed to be made: the attributes of the next context to try and its name, or NULL if none.
const char* SetGLWindowFallbackAttributes();
// Creates the context on a window made with SDL_WINDOW_OPENGL.
IGLContext* CreateGLContext(SDL_Window* pWindow, const char** ppError);
