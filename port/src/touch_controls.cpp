#include "touch_controls.hpp"
#include "Frontend.hpp"
#include "gtx_0x106C.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "TextTable.hpp"
#include "menu.hpp"
#include "minimap.hpp"
#include "pause_menu.hpp"
#include "settings.hpp"
#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>
#include <vector>

bool port_GameRunning();
unsigned port_FrameCount();
int port_TwinStick();
bool port_FrontendTyping();
bool port_ChatTyping();
int port_NetRoundPad();
#if defined(GTA2_NET_PLAY)
bool NetMenu_Typing(); // port/net/menu.cpp
#endif
SDL_Window* port_MainSDLWindow();
void port_FrameSize(int* pW, int* pH);
void port_OnInputEvent(const SDL_Event& e);
void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
void port_FreePictures();
extern void (*gPortSceneOverlay)();

namespace PortTouch
{
namespace
{
// After the prompts' (port/src/prompts.cpp).
const s32 kCircleSlot = 4;
const s32 kTextSlot = 5;
const s32 kLabelSlot = 6;

// SDL_GamepadButton bits and SDL_GamepadAxis indices.
const u32 kA = 1u << SDL_GAMEPAD_BUTTON_SOUTH, kB = 1u << SDL_GAMEPAD_BUTTON_EAST, kX = 1u << SDL_GAMEPAD_BUTTON_WEST,
          kY = 1u << SDL_GAMEPAD_BUTTON_NORTH, kStart = 1u << SDL_GAMEPAD_BUTTON_START,
          kLb = 1u << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, kRb = 1u << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
          kUp = 1u << SDL_GAMEPAD_BUTTON_DPAD_UP, kDown = 1u << SDL_GAMEPAD_BUTTON_DPAD_DOWN,
          kLeft = 1u << SDL_GAMEPAD_BUTTON_DPAD_LEFT, kRight = 1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
          kBackBit = 1u << SDL_GAMEPAD_BUTTON_BACK;
const u32 kDpadBits = kUp | kDown | kLeft | kRight;

// The game reads the pad once a step, the menus once a frame, both late on a slow device: a tap lasts at least this
// long and this many frames (port_FrameCount), as does each of the d-pad's steps.
const Uint64 kMinPressMs = 50;
const unsigned kMinPressFrames = 2;
// The frames' wait ends after this long anyway, in case the frames stop counting.
const Uint64 kMaxPressWaitMs = 500;
// The menus read the pad once a frame at 30 Hz or less: each d-pad press and release lasts this long.
const Uint64 kDpadStepMs = 80;
const Uint64 kDpadRepeatDelayMs = 400;
const Uint64 kDpadRepeatMs = 180;
// The aiming stick fires from this far out of its range; nearer, it only turns the player.
const f32 kFireForce = 0.35f;
// CLASSIC's walking stick: nearer its centre, it presses nothing.
const f32 kWalkDeadZone = 0.25f;
// In density-independent pixels at SIZE 100.
const f32 kStickRadius = 60.0f;
// In a vehicle the left stick is a steering bar: its half size and its knob's radius, in dp at SIZE 100.
const f32 kBarHalfW = 100.0f, kBarHalfH = 32.0f, kKnobRadius = 24.0f;
const f32 kSlideReach = kBarHalfW - kKnobRadius;
// The shapes' looks (ShapeAlpha): solid, thin rim.
const s32 kLooks = 2;
const f32 kDpadSize = 150.0f;

enum Mode
{
    kClassic,
    kTwin,
    kCar,
    kMenu,
    kMap, // the pause menu's MAP: dragged, pinched and tapped like a phone's map
};
const u32 kOnClassic = 1u << kClassic, kOnTwin = 1u << kTwin, kOnCar = 1u << kCar, kOnMenu = 1u << kMenu, kOnMap = 1u << kMap;
const u32 kInGame = kOnClassic | kOnTwin | kOnCar;

enum Label
{
    kAttackLabel,
    kJumpLabel,
    kEnterLabel,
    kGasLabel,
    kBrakeLabel,
    kFireLabel,
    kHornLabel,
    kExitLabel,
    kOkLabel,
    kBackLabel,
    kPrevLabel,
    kNextLabel,
    kPauseLabel,
    kUpLabel,
    kDownLabel,
    kLeftLabel,
    kRightLabel,
    kCloseLabel,
    kScoresLabel,
    kChatLabel,
    kNumLabels,
};

// ASCII for SDL's debug font, '\n' between two lines. The game's languages in their codes' order below.
const char kLanguageCodes[] = "efgis";
const char* const kLabels[5][kNumLabels] = {
    {"ATTACK", "JUMP", "ENTER", "GAS", "BRAKE", "FIRE", "HORN", "EXIT", "OK", "BACK", "<", ">", "II", "^",
     "v", "<", ">", "X", "SCORES", "CHAT"},
    {"FRAPPER", "SAUTER", "MONTER", "GAZ", "FREIN", "TIRER", "KLAXON", "SORTIR", "OK", "RETOUR", "<", ">",
     "II", "^", "v", "<", ">", "X", "SCORES", "CHAT"},
    {"ANGRIFF", "SPRINGEN", "EIN-\nSTEIGEN", "GAS", "BREMSE", "FEUER", "HUPE", "AUS-\nSTEIGEN", "OK",
     "ZURUECK", "<", ">", "II", "^", "v", "<", ">", "X", "PUNKTE", "CHAT"},
    {"ATTACCA", "SALTA", "SALI", "GAS", "FRENO", "SPARA", "CLACSON", "SCENDI", "OK", "INDIETRO", "<", ">",
     "II", "^", "v", "<", ">", "X", "PUNTI", "CHAT"},
    {"ATACAR", "SALTAR", "SUBIR", "GAS", "FRENO", "DISPARAR", "CLAXON", "BAJAR", "OK", "ATRAS", "<", ">",
     "II", "^", "v", "<", ">", "X", "PUNTOS", "CHAT"},
};

// Places from the safe area's right and bottom edges (top, a share of its height, for the pause button), size: in
// density-independent pixels at SIZE 100. Either a button bit or a trigger axis.
struct Button
{
    Label mLabel;
    u32 mBit;
    s32 mAxis; // -1 none
    u32 mModes;
    f32 mRight;
    f32 mBottom; // < 0: mTop instead
    f32 mTop;
    f32 mSize;
    bool mNet; // only in a network game's round
    SDL_Scancode mKey; // pressed as this key instead
};
const f32 kPauseTop = 0.21f;
// Under the HUD's money, hearts and weapon, which grow with HUD SCALE.
f32 PauseTop()
{
    return kPauseTop * PortSettings::HudScale();
}
const Button kButtons[] = {
    {kAttackLabel, kA, -1, kOnClassic, 24, 28, 0, 92},
    {kJumpLabel, kB, -1, kOnClassic, 132, 22, 0, 68},
    {kEnterLabel, kY, -1, kOnClassic, 30, 136, 0, 68},
    {kPrevLabel, kLb, -1, kOnClassic, 128, 112, 0, 56},
    {kNextLabel, kRb, -1, kOnClassic, 108, 184, 0, 56},
    {kJumpLabel, kB, -1, kOnTwin, 20, 20, 0, 64},
    {kEnterLabel, kY, -1, kOnTwin, 20, 96, 0, 64},
    {kPrevLabel, kLb, -1, kOnTwin, 84, 172, 0, 56},
    {kNextLabel, kRb, -1, kOnTwin, 20, 172, 0, 56},
    {kGasLabel, 0, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, kOnCar, 24, 28, 0, 96},
    {kBrakeLabel, 0, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, kOnCar, 138, 22, 0, 80},
    {kFireLabel, kA, -1, kOnCar, 34, 140, 0, 64},
    {kHornLabel, kX, -1, kOnCar, 236, 30, 0, 56},
    {kExitLabel, kY, -1, kOnCar, 104, 210, 0, 60},
    // Under the HUD's money, hearts and weapon, which take the top fifth of the right edge at HUD SCALE 100.
    {kPauseLabel, kStart, -1, kInGame, 16, -1, kPauseTop, 56},
    // A network game's round: SCORES held shows the scoreboard (the pad's Back), CHAT starts a line (F10); left of
    // the vehicle's EXIT column, which reaches up to the pause button's row on short screens
    {kScoresLabel, kBackBit, -1, kInGame, 172, -1, kPauseTop, 56, true},
    {kChatLabel, 0, -1, kInGame, 236, -1, kPauseTop, 56, true, SDL_SCANCODE_F10},
    {kOkLabel, kA, -1, kOnMenu, 18, 22, 0, 84},
    {kBackLabel, kB, -1, kOnMenu, 28, 128, 0, 64},
    {kCloseLabel, kB, -1, kOnMap, 16, 0, 0, 56},
};
const s32 kNumButtons = sizeof(kButtons) / sizeof(kButtons[0]);

enum FingerKind
{
    kNone,
    kButtonFinger,
    kMoveStick,
    kAimStick,
    kDpadFinger,
    kMouseFinger,
    kMapFinger,
    kBlocked, // in a game on no control: kept from the game's mouse
};

struct Finger
{
    SDL_FingerID mId;
    FingerKind mKind;
    s32 mButton;
    f32 mX, mY; // a map finger's place in frame pixels, and in the window from 0 to 1
    f32 mNx, mNy;
};
const s32 kMaxFingers = 10;
Finger sFingers[kMaxFingers];

struct ButtonState
{
    s32 mFingers;
    Uint64 mPressedAt;
    unsigned mPressedFrame;
};
ButtonState sButtons[kNumButtons];

struct Stick
{
    bool mOn;
    f32 mX, mY; // where the finger landed, in frame pixels
    f32 mDx, mDy; // -1 to 1
    f32 mSlide; // along the steering bar, -1 to 1
};
Stick sSticks[2];

// The menus' d-pad: the direction held, the states queued to reach the pad one step each.
u32 sDpadDir;
u32 sDpadApplied;
std::vector<u32> sDpadQueue;
Uint64 sDpadNextStep;
unsigned sDpadStepFrame;
Uint64 sDpadRepeatAt;

Mode sMode = kMenu;
bool sUsedTouch;
bool sTouched;
bool sUsedChecked;
bool sVisible;
bool sKeyboard; // the system's on-screen keyboard asked for
Uint64 sTapAUntil; // a tap on the intro: A held until then, and until sTapAFrame
unsigned sTapAFrame;
SDL_Joystick* sPad;
SDL_Haptic* sHaptic;
bool sHapticTried;

// The frame's layout, in frame pixels.
struct Layout
{
    f32 mUnit; // a density-independent pixel at SIZE 100, times SIZE
    f32 mLeft, mTop, mRight, mBottom; // the safe area
    f32 mWindowScale; // window units per frame pixel
    f32 mWindowX, mWindowY; // the frame's corner in the window
    s32 mWindowW, mWindowH;
};
Layout sLayout;

void MakeLayout()
{
    Layout& l = sLayout;
    int frameW = 640, frameH = 480;
    port_FrameSize(&frameW, &frameH);
    SDL_Window* pWindow = port_MainSDLWindow();
    int w = frameW, h = frameH;
    if (pWindow)
    {
        SDL_GetWindowSize(pWindow, &w, &h);
    }
    l.mWindowW = w > 0 ? w : frameW;
    l.mWindowH = h > 0 ? h : frameH;
    const f32 sx = static_cast<f32>(l.mWindowW) / frameW, sy = static_cast<f32>(l.mWindowH) / frameH;
    l.mWindowScale = sx < sy ? sx : sy;
    l.mWindowX = (l.mWindowW - frameW * l.mWindowScale) / 2;
    l.mWindowY = (l.mWindowH - frameH * l.mWindowScale) / 2;
    const f32 density = pWindow ? SDL_GetWindowDisplayScale(pWindow) / SDL_GetWindowPixelDensity(pWindow) : 1.0f;
    l.mUnit = (density > 0 ? density : 1.0f) / l.mWindowScale * PortSettings::TouchSize();
    SDL_Rect safe = {0, 0, l.mWindowW, l.mWindowH};
    if (pWindow && !SDL_GetWindowSafeArea(pWindow, &safe))
    {
        safe = {0, 0, l.mWindowW, l.mWindowH};
    }
    l.mLeft = SDL_max(0.0f, (safe.x - l.mWindowX) / l.mWindowScale);
    l.mTop = SDL_max(0.0f, (safe.y - l.mWindowY) / l.mWindowScale);
    l.mRight = SDL_min(static_cast<f32>(frameW), (safe.x + safe.w - l.mWindowX) / l.mWindowScale);
    l.mBottom = SDL_min(static_cast<f32>(frameH), (safe.y + safe.h - l.mWindowY) / l.mWindowScale);
    // No larger than the screen's height holds without overlaps: the right column (284 units) under the pause button.
    l.mUnit = SDL_min(l.mUnit, (l.mBottom - l.mTop) * (1.0f - PauseTop()) / 284.0f);
}

// A button's centre and radius in frame pixels.
void ButtonPlace(const Button& b, f32* pX, f32* pY, f32* pR)
{
    const Layout& l = sLayout;
    *pR = b.mSize * l.mUnit / 2;
    *pX = l.mRight - b.mRight * l.mUnit - *pR;
    *pY = b.mBottom < 0 ? l.mTop + (l.mBottom - l.mTop) * b.mTop * PortSettings::HudScale() + *pR : l.mBottom - b.mBottom * l.mUnit - *pR;
    if (b.mLabel == kCloseLabel)
    {
        // In the MAP's top right corner, clear of the key's column beside it.
        f32 map[4];
        PortMinimap::CityMapRect(map);
        *pX = SDL_min(map[2], l.mRight) - b.mRight * l.mUnit - *pR;
        *pY = SDL_max(map[1], l.mTop) + b.mRight * l.mUnit + *pR;
    }
}

// The button is on the screen in this mode.
bool Active(const Button& b)
{
    return (b.mModes & (1u << sMode)) && (!b.mNet || port_NetRoundPad());
}

// A key's press or release, as the keyboard's.
void Key(SDL_Scancode scancode, bool down)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = scancode;
    e.key.down = down;
    port_OnInputEvent(e);
}

void DpadPlace(f32* pX, f32* pY, f32* pR)
{
    const Layout& l = sLayout;
    *pR = kDpadSize * l.mUnit / 2;
    *pX = l.mLeft + 36 * l.mUnit + *pR;
    *pY = l.mBottom - 28 * l.mUnit - *pR;
}

// A stick's place at rest, where it shows faint.
void StickHome(s32 stick, f32* pX, f32* pY)
{
    const Layout& l = sLayout;
    const f32 r = kStickRadius * l.mUnit;
    // The aiming stick's left of TWIN STICK's buttons.
    *pX = stick == 0 ? l.mLeft + 48 * l.mUnit + r : l.mRight - 170 * l.mUnit - r;
    *pY = l.mBottom - 48 * l.mUnit - r;
}

Mode CurrentMode()
{
    if (port_GameRunning() && PortPauseMenu::IsOpen() && PortMenu::OnMap())
    {
        return kMap;
    }
    // A network game's results: the d-pad and OK choose the next map
    if (!port_GameRunning() || PortPauseMenu::IsOpen() || port_NetRoundPad() == 2)
    {
        return kMenu;
    }
    const Player* pPlayer = gGame_0x40->mLocalPlayer;
    if (pPlayer && pPlayer->mPlayerPed && pPlayer->mPlayerPed->mCar)
    {
        return kCar;
    }
    return port_TwinStick() == 1 ? kTwin : kClassic;
}

// CLASSIC on foot: the stick points where to go on the screen. The ped turns there with LEFT or RIGHT and walks with
// FORWARD once within 90 degrees, as the keys would: input bits only, so a network game's server sees the same.
u32 WalkToward(f32 dx, f32 dy)
{
    const Player* pPlayer = port_GameRunning() ? gGame_0x40->mLocalPlayer : NULL;
    const Ped* pPed = pPlayer ? pPlayer->mPlayerPed : NULL;
    const Char* pChar = pPed ? pPed->mGameObject : NULL;
    if (!pChar || dx * dx + dy * dy < kWalkDeadZone * kWalkDeadZone)
    {
        return 0;
    }
    // 1440 to the turn, as TWIN STICK's walk compares them (twin_stick.cpp)
    s32 err = Fix16::atan2_fixed(Fix16(dy), Fix16(dx)).rValue - pChar->mRotation.rValue;
    err = err > 720 ? err - 1440 : (err < -720 ? err + 1440 : err);
    // 20 degrees either way is straight on, as for the bots (port/net/session/bot.cpp): less, a tick's turn overshoots
    // and LEFT and RIGHT take turns
    return (err > 80 ? kLeft : (err < -80 ? kRight : 0)) | (err > -360 && err < 360 ? kUp : 0);
}

void Tick()
{
    if (!PortSettings::Vibration())
    {
        return;
    }
    if (!sHapticTried)
    {
        sHapticTried = true;
        // The device's own vibrator, which SDL lists as a haptic device that is no joystick.
        if (SDL_InitSubSystem(SDL_INIT_HAPTIC))
        {
            int count = 0;
            SDL_HapticID* pIds = SDL_GetHaptics(&count);
            for (int i = 0; pIds && i < count && !sHaptic; i++)
            {
                sHaptic = SDL_OpenHaptic(pIds[i]);
                if (sHaptic && !SDL_InitHapticRumble(sHaptic))
                {
                    SDL_CloseHaptic(sHaptic);
                    sHaptic = NULL;
                }
            }
            SDL_free(pIds);
        }
    }
    if (sHaptic)
    {
        SDL_PlayHapticRumble(sHaptic, 0.4f, 12);
    }
}

void DpadPush(u32 bits)
{
    const u32 last = sDpadQueue.empty() ? sDpadApplied : sDpadQueue.back();
    if (last != bits)
    {
        sDpadQueue.push_back(bits);
    }
}

void DpadSet(u32 dir)
{
    if (dir == sDpadDir)
    {
        return;
    }
    sDpadDir = dir;
    DpadPush(dir);
    if (dir)
    {
        sDpadRepeatAt = SDL_GetTicks() + kDpadRepeatDelayMs;
        Tick();
    }
}

void DpadAim(f32 x, f32 y)
{
    f32 cx, cy, r;
    DpadPlace(&cx, &cy, &r);
    const f32 dx = x - cx, dy = y - cy;
    if (dx * dx + dy * dy < r * r * 0.0576f) // within 12% of the width of the centre
    {
        DpadSet(0);
        return;
    }
    DpadSet(fabsf(dx) > fabsf(dy) ? (dx < 0 ? kLeft : kRight) : (dy < 0 ? kUp : kDown));
}

void StickMove(s32 stick, f32 x, f32 y)
{
    Stick& s = sSticks[stick];
    const f32 r = kStickRadius * sLayout.mUnit;
    f32 dx = x - s.mX, dy = y - s.mY;
    const f32 d = sqrtf(dx * dx + dy * dy);
    if (d > r)
    {
        dx *= r / d;
        dy *= r / d;
    }
    s.mDx = r > 0 ? dx / r : 0;
    s.mDy = r > 0 ? dy / r : 0;
    const f32 reach = kSlideReach * sLayout.mUnit;
    s.mSlide = reach > 0 ? SDL_clamp((x - s.mX) / reach, -1.0f, 1.0f) : 0;
}

// A synthesised mouse event at a finger's place, for the menus: window coordinates.
void Mouse(Uint32 type, f32 nx, f32 ny)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    const f32 x = nx * sLayout.mWindowW, y = ny * sLayout.mWindowH;
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        e.motion.which = SDL_TOUCH_MOUSEID;
        e.motion.x = x;
        e.motion.y = y;
        e.motion.xrel = 1;
    }
    else
    {
        e.button.which = SDL_TOUCH_MOUSEID;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = 1;
        e.button.x = x;
        e.button.y = y;
    }
    port_OnInputEvent(e);
}

Finger* FindFinger(SDL_FingerID id)
{
    for (Finger& f : sFingers)
    {
        if (f.mKind != kNone && f.mId == id)
        {
            return &f;
        }
    }
    return NULL;
}

// No button held, the keys of those that were released.
void ClearButtons()
{
    for (s32 i = 0; i < kNumButtons; i++)
    {
        if (sButtons[i].mFingers > 0 && kButtons[i].mKey)
        {
            Key(kButtons[i].mKey, false);
        }
    }
    memset(sButtons, 0, sizeof(sButtons));
}

void ReleaseAll()
{
    for (Finger& f : sFingers)
    {
        if (f.mKind == kMouseFinger)
        {
            Mouse(SDL_EVENT_MOUSE_BUTTON_UP, 0, 0);
        }
        f.mKind = kNone;
    }
    ClearButtons();
    memset(sSticks, 0, sizeof(sSticks));
    sDpadDir = sDpadApplied = 0;
    sDpadQueue.clear();
    sTapAUntil = 0;
    sTapAFrame = 0;
}

// The MAP's fingers: one drags it, two pinch it (and drag it by their middle); a finger lifted without moving taps it, as
// a click: a button, or the waypoint.
f32 sMapTravel;
bool sMapPinched;

s32 MapFingers(Finger** ppFingers)
{
    s32 n = 0;
    for (Finger& f : sFingers)
    {
        if (f.mKind == kMapFinger && n < 2)
        {
            ppFingers[n++] = &f;
        }
    }
    return n;
}

void MapDown(Finger& f, const SDL_TouchFingerEvent& t, f32 x, f32 y)
{
    Finger* pMap[2];
    const bool first = MapFingers(pMap) == 0;
    sMapPinched = !first;
    sMapTravel = first ? 0 : sMapTravel;
    f.mKind = kMapFinger;
    f.mX = x, f.mY = y, f.mNx = t.x, f.mNy = t.y;
}

void MapMove(Finger& f, const SDL_TouchFingerEvent& t, f32 x, f32 y)
{
    Finger* pMap[2];
    const s32 n = MapFingers(pMap);
    f.mNx = t.x, f.mNy = t.y;
    if (n == 2 && (pMap[0] == &f || pMap[1] == &f))
    {
        const f32 midX = (pMap[0]->mX + pMap[1]->mX) / 2, midY = (pMap[0]->mY + pMap[1]->mY) / 2;
        const f32 apart = hypotf(pMap[0]->mX - pMap[1]->mX, pMap[0]->mY - pMap[1]->mY);
        f.mX = x, f.mY = y;
        const f32 newMidX = (pMap[0]->mX + pMap[1]->mX) / 2, newMidY = (pMap[0]->mY + pMap[1]->mY) / 2;
        const f32 newApart = hypotf(pMap[0]->mX - pMap[1]->mX, pMap[0]->mY - pMap[1]->mY);
        PortMinimap::PanCityMap(newMidX - midX, newMidY - midY);
        if (apart > 1 && newApart > 1)
        {
            PortMinimap::PinchCityMap(newApart / apart, newMidX, newMidY);
        }
        return;
    }
    PortMinimap::PanCityMap(x - f.mX, y - f.mY);
    sMapTravel += fabsf(x - f.mX) + fabsf(y - f.mY);
    f.mX = x, f.mY = y;
}

void MapUp(Finger& f)
{
    f.mKind = kNone;
    Finger* pMap[2];
    if (MapFingers(pMap) == 0 && !sMapPinched && sMapTravel < 8 * sLayout.mUnit)
    {
        Mouse(SDL_EVENT_MOUSE_MOTION, f.mNx, f.mNy);
        Mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.mNx, f.mNy);
        Mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.mNx, f.mNy);
    }
}

void EndFinger(Finger& f)
{
    switch (f.mKind)
    {
        case kButtonFinger:
            if (--sButtons[f.mButton].mFingers == 0 && kButtons[f.mButton].mKey)
            {
                Key(kButtons[f.mButton].mKey, false);
            }
            break;
        case kMoveStick:
        case kAimStick:
            sSticks[f.mKind == kAimStick].mOn = false;
            break;
        case kDpadFinger:
            DpadSet(0);
            break;
        case kMouseFinger:
            Mouse(SDL_EVENT_MOUSE_BUTTON_UP, 0, 0);
            break;
        case kMapFinger:
            MapUp(f);
            break;
        default:
            break;
    }
    f.mKind = kNone;
}

void SetUsed(bool touch)
{
    if (sUsedTouch != touch)
    {
        sUsedTouch = touch;
        if (!touch)
        {
            ReleaseAll();
        }
    }
}

void StartFinger(const SDL_TouchFingerEvent& t)
{
    Finger* pFree = NULL;
    for (Finger& f : sFingers)
    {
        pFree = !pFree && f.mKind == kNone ? &f : pFree;
    }
    if (!pFree)
    {
        return;
    }
    Finger& f = *pFree;
    f.mId = t.fingerID;
    const Layout& l = sLayout;
    const f32 x = (t.x * l.mWindowW - l.mWindowX) / l.mWindowScale, y = (t.y * l.mWindowH - l.mWindowY) / l.mWindowScale;
    if (sVisible)
    {
        for (s32 i = 0; i < kNumButtons; i++)
        {
            f32 bx, by, r;
            ButtonPlace(kButtons[i], &bx, &by, &r);
            r *= 1.15f; // a finger's slack
            if (Active(kButtons[i]) && (x - bx) * (x - bx) + (y - by) * (y - by) <= r * r)
            {
                f.mKind = kButtonFinger;
                f.mButton = i;
                if (sButtons[i].mFingers++ == 0)
                {
                    if (kButtons[i].mKey)
                    {
                        Key(kButtons[i].mKey, true);
                    }
                    sButtons[i].mPressedAt = SDL_GetTicks();
                    sButtons[i].mPressedFrame = port_FrameCount();
                    Tick();
                }
                return;
            }
        }
        if (sMode == kMap)
        {
            MapDown(f, t, x, y);
            return;
        }
        f32 minimap[4];
        if (sMode != kMenu && PortMinimap::MinimapRect(minimap) && x >= minimap[0] && x < minimap[2] && y >= minimap[1] &&
            y < minimap[3])
        {
            f.mKind = kBlocked;
            PortPauseMenu::HandleKey(PortPauseMenu::kOpenMapAction, gGame_0x40->mLocalPlayer);
            return;
        }
        if (sMode == kMenu)
        {
            f32 cx, cy, r;
            DpadPlace(&cx, &cy, &r);
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r)
            {
                f.mKind = kDpadFinger;
                DpadAim(x, y);
                return;
            }
        }
        else
        {
            const s32 stick = x < (l.mLeft + l.mRight) / 2 ? 0 : (sMode == kTwin ? 1 : -1);
            if (stick >= 0 && !sSticks[stick].mOn)
            {
                f.mKind = stick ? kAimStick : kMoveStick;
                sSticks[stick] = {true, x, y, 0, 0, 0};
                return;
            }
            f.mKind = kBlocked;
            return;
        }
    }
    if (sMode == kMenu)
    {
        f.mKind = kMouseFinger;
        Mouse(SDL_EVENT_MOUSE_MOTION, t.x, t.y);
        Mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, t.x, t.y);
        // A tap skips the intro as A does: a click does not.
        if (!port_GameRunning() && gFrontend && gFrontend->mCurrentPageIdx == MENUPAGE_PLAY_INTRO)
        {
            sTapAUntil = SDL_GetTicks() + kMinPressMs;
            sTapAFrame = port_FrameCount() + kMinPressFrames;
        }
    }
    else
    {
        f.mKind = kBlocked;
    }
}

void MoveFinger(const SDL_TouchFingerEvent& t)
{
    Finger* pF = FindFinger(t.fingerID);
    if (!pF)
    {
        return;
    }
    const Layout& l = sLayout;
    const f32 x = (t.x * l.mWindowW - l.mWindowX) / l.mWindowScale, y = (t.y * l.mWindowH - l.mWindowY) / l.mWindowScale;
    switch (pF->mKind)
    {
        case kMoveStick:
        case kAimStick:
            StickMove(pF->mKind == kAimStick, x, y);
            break;
        case kDpadFinger:
            DpadAim(x, y);
            break;
        case kMouseFinger:
            Mouse(SDL_EVENT_MOUSE_MOTION, t.x, t.y);
            break;
        case kMapFinger:
            MapMove(*pF, t, x, y);
            break;
        default:
            break;
    }
}

// In a vehicle the stick steers once past a quarter of its range (pad.cpp's CarAnalog), from two fifths of the
// wheels' turn for this pad. A thumb on glass has no spring to feel the centre: along the steering bar the steering
// starts 21 dp out, kSteerDeadZone of its reach, and grows with the square of the slide from there.
const f32 kSteerDeadZone = 21.0f / kSlideReach;
const f32 kPadSteerDeadZone = 0.26f; // just past the pad's 8192 of 32768

f32 SteerAxis(f32 dx)
{
    const f32 d = fabsf(dx);
    if (d < kSteerDeadZone)
    {
        return 0.0f;
    }
    const f32 u = SDL_min(1.0f, (d - kSteerDeadZone) / (1.0f - kSteerDeadZone));
    const f32 axis = kPadSteerDeadZone + (1.0f - kPadSteerDeadZone) * u * u;
    return dx < 0 ? -axis : axis;
}

void SendPad(u32 buttons, const s32* pAxes)
{
    if (!sPad)
    {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "Touch controls";
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        sPad = id ? SDL_OpenJoystick(id) : NULL;
        if (!sPad)
        {
            return;
        }
    }
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
    {
        SDL_SetJoystickVirtualButton(sPad, i, (buttons >> i) & 1);
    }
    // SDL reads a virtual trigger's whole range, -32768 to 32767, as 0 to 32767: at rest it is -32768.
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++)
    {
        const bool trigger = i == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || i == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        SDL_SetJoystickVirtualAxis(sPad, i, static_cast<Sint16>(SDL_clamp(trigger ? pAxes[i] * 2 - 32768 : pAxes[i], -32768, 32767)));
    }
}

// The labels in SDL's 8x8 debug font, white with a dark outline on clear, a row of kRowHeight pixels per line.
const s32 kRowHeight = 10;
const s32 kAtlasChars = 9;
// The pause icon below the lines: the web page's (port/web/site/style.css), two bars 4 by 14 in 24, and a pixel of outline.
const s32 kGlyphBox = 26;
// Then the arrows, filled triangles pointing left, right, up and down, and a cross, smoothed and outlined; then the
// steering bar in the circle's looks, a capsule of kBarHalfW by kBarHalfH.
const s32 kArrowBox = 64;
const s32 kBarH = 80, kBarW = static_cast<s32>(kBarH * kBarHalfW / kBarHalfH);
std::vector<u32> sText;
s32 sTextW, sTextH, sGlyphTop;

// The arrow drawn for a label, -1 for text.
s32 ArrowOf(Label label)
{
    switch (label)
    {
        case kPrevLabel:
        case kLeftLabel:
            return 0;
        case kNextLabel:
        case kRightLabel:
            return 1;
        case kUpLabel:
            return 2;
        case kDownLabel:
            return 3;
        case kCloseLabel:
            return 4;
        default:
            return -1;
    }
}

bool InArrow(s32 arrow, f32 x, f32 y)
{
    if (arrow == 4)
    {
        // A cross: two strokes 36 long and 9 thick.
        const f32 u = (x + y) * 0.7071f, v = (x - y) * 0.7071f;
        return (fabsf(u) <= 18.0f && fabsf(v) <= 4.5f) || (fabsf(v) <= 18.0f && fabsf(u) <= 4.5f);
    }
    // Turned to point right: the tip at +17, the base 44 high at -17.
    const f32 along = arrow == 0 ? -x : arrow == 1 ? x : arrow == 2 ? -y : y;
    const f32 across = arrow < 2 ? y : x;
    return along >= -17.0f && fabsf(across) <= 22.0f * (17.0f - along) / 34.0f;
}

f32 ShapeAlpha(s32 look, f32 d, f32 radiusPx);

void MakeBar()
{
    const f32 half = kBarH / 2.0f;
    for (s32 look = 0; look < kLooks; look++)
    {
        const s32 top = sGlyphTop + kGlyphBox + kArrowBox + look * kBarH;
        for (s32 y = 0; y < kBarH; y++)
        {
            for (s32 x = 0; x < kBarW; x++)
            {
                const f32 dx = SDL_max(fabsf(x + 0.5f - kBarW / 2.0f) - (kBarW / 2.0f - half), 0.0f), dy = y + 0.5f - half;
                const f32 a = ShapeAlpha(look, sqrtf(dx * dx + dy * dy) / half, half);
                sText[static_cast<size_t>(top + y) * sTextW + x] = 0x00FFFFFFu | (static_cast<u32>(a * 255.0f + 0.5f) << 24);
            }
        }
    }
}

void MakeArrows()
{
    const s32 top = sGlyphTop + kGlyphBox;
    std::vector<f32> cover(kArrowBox * kArrowBox);
    for (s32 arrow = 0; arrow < 5; arrow++)
    {
        for (s32 y = 0; y < kArrowBox; y++)
        {
            for (s32 x = 0; x < kArrowBox; x++)
            {
                s32 in = 0;
                for (s32 sy = 0; sy < 4; sy++)
                {
                    for (s32 sx = 0; sx < 4; sx++)
                    {
                        in += InArrow(arrow, x + (sx + 0.5f) / 4 - kArrowBox / 2.0f, y + (sy + 0.5f) / 4 - kArrowBox / 2.0f);
                    }
                }
                cover[y * kArrowBox + x] = in / 16.0f;
            }
        }
        for (s32 y = 0; y < kArrowBox; y++)
        {
            for (s32 x = 0; x < kArrowBox; x++)
            {
                // The outline: the cover two pixels around, as the labels' dark edge.
                f32 outline = 0.0f;
                for (s32 dy = -2; dy <= 2; dy++)
                {
                    for (s32 dx = -2; dx <= 2; dx++)
                    {
                        const s32 nx = x + dx, ny = y + dy;
                        if (dx * dx + dy * dy <= 4 && nx >= 0 && ny >= 0 && nx < kArrowBox && ny < kArrowBox)
                        {
                            outline = SDL_max(outline, cover[ny * kArrowBox + nx]);
                        }
                    }
                }
                const f32 c = cover[y * kArrowBox + x];
                const u32 grey = outline > 0.0f ? static_cast<u32>((c * 255.0f + (outline - c) * 24.0f) / outline + 0.5f) : 0;
                sText[static_cast<size_t>(top + y) * sTextW + arrow * kArrowBox + x] =
                    grey | (grey << 8) | (grey << 16) | (static_cast<u32>(outline * 255.0f + 0.5f) << 24);
            }
        }
    }
}
s32 sRow[5][kNumLabels]; // each label's first row
s32 sLines[5][kNumLabels];
s32 sChars[5][kNumLabels][2];

void MakeText()
{
    std::vector<const char*> lines;
    std::vector<s32> lengths;
    for (s32 lang = 0; lang < 5; lang++)
    {
        for (s32 i = 0; i < kNumLabels; i++)
        {
            sRow[lang][i] = static_cast<s32>(lines.size());
            sLines[lang][i] = 0;
            for (const char* p = kLabels[lang][i]; p;)
            {
                const char* pEnd = strchr(p, '\n');
                const s32 n = pEnd ? static_cast<s32>(pEnd - p) : static_cast<s32>(strlen(p));
                sChars[lang][i][sLines[lang][i]++] = n;
                lines.push_back(p);
                lengths.push_back(n);
                p = pEnd ? pEnd + 1 : NULL;
            }
        }
    }
    sTextW = SDL_max(SDL_max(kAtlasChars * 8 + 2, 5 * kArrowBox), kBarW);
    sGlyphTop = static_cast<s32>(lines.size()) * kRowHeight;
    sTextH = sGlyphTop + kGlyphBox + kArrowBox + kBarH * kLooks;
    SDL_Surface* pSurface = SDL_CreateSurface(sTextW, sTextH, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* pRenderer = pSurface ? SDL_CreateSoftwareRenderer(pSurface) : NULL;
    if (!pRenderer)
    {
        SDL_DestroySurface(pSurface);
        return;
    }
    SDL_SetRenderDrawColor(pRenderer, 0, 0, 0, 0);
    SDL_RenderClear(pRenderer);
    char line[kAtlasChars + 1];
    for (s32 pass = 0; pass < 2; pass++)
    {
        SDL_SetRenderDrawColor(pRenderer, pass ? 255 : 24, pass ? 255 : 24, pass ? 255 : 24, 255);
        for (size_t i = 0; i < lines.size(); i++)
        {
            const s32 n = SDL_min(lengths[i], kAtlasChars);
            memcpy(line, lines[i], static_cast<size_t>(n));
            line[n] = 0;
            const f32 top = static_cast<f32>(i * kRowHeight + 1);
            for (s32 o = 0; o < (pass ? 1 : 4); o++)
            {
                const f32 ox = pass ? 0 : (o == 0 ? -1.0f : o == 1 ? 1.0f : 0.0f);
                const f32 oy = pass ? 0 : (o == 2 ? -1.0f : o == 3 ? 1.0f : 0.0f);
                SDL_RenderDebugText(pRenderer, 1 + ox, top + oy, line);
            }
        }
        for (s32 o = 0; o < (pass ? 1 : 4); o++)
        {
            const f32 ox = pass ? 0 : (o == 0 ? -1.0f : o == 1 ? 1.0f : 0.0f);
            const f32 oy = pass ? 0 : (o == 2 ? -1.0f : o == 3 ? 1.0f : 0.0f);
            const SDL_FRect bars[2] = {{7 + ox, sGlyphTop + 6 + oy, 4, 14}, {15 + ox, sGlyphTop + 6 + oy, 4, 14}};
            SDL_RenderFillRects(pRenderer, bars, 2);
        }
    }
    SDL_FlushRenderer(pRenderer);
    sText.resize(static_cast<size_t>(sTextW) * sTextH);
    for (s32 y = 0; y < sTextH; y++)
    {
        memcpy(&sText[static_cast<size_t>(y) * sTextW], static_cast<const u8*>(pSurface->pixels) + y * pSurface->pitch,
               static_cast<size_t>(sTextW) * 4);
    }
    SDL_DestroyRenderer(pRenderer);
    SDL_DestroySurface(pSurface);
    MakeArrows();
    MakeBar();
}

// At d of the radius (radiusPx texels), antialiased at the outer edge: look 0 solid, 1 a thin rim.
f32 ShapeAlpha(s32 look, f32 d, f32 radiusPx)
{
    const f32 edge = SDL_clamp((1.0f - d) * radiusPx, 0.0f, 1.0f);
    return look == 0 ? edge : edge * SDL_clamp((d - 0.95f) * radiusPx + 0.5f, 0.0f, 1.0f);
}

// White discs side by side, one per look.
const s32 kCircleSize = 128;
std::vector<u32> sCircle;

void MakeCircle()
{
    const s32 w = kCircleSize * kLooks;
    sCircle.resize(static_cast<size_t>(w) * kCircleSize);
    for (s32 look = 0; look < kLooks; look++)
    {
        for (s32 y = 0; y < kCircleSize; y++)
        {
            for (s32 x = 0; x < kCircleSize; x++)
            {
                const f32 dx = x + 0.5f - kCircleSize / 2.0f, dy = y + 0.5f - kCircleSize / 2.0f;
                const f32 a = ShapeAlpha(look, sqrtf(dx * dx + dy * dy) / (kCircleSize / 2.0f), kCircleSize / 2.0f);
                sCircle[static_cast<size_t>(y) * w + look * kCircleSize + x] = 0x00FFFFFFu | (static_cast<u32>(a * 255.0f + 0.5f) << 24);
            }
        }
    }
}

u32 Rgba(u32 rgb, f32 alpha)
{
    const u32 a = static_cast<u32>(SDL_clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16) | (a << 24);
}

void Quad(s32 slot, s32 texW, s32 texH, const u32* pPixels, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1,
          u32 rgba, bool nearest)
{
    const f32 xyuv[24] = {x0, y0, u0, v0, x1, y0, u1, v0, x1, y1, u1, v1, x0, y0, u0, v0, x1, y1, u1, v1, x0, y1, u0, v1};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawPicture(slot, texW, texH, pPixels, xyuv, colours, 6, nearest);
}

void Circle(f32 x, f32 y, f32 r, u32 rgba, s32 look)
{
    Quad(kCircleSlot, kCircleSize * kLooks, kCircleSize, sCircle.data(), x - r, y - r, x + r, y + r,
         static_cast<f32>(look) / kLooks, 0, static_cast<f32>(look + 1) / kLooks, 1, rgba, false);
}

// The controls' look: a light dark body, a thin white rim over a soft shadow; held, the body lit. alpha follows OPACITY.
void Plate(f32 x, f32 y, f32 r, f32 alpha, bool held)
{
    Circle(x, y, r, Rgba(0x000000, alpha * 0.47f), 0);
    if (held)
    {
        Circle(x, y, r, Rgba(0xFFFFFF, alpha * 0.3f), 0);
    }
    Circle(x, y + r * 0.02f, r, Rgba(0x000000, alpha * 0.45f), 1);
    Circle(x, y, r, Rgba(0xFFFFFF, SDL_min(1.0f, alpha * (held ? 1.25f : 0.75f))), 1);
}

void Text(Label label, f32 x, f32 y, f32 room, f32 alpha);

void BarLook(f32 x, f32 y, u32 rgba, s32 look)
{
    const f32 hw = kBarHalfW * sLayout.mUnit, hh = kBarHalfH * sLayout.mUnit;
    const f32 top = static_cast<f32>(sGlyphTop + kGlyphBox + kArrowBox + look * kBarH);
    Quad(kTextSlot, sTextW, sTextH, sText.data(), x - hw, y - hh, x + hw, y + hh, 0, top / sTextH,
         static_cast<f32>(kBarW) / sTextW, (top + kBarH) / sTextH, rgba, false);
}

// The steering bar centred on x, y, as a plate, an arrow inside each end.
void Bar(f32 x, f32 y, f32 alpha, f32 arrowAlpha)
{
    if (sText.empty())
    {
        return;
    }
    const f32 hw = kBarHalfW * sLayout.mUnit, hh = kBarHalfH * sLayout.mUnit;
    BarLook(x, y, Rgba(0x000000, alpha * 0.47f), 0);
    BarLook(x, y + hh * 0.04f, Rgba(0x000000, alpha * 0.45f), 1);
    BarLook(x, y, Rgba(0xFFFFFF, SDL_min(1.0f, alpha * 0.7f)), 1);
    Text(kLeftLabel, x - hw + hh, y, hh * 1.4f, arrowAlpha);
    Text(kRightLabel, x + hw - hh, y, hh * 1.4f, arrowAlpha);
}

// The labels in the game's own font, the pause menu's in a game and the menus' before one, made from its glyphs as the
// game's data has them: their light pixels white, the rest (that font's red edge) a dark edge. Each line a row.
std::vector<u32> sLabels;
s32 sLabelsW, sLabelsH;
s32 sLabelRow[kNumLabels][2], sLabelW[kNumLabels][2], sLabelH;
s32 sLabelLines[kNumLabels];
const void* sLabelsStyle;
s32 sLabelsFont = -1, sLabelsLang = -1;

bool MakeLabels(s32 lang)
{
    gtx_0x106C* pGtx = gGtx_0x106C;
    const s32 font = port_GameRunning() ? gStylePauseFont : gFrontendNormalFont;
    if (!pGtx || !pGtx->mFontBase || !pGtx->mPhysicalPalettes || font < 0 || font >= pGtx->mFontBase->mFontCount)
    {
        return false;
    }
    if (pGtx == sLabelsStyle && font == sLabelsFont && lang == sLabelsLang)
    {
        return !sLabels.empty();
    }
    const bool upload = !sLabels.empty();
    sLabelsStyle = pGtx, sLabelsFont = font, sLabelsLang = lang;
    sLabels.clear();
    const u16 fontType = static_cast<u16>(font);
    const s32 space = pGtx->GetSpaceCharWidth(&fontType);
    const auto glyph = [&](char c) { return pGtx->GetSpriteTrueIndex(sprite_types_enum::font_7, pGtx->GetSpriteIdxFromFont(fontType, c - 33)); };
    // Each line's width and the tallest glyph, then the pixels.
    s32 rows = 0;
    sLabelsW = 1, sLabelH = 1;
    for (s32 i = 0; i < kNumLabels; i++)
    {
        sLabelLines[i] = 0;
        for (const char* p = kLabels[lang][i]; *p && sLabelLines[i] < 2;)
        {
            s32 w = 0;
            for (; *p && *p != '\n'; p++)
            {
                if (*p == ' ' || *p < 33)
                {
                    w += space;
                    continue;
                }
                const sprite_index* pIndex = pGtx->get_sprite_index(glyph(*p));
                w += pIndex->mWidth;
                sLabelH = SDL_max(sLabelH, static_cast<s32>(pIndex->mHeight));
            }
            p += *p == '\n';
            sLabelW[i][sLabelLines[i]] = w;
            sLabelRow[i][sLabelLines[i]++] = rows++;
            sLabelsW = SDL_max(sLabelsW, w);
        }
    }
    sLabelsH = rows * (sLabelH + 2);
    sLabels.assign(static_cast<size_t>(sLabelsW) * sLabelsH, 0);
    for (s32 i = 0; i < kNumLabels; i++)
    {
        const char* p = kLabels[lang][i];
        for (s32 line = 0; line < sLabelLines[i]; line++)
        {
            s32 x = 0;
            const s32 top = sLabelRow[i][line] * (sLabelH + 2) + 1;
            for (; *p && *p != '\n'; p++)
            {
                if (*p == ' ' || *p < 33)
                {
                    x += space;
                    continue;
                }
                const u16 index = glyph(*p);
                const sprite_index* pIndex = pGtx->get_sprite_index(index);
                const u8* pPal = pGtx->GetPalData(pGtx->get_phys_pal(pGtx->GetTruePalette(palette_types_enum::sprites_2, index)));
                for (s32 y = 0; y < pIndex->mHeight; y++)
                {
                    for (s32 gx = 0; gx < pIndex->mWidth; gx++)
                    {
                        const u8 c = pIndex->mpData[y * 256 + gx];
                        if (!c || x + gx >= sLabelsW)
                        {
                            continue;
                        }
                        // Palette entries are 64 dwords apart, 0x00RRGGBB.
                        u32 rgb;
                        memcpy(&rgb, pPal + c * 256, 4);
                        const u32 v = SDL_min(SDL_min((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF), rgb & 0xFF);
                        sLabels[static_cast<size_t>(top + y) * sLabelsW + x + gx] = v > 150 ? (v | (v << 8) | (v << 16) | 0xFF000000u) : 0xC8000000u;
                    }
                }
                x += pIndex->mWidth;
            }
            p += *p == '\n';
        }
    }
    if (upload)
    {
        port_FreePictures(); // the pictures upload again from their pixels: this atlas's new ones too
    }
    return true;
}

// A label in the game's font, centred, at most room wide; false without one.
bool GameText(Label label, s32 lang, f32 x, f32 y, f32 room, f32 alpha)
{
    if (!MakeLabels(lang) || !sLabelLines[label])
    {
        return false;
    }
    s32 widest = 1;
    for (s32 i = 0; i < sLabelLines[label]; i++)
    {
        widest = SDL_max(widest, sLabelW[label][i]);
    }
    const f32 scale = SDL_min(room * 0.8f / widest, room * 0.25f / sLabelH);
    const f32 lineH = (sLabelH + 2) * scale;
    for (s32 i = 0; i < sLabelLines[label]; i++)
    {
        const f32 w = sLabelW[label][i] * scale;
        const f32 left = x - w / 2, top = y - sLabelLines[label] * lineH / 2 + i * lineH;
        const f32 v0 = static_cast<f32>(sLabelRow[label][i] * (sLabelH + 2)) / sLabelsH;
        const f32 v1 = static_cast<f32>((sLabelRow[label][i] + 1) * (sLabelH + 2)) / sLabelsH;
        const f32 u1 = static_cast<f32>(sLabelW[label][i]) / sLabelsW;
        Quad(kLabelSlot, sLabelsW, sLabelsH, sLabels.data(), left + scale, top + 2 * scale, left + w + scale, top + lineH + 2 * scale, 0,
             v0, u1, v1, Rgba(0x000000, alpha * 0.4f), false);
        Quad(kLabelSlot, sLabelsW, sLabelsH, sLabels.data(), left, top, left + w, top + lineH, 0, v0, u1, v1,
             Rgba(0xFFFFFF, alpha), false);
    }
    return true;
}

void Text(Label label, f32 x, f32 y, f32 room, f32 alpha)
{
    if (sText.empty())
    {
        return;
    }
    if (label == kPauseLabel)
    {
        f32 scale = room * 0.625f / kGlyphBox;
        scale = scale >= 2.0f ? floorf(scale) : scale;
        const f32 size = kGlyphBox * scale;
        const f32 left = floorf(x - size / 2 + 0.5f), top = floorf(y - size / 2 + 0.5f);
        Quad(kTextSlot, sTextW, sTextH, sText.data(), left, top, left + size, top + size, 0, static_cast<f32>(sGlyphTop) / sTextH,
             static_cast<f32>(kGlyphBox) / sTextW, static_cast<f32>(sGlyphTop + kGlyphBox) / sTextH, Rgba(0xFFFFFF, alpha),
             scale >= 2.0f);
        return;
    }
    const s32 arrow = ArrowOf(label);
    if (arrow >= 0)
    {
        const f32 size = room * 0.8f, half = size / 2;
        Quad(kTextSlot, sTextW, sTextH, sText.data(), x - half, y - half, x + half, y + half,
             static_cast<f32>(arrow * kArrowBox) / sTextW, static_cast<f32>(sGlyphTop + kGlyphBox) / sTextH,
             static_cast<f32>((arrow + 1) * kArrowBox) / sTextW, static_cast<f32>(sGlyphTop + kGlyphBox + kArrowBox) / sTextH,
             Rgba(0xFFFFFF, alpha), false);
        return;
    }
    const char* pCode = gText_0x14 ? strchr(kLanguageCodes, gText_0x14->mLangCode) : NULL;
    const s32 lang = pCode && *pCode ? static_cast<s32>(pCode - kLanguageCodes) : 0;
    if (GameText(label, lang, x, y, room, alpha))
    {
        return;
    }
    const s32 lines = sLines[lang][label];
    s32 widest = 1;
    for (s32 i = 0; i < lines; i++)
    {
        widest = SDL_max(widest, sChars[lang][label][i]);
    }
    // Whole texels per font pixel where there is room, for an even font.
    f32 scale = SDL_min(room / (widest * 8.0f), room * 0.3f / 8.0f);
    scale = scale >= 2.0f ? floorf(scale) : scale;
    const f32 lineH = kRowHeight * scale;
    for (s32 i = 0; i < lines; i++)
    {
        const s32 n = sChars[lang][label][i];
        const f32 w = (n * 8 + 2) * scale;
        const f32 left = floorf(x - w / 2 + 0.5f);
        const f32 top = floorf(y - lines * lineH / 2 + i * lineH + 0.5f);
        const s32 row = sRow[lang][label] + i;
        Quad(kTextSlot, sTextW, sTextH, sText.data(), left, top, left + w, top + lineH, 0, static_cast<f32>(row * kRowHeight) / sTextH,
             static_cast<f32>(n * 8 + 2) / sTextW, static_cast<f32>((row + 1) * kRowHeight) / sTextH, Rgba(0xFFFFFF, alpha),
             scale >= 2.0f);
    }
}
} // namespace

bool Event(const SDL_Event& e)
{
    switch (e.type)
    {
        case SDL_EVENT_FINGER_DOWN:
            sTouched = true;
            MakeLayout();
            SetUsed(true);
            Update();
            StartFinger(e.tfinger);
            return true;
        case SDL_EVENT_FINGER_MOTION:
            MoveFinger(e.tfinger);
            return true;
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if (Finger* pF = FindFinger(e.tfinger.fingerID))
            {
                EndFinger(*pF);
            }
            return true;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.scancode != SDL_SCANCODE_AC_BACK && !sKeyboard)
            {
                SetUsed(false);
            }
            return false;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (!sPad || e.gbutton.which != SDL_GetJoystickID(sPad))
            {
                SetUsed(false);
            }
            return false;
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.which != SDL_TOUCH_MOUSEID && (e.motion.xrel != 0 || e.motion.yrel != 0))
            {
                SetUsed(false);
            }
            return false;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_DID_ENTER_BACKGROUND:
            ReleaseAll();
            return false;
        default:
            return false;
    }
}

void Update()
{
    if (!sUsedChecked)
    {
        sUsedChecked = true;
        int count = 0;
        SDL_TouchID* pTouch = SDL_GetTouchDevices(&count);
        SDL_free(pTouch);
        sUsedTouch = count > 0;
        gPortSceneOverlay = Draw;
    }
    // Text typed with touch (a network page's field, a chat line, a player's name): the system's on-screen keyboard
    bool typing = port_FrontendTyping() || port_ChatTyping();
#if defined(GTA2_NET_PLAY)
    typing = typing || NetMenu_Typing();
#endif
    typing = typing && sUsedTouch && SDL_HasScreenKeyboardSupport();
    SDL_Window* pWindow = port_MainSDLWindow();
    if (typing != sKeyboard && pWindow)
    {
        sKeyboard = typing;
        if (typing)
        {
            SDL_StartTextInput(pWindow);
        }
        else
        {
            SDL_StopTextInput(pWindow);
        }
    }
    const s32 setting = PortSettings::TouchControls();
    const bool visible = setting == 1 || (setting == 0 && sUsedTouch);
    const Mode mode = CurrentMode();
    if (mode != sMode || visible != sVisible)
    {
        // A layout's held controls do not carry over to the next one, but the left stick's thumb does between on foot
        // and a vehicle.
        const bool keepMove = visible == sVisible && (kInGame & (1u << mode)) && (kInGame & (1u << sMode));
        for (Finger& f : sFingers)
        {
            if (f.mKind != kNone && f.mKind != kMouseFinger && !(keepMove && f.mKind == kMoveStick))
            {
                f.mKind = kBlocked;
            }
        }
        const Stick move = sSticks[0];
        ClearButtons();
        memset(sSticks, 0, sizeof(sSticks));
        if (keepMove)
        {
            sSticks[0] = move;
        }
        sDpadDir = 0;
        sDpadQueue.clear();
        DpadPush(0);
        sMode = mode;
        sVisible = visible;
    }
    const Uint64 now = SDL_GetTicks();
    const unsigned frame = port_FrameCount();
    if (!sDpadQueue.empty() && now >= sDpadNextStep && (frame >= sDpadStepFrame || now >= sDpadNextStep + kMaxPressWaitMs))
    {
        sDpadApplied = sDpadQueue.front();
        sDpadQueue.erase(sDpadQueue.begin());
        sDpadNextStep = now + kDpadStepMs;
        sDpadStepFrame = frame + kMinPressFrames;
    }
    if (sDpadDir && now >= sDpadRepeatAt)
    {
        DpadPush(0);
        DpadPush(sDpadDir);
        sDpadRepeatAt = now + kDpadRepeatMs;
    }
    const bool tapA = now < sTapAUntil || (frame < sTapAFrame && now < sTapAUntil - kMinPressMs + kMaxPressWaitMs);
    u32 buttons = sDpadApplied | (tapA ? kA : 0);
    s32 axes[SDL_GAMEPAD_AXIS_COUNT] = {};
    for (s32 i = 0; i < kNumButtons; i++)
    {
        const bool down = sButtons[i].mFingers > 0 ||
                          (sButtons[i].mPressedAt && (now < sButtons[i].mPressedAt + kMinPressMs ||
                                                      (frame < sButtons[i].mPressedFrame + kMinPressFrames &&
                                                       now < sButtons[i].mPressedAt + kMaxPressWaitMs)));
        if (down && kButtons[i].mAxis >= 0)
        {
            axes[kButtons[i].mAxis] = 32767;
        }
        else if (down)
        {
            buttons |= kButtons[i].mBit;
        }
    }
    for (s32 i = 0; i < 2; i++)
    {
        if (i == 0 && sMode == kClassic)
        {
            buttons |= sSticks[0].mOn ? WalkToward(sSticks[0].mDx, sSticks[0].mDy) : 0;
        }
        else if (sSticks[i].mOn)
        {
            const bool bar = i == 0 && sMode == kCar;
            axes[i * 2] = static_cast<s32>((bar ? SteerAxis(sSticks[i].mSlide) : sSticks[i].mDx) * 32767);
            axes[i * 2 + 1] = bar ? 0 : static_cast<s32>(sSticks[i].mDy * 32767);
        }
    }
    const f32 aimForce = sqrtf(sSticks[1].mDx * sSticks[1].mDx + sSticks[1].mDy * sSticks[1].mDy);
    if (sSticks[1].mOn && aimForce >= kFireForce)
    {
        axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] = 32767;
    }
    // The game gets its virtual pad only once a finger touched the screen: a new pad's first reports are input too.
    if ((sVisible && sTouched) || sPad)
    {
        SendPad(sVisible ? buttons : 0, axes);
    }
}

bool Shown()
{
    return sVisible;
}

f32 MenuButtonsLeft()
{
    int frameW = 640, frameH = 480;
    port_FrameSize(&frameW, &frameH);
    f32 left = static_cast<f32>(frameW);
    if (!sVisible || sMode != kMenu)
    {
        return left;
    }
    MakeLayout();
    for (const Button& b : kButtons)
    {
        if (Active(b))
        {
            f32 x, y, r;
            ButtonPlace(b, &x, &y, &r);
            left = SDL_min(left, x - r);
        }
    }
    return left;
}

f32 LeftStickTop()
{
    MakeLayout();
    f32 x, y;
    StickHome(0, &x, &y);
    return y - kStickRadius * sLayout.mUnit;
}

void Draw()
{
    if (!sVisible)
    {
        return;
    }
    if (sCircle.empty())
    {
        MakeCircle();
        MakeText();
    }
    MakeLayout();
    // OPACITY's default (60%) is the look as designed.
    const f32 k = PortSettings::TouchOpacity() / 0.6f;
    for (s32 i = 0; i < kNumButtons; i++)
    {
        const Button& b = kButtons[i];
        if (!Active(b))
        {
            continue;
        }
        f32 x, y, r;
        ButtonPlace(b, &x, &y, &r);
        Plate(x, y, r, k, sButtons[i].mFingers > 0);
        Text(b.mLabel, x, y, r * 1.6f, SDL_min(1.0f, k * 0.95f));
    }
    if (sMode == kMap)
    {
        return;
    }
    if (sMode == kMenu)
    {
        f32 x, y, r;
        DpadPlace(&x, &y, &r);
        Plate(x, y, r, k, false);
        const struct
        {
            u32 mBit;
            Label mLabel;
            f32 mDx, mDy;
        } kArms[] = {{kUp, kUpLabel, 0, -1}, {kDown, kDownLabel, 0, 1}, {kLeft, kLeftLabel, -1, 0}, {kRight, kRightLabel, 1, 0}};
        for (const auto& arm : kArms)
        {
            const f32 ax = x + arm.mDx * r * 0.62f, ay = y + arm.mDy * r * 0.62f;
            if (sDpadDir == arm.mBit)
            {
                Circle(ax, ay, r * 0.3f, Rgba(0xFFFFFF, SDL_min(1.0f, k * 0.3f)), 0);
            }
            Text(arm.mLabel, ax, ay, r * 0.5f, SDL_min(1.0f, k * 0.9f));
        }
        return;
    }
    const f32 stickR = kStickRadius * sLayout.mUnit;
    for (s32 i = 0; i < (sMode == kTwin ? 2 : 1); i++)
    {
        const Stick& s = sSticks[i];
        f32 x, y;
        StickHome(i, &x, &y);
        if (s.mOn)
        {
            x = s.mX;
            y = s.mY;
        }
        const f32 faint = s.mOn ? 1.0f : 0.5f;
        const f32 knob = SDL_min(1.0f, k * (s.mOn ? 0.5f : 0.35f));
        if (i == 0 && sMode == kCar)
        {
            Bar(x, y, k * 0.8f * faint, SDL_min(1.0f, k * 0.8f) * faint);
            Circle(x + s.mSlide * kSlideReach * sLayout.mUnit, y, kKnobRadius * sLayout.mUnit, Rgba(0xFFFFFF, knob), 0);
            continue;
        }
        Plate(x, y, stickR, k * 0.8f * faint, false);
        const bool firing = i == 1 && s.mOn && sqrtf(s.mDx * s.mDx + s.mDy * s.mDy) >= kFireForce;
        Circle(x + s.mDx * stickR, y + s.mDy * stickR, stickR * 0.42f, Rgba(firing ? 0xFFD84A : 0xFFFFFF, knob), 0);
    }
}
} // namespace PortTouch
