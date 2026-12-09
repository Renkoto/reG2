// The minimap in the HUD's bottom left corner in one of its skins, the MAP waypoint's arrow by the player, and the drawing
// both maps share.
#include "minimap.hpp"
#include "minimap_internal.hpp"
#include "Hud.hpp"
#if defined(GTA2_PORT_SDL)
#include "Camera.hpp"
#include "Draw.hpp"
#include "Game.hpp"
#include "Gang.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "ScriptManager.hpp"
#include "enums.hpp"
#include "explored.hpp"
#include "player_looks.hpp"
#include "gtx_0x106C.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "winmain.hpp"
#if defined(__ANDROID__)
#include "touch_controls.hpp"
#endif
#include <math.h>
#include <string.h>
#include <vector>
#endif

namespace PortMinimap
{
#if defined(GTA2_PORT_SDL)
namespace
{
const f32 kPi = 3.14159265f;

static_assert(kNumSlots * 2 <= 64, "port_DrawMinimap's textures (gbh_api.cpp kNumMinimapTextures)");

// A skin: a frame round the map (port/docs/minimap/assets/frames, tools/make_frames.py), in HUD pixels at 1x.
struct Skin
{
    Slot mFrame, mGlass; // drawn over the map, the glass first (kNumSlots for none)
    f32 mW, mH;
    f32 mInset; // the map's hole: the frame less this on each side
    bool mRound; // the map a disc in the hole
    // Lamps lit over the frame while the player is in a gang's territory: its colour, and red while the gang hates the
    // player or else green. Their top left in the frame; kNumSlots for none.
    Slot mGangLamp, mHostileLamp;
    f32 mGangLampAt[2], mHostileLampAt[2];
};
// In the order of the setting's names (settings.cpp kMinimapSkins).
const Skin kSkins[] = {
    // J, the police scanner (tools/designs.py police_scanner2 at 100x100).
    // Its own glass gives way to the old monitor's (minimap_look.cpp).
    {kScannerFrameSlot, kNumSlots, 100.0f, 100.0f, 13.0f, false, kScannerLampGangSlot, kScannerLampHostileSlot,
     {40.0f, 2.0f}, {89.0f, 4.0f}},
    // K, a plain black round radar after GTA3's (tools/designs.py radar_ring at 88x88).
    {kRadarFrameSlot, kNumSlots, 88.0f, 88.0f, 3.0f, true, kNumSlots, kNumSlots, {0, 0}, {0, 0}},
};
const f32 kMargin = 6.0f;
const f32 kGangIconSize = 8.0f;
// A gang that hates the player: its respect at most this.
const s32 kHostileRespect = -20;

// Blocks across the map: as many on foot, more in the same ratio as the game's view widens when its camera rises
// with speed.
const f32 kMinBlocksAcross = 24.0f;
const f32 kMaxBlocksAcross = 48.0f;
const f32 kRestHeight = 7.0f;

f32 BlocksAcross(const Sprite* pSprite)
{
    // The game's view is as wide as the camera's height above the player plus 8 (Camera::IsSpriteInView), 7 at rest.
    const f32 height = ToF(gViewCamera->mCurPos.mZ) - ToF(pSprite->mZpos) + 8.0f;
    return fminf(fmaxf(kMinBlocksAcross * height / kRestHeight, kMinBlocksAcross), kMaxBlocksAcross);
}


// A frame's see-through gaps (frame J's vents and the strip beside them) filled with its dark brown, once, so the game
// no longer shows through: texels outside the map's hole (inset texels at 1x) with the frame on both sides of them in
// their row or in their column. Rounded corners keep their outside.
void SealFrame(Slot slot, f32 inset)
{
    static bool sSealed[kNumSlots];
    if (sSealed[slot])
    {
        return;
    }
    sSealed[slot] = true;
    for (s32 s = 0; s < 2; s++)
    {
        Picture& p = sPictures[slot][s];
        const s32 w = p.mWidth, h = p.mHeight, hole = static_cast<s32>(inset * (s + 1) + 0.5f);
        const auto solid = [&](s32 x, s32 y) { return (p.mPixels[static_cast<size_t>(y) * w + x] >> 24) >= 128; };
        std::vector<s32> rowFirst(h, w), rowLast(h, -1), colFirst(w, h), colLast(w, -1);
        for (s32 y = 0; y < h; y++)
        {
            for (s32 x = 0; x < w; x++)
            {
                if (solid(x, y))
                {
                    rowFirst[y] = rowFirst[y] < x ? rowFirst[y] : x;
                    rowLast[y] = x;
                    colFirst[x] = colFirst[x] < y ? colFirst[x] : y;
                    colLast[x] = y;
                }
            }
        }
        for (s32 y = 0; y < h; y++)
        {
            for (s32 x = 0; x < w; x++)
            {
                const bool inHole = x >= hole && x < w - hole && y >= hole && y < h - hole;
                const bool enclosed = (x > rowFirst[y] && x < rowLast[y]) || (y > colFirst[x] && y < colLast[x]);
                if (!inHole && enclosed && !solid(x, y))
                {
                    p.mPixels[static_cast<size_t>(y) * w + x] = Rgba(0.1f, 0.07f, 0.05f, 1.0f);
                }
            }
        }
        p.mVersion++;
    }
}

// Pins up to this many times the map's half size away show at its edge.
const f32 kPinLeadOut = 2.0f;

// A target this far above or below the player (blocks) shows as a triangle pointing that way.
const f32 kLevelTolerance = 0.5f;

// Screen pixels per texel of the view's pictures: the 2x ones drawn at half size.
f32 TexelSize(const View& v)
{
    return v.mUi / (v.mScale + 1);
}

// Each gang's icon inside the map's edge, as GTA3's radar keeps its blips, the way the game's gang arrows lead: toward
// its information phone, above the phone once it is on the map. A gang without one: toward the nearest part of its
// territory. None while the player is in its territory. Icons that would overlap turn along the edge, away from each
// other.
void DrawTurfs(const View& v)
{
    const f32 inset = (kGangIconSize / 2 + 1.5f) * v.mUi, step = (kGangIconSize + 1.0f) * v.mUi;
    const f32 turn = step / ((v.mHole[2] - v.mHole[0]) / 2 - inset);
    f32 placed[16][2];
    s32 numPlaced = 0;
    for (const Gang* pGang : sGangs)
    {
        // The nearest point of all its zones.
        f32 bestX = 0, bestY = 0, best = 1e9f;
        for (const Turf& other : sTurfs)
        {
            if (other.mGang != pGang)
            {
                continue;
            }
            const f32 nx = fminf(fmaxf(v.mPlayerX, other.mRect[0]), other.mRect[2]);
            const f32 ny = fminf(fmaxf(v.mPlayerY, other.mRect[1]), other.mRect[3]);
            const f32 d = (nx - v.mPlayerX) * (nx - v.mPlayerX) + (ny - v.mPlayerY) * (ny - v.mPlayerY);
            if (d < best)
            {
                best = d;
                bestX = nx;
                bestY = ny;
            }
        }
        if (best < 0.01f)
        {
            continue;
        }
        const bool phone = pGang->mInfoPhoneX.mValue || pGang->mInfoPhoneY.mValue;
        if (phone)
        {
            bestX = ToF(pGang->mInfoPhoneX);
            bestY = ToF(pGang->mInfoPhoneY);
        }
        f32 x, y, out;
        if (phone && ToScreen(v, bestX, bestY, 0.0f, 0.85f, &x, &y, &out))
        {
            // The phone in view: the icon just above it, which says whose it is.
            DrawGangIcon(v, pGang->mArrowColour, x, y - 9.0f * v.mUi, kGangIconSize);
            continue;
        }
        f32 angle = atan2f(bestY - v.mPlayerY, bestX - v.mPlayerX);
        for (s32 tries = 0;; tries++)
        {
            // A point far out that way, held at the edge.
            ToScreen(v, v.mPlayerX + 1e4f * cosf(angle), v.mPlayerY + 1e4f * sinf(angle), inset, 1e9f, &x, &y, &out);
            s32 hit = -1;
            for (s32 i = 0; i < numPlaced && hit < 0; i++)
            {
                hit = fabsf(placed[i][0] - x) < step && fabsf(placed[i][1] - y) < step ? i : -1;
            }
            if (hit < 0 || tries == 4)
            {
                break;
            }
            const f32 away = remainderf(angle - atan2f(placed[hit][1] - v.mCentreY, placed[hit][0] - v.mCentreX), 2 * kPi);
            angle += away < 0 ? -turn : turn;
        }
        if (numPlaced < 16)
        {
            placed[numPlaced][0] = x;
            placed[numPlaced][1] = y;
            numPlaced++;
        }
        DrawGangIcon(v, pGang->mArrowColour, x, y, kGangIconSize);
    }
}

// The skin's lamps while the player is in a gang's territory (Player::get_gang_curr_location), as the respect meters
// show that gang: lit in its colour at full brightness, and red while it hates the player, else green.
void DrawLamps(const View& v, const Skin& skin, f32 frameLeft, f32 frameTop)
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    const Gang* pGang = pPlayer ? pPlayer->get_gang_curr_location() : NULL;
    f32 rgb[3];
    if (skin.mGangLamp == kNumSlots || !pGang || !GangColour(pGang->mArrowColour, rgb))
    {
        return;
    }
    const f32 high = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2]));
    const bool hostile = static_cast<s8>(pGang->GetRespectForPlayer(pPlayer->get_idx())) <= kHostileRespect;
    const struct
    {
        Slot mSlot;
        const f32* mAt;
        u32 mRgba;
    } lamps[2] = {
        {skin.mGangLamp, skin.mGangLampAt, Rgba(rgb[0] / high, rgb[1] / high, rgb[2] / high, v.mAlpha)},
        {skin.mHostileLamp, skin.mHostileLampAt, hostile ? Rgba(1.0f, 0.2f, 0.12f, v.mAlpha) : Rgba(0.3f, 1.0f, 0.25f, v.mAlpha)},
    };
    for (const auto& lamp : lamps)
    {
        const Picture& p = sPictures[lamp.mSlot][v.mScale];
        const f32 k = TexelSize(v);
        DrawIcon(v, lamp.mSlot, frameLeft + lamp.mAt[0] * v.mUi + p.mWidth * k / 2, frameTop + lamp.mAt[1] * v.mUi + p.mHeight * k / 2,
                 lamp.mRgba);
    }
}
} // namespace

View IconView(f32 ui)
{
    View v = {};
    v.mUi = ui;
    v.mScale = ui >= 1.5f ? 1 : 0;
    v.mAlpha = 1.0f;
    return v;
}

void DrawRect(f32 left, f32 top, f32 right, f32 bottom, u32 rgba)
{
    const f32 xyuv[24] = {left, top, 0, 0, right, top, 0, 0, right, bottom, 0, 0, left, top, 0, 0, right, bottom, 0, 0, left, bottom, 0, 0};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6);
}

void DrawPicture(Slot slot, s32 scale, const f32* pXyuv, const u32* pColours, s32 count)
{
    const Picture& p = sPictures[slot][scale];
    port_DrawMinimap(slot * 2 + scale, p.mWidth, p.mHeight, p.mPixels.data(), p.mVersion, pXyuv, pColours, count);
}

void DrawIcon(const View& v, Slot slot, f32 x, f32 y, u32 rgba, f32 size)
{
    DrawTurned(slot, v.mScale, x, y, TexelSize(v) * size, 0.0f, rgba);
}

void DrawTurned(Slot slot, s32 scale, f32 x, f32 y, f32 k, f32 angle, u32 rgba)
{
    const Picture& p = sPictures[slot][scale];
    if (!p.mWidth)
    {
        return;
    }
    const f32 hw = p.mWidth * k / 2, hh = p.mHeight * k / 2;
    const f32 s = sinf(angle), c = cosf(angle);
    const f32 corners[4][4] = {{-hw, -hh, 0, 0}, {hw, -hh, 1, 0}, {hw, hh, 1, 1}, {-hw, hh, 0, 1}};
    f32 pts[4][4];
    for (s32 i = 0; i < 4; i++)
    {
        const f32 cx = corners[i][0], cy = corners[i][1];
        pts[i][0] = x + cx * c + cy * s;
        pts[i][1] = y - cx * s + cy * c;
        pts[i][2] = corners[i][2];
        pts[i][3] = corners[i][3];
    }
    const s32 order[6] = {0, 1, 2, 0, 2, 3};
    f32 xyuv[24];
    u32 colours[6];
    for (s32 i = 0; i < 6; i++)
    {
        memcpy(&xyuv[i * 4], pts[order[i]], sizeof(pts[0]));
        colours[i] = rgba;
    }
    DrawPicture(slot, scale, xyuv, colours, 6);
}

void DrawTriangle(f32 x, f32 y, f32 size, bool up, u32 rgba)
{
    const f32 dir = up ? -1.0f : 1.0f;
    const f32 xyuv[12] = {x - size, y - dir * size * 0.6f, 0, 0, x + size, y - dir * size * 0.6f, 0, 0, x, y + dir * size * 0.8f, 0, 0};
    const u32 colours[3] = {rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 3);
}

bool ToScreen(const View& v, f32 wx, f32 wy, f32 inset, f32 maxOut, f32* pX, f32* pY, f32* pOut)
{
    const f32 halfW = (v.mHole[2] - v.mHole[0]) / 2 - inset;
    const f32 halfH = (v.mHole[3] - v.mHole[1]) / 2 - inset;
    const f32 dx = (wx - v.mPlayerX) * v.mPixelsPerBlock;
    const f32 dy = (wy - v.mPlayerY) * v.mPixelsPerBlock;
    const f32 out = v.mRound ? sqrtf(dx * dx / (halfW * halfW) + dy * dy / (halfH * halfH)) : fmaxf(fabsf(dx) / halfW, fabsf(dy) / halfH);
    *pOut = out;
    if (out > maxOut)
    {
        return false;
    }
    const f32 k = out > 1.0f ? 1.0f / out : 1.0f;
    f32 lx = dx * k, ly = dy * k;
    Lens(v, &lx, &ly);
    *pX = v.mCentreX + lx;
    *pY = v.mCentreY + ly;
    return true;
}

f32 EdgeAlpha(f32 out)
{
    return out <= 1.0f ? 1.0f : (out >= 5.0f ? 0.5f : 1.0f - 0.5f * (out - 1.0f) / 4.0f);
}

void DrawMap(const View& v, bool styled)
{
    const f32* h = v.mHole;
    const f32 ppb = v.mPixelsPerBlock;
    const auto u = [&](f32 sx) { return (v.mPlayerX + (sx - v.mCentreX) / ppb) / kMapBlocks; };
    const auto w = [&](f32 sy) { return (v.mPlayerY + (sy - v.mCentreY) / ppb) / kMapBlocks; };
    const f32 left = fmaxf(h[0], v.mCentreX - v.mPlayerX * ppb);
    const f32 top = fmaxf(h[1], v.mCentreY - v.mPlayerY * ppb);
    const f32 right = fminf(h[2], v.mCentreX + (kMapBlocks - v.mPlayerX) * ppb);
    const f32 bottom = fminf(h[3], v.mCentreY + (kMapBlocks - v.mPlayerY) * ppb);
    const Slot slot = styled ? kStyledSlot : kMapSlot;
    const u32 empty = Rgba(0.04f, 0.06f, 0.08f, v.mAlpha), white = Rgba(1, 1, 1, v.mAlpha);
    if (v.mRound)
    {
        // A fan round the disc, a little past the hole to slide under the frame's ring; off the map's edge the empty
        // map's colour, the map clipped to its own edge.
        const s32 kSides = 48;
        const f32 radius = (h[2] - h[0]) / 2 + 0.5f * v.mUi;
        f32 xyuv[kSides * 12];
        u32 colours[kSides * 3];
        for (s32 i = 0; i < kSides; i++)
        {
            const f32 a0 = 2 * kPi * i / kSides, a1 = 2 * kPi * (i + 1) / kSides;
            const f32 pts[3][2] = {{v.mCentreX, v.mCentreY},
                                   {v.mCentreX + radius * cosf(a0), v.mCentreY + radius * sinf(a0)},
                                   {v.mCentreX + radius * cosf(a1), v.mCentreY + radius * sinf(a1)}};
            for (s32 k = 0; k < 3; k++)
            {
                f32* p = &xyuv[(i * 3 + k) * 4];
                p[0] = pts[k][0];
                p[1] = pts[k][1];
                p[2] = u(pts[k][0]);
                p[3] = w(pts[k][1]);
            }
        }
        for (u32& c : colours)
        {
            c = empty;
        }
        port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, kSides * 3);
        if (right > left && bottom > top)
        {
            for (u32& c : colours)
            {
                c = white;
            }
            const f32 clip[4] = {left, top, right, bottom};
            port_ClipMinimap(clip);
            DrawPicture(slot, 0, xyuv, colours, kSides * 3);
            port_ClipMinimap(h);
        }
        return;
    }
    // Off the map's edge: the empty map's colour.
    DrawRect(h[0], h[1], h[2], h[3], empty);
    if (right <= left || bottom <= top)
    {
        return;
    }
    const f32 xyuv[24] = {left, top, u(left), w(top), right, top, u(right), w(top), right, bottom, u(right), w(bottom),
                          left, top, u(left), w(top), right, bottom, u(right), w(bottom), left, bottom, u(left), w(bottom)};
    const u32 colours[6] = {white, white, white, white, white, white};
    DrawPicture(slot, 0, xyuv, colours, 6);
}

// A sprite of the player's style as the HUD draws them (DrawFigure), see-through below alpha 1 (CalcQuadFlags' mode 1,
// 31 steps).
static void DrawSprite(s32 type, s16 sprite, s32 paletteType, s16 remap, f32 x, f32 y, f32 width, f32 alpha)
{
    if (sprite < 0 || sprite >= gGtx_0x106C->GetSpriteBaseOfType(type))
    {
        return;
    }
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(type, sprite));
    const s32 texels = pIndex ? (pIndex->mWidth > pIndex->mHeight ? pIndex->mWidth : pIndex->mHeight) : 0;
    if (!texels)
    {
        return;
    }
    const bool faded = alpha < 0.99f;
    DrawFigure(type, sprite, Fix16(x), Fix16(y), Ang16(0), Fix16(width / texels), paletteType, remap, faded ? 1 : 0,
               faded ? static_cast<u8>(alpha * 31.0f + 0.5f) : 0, false);
}

void DrawGangIcon(const View& v, s32 arrowColour, f32 x, f32 y, f32 size)
{
    // The respect meters' icon: user sprite 63 plus the gang's arrow colour (Hud_GangRespectBars).
    const s16 sprite = static_cast<s16>(63 + arrowColour);
    DrawSprite(sprite_types_enum::user_6, sprite, palette_types_enum::sprites_2, 0, x, y, v.mUi * size, v.mAlpha);
}

void DrawPhone(const View& v, s32 arrowColour, f32 x, f32 y, f32 alpha)
{
    // The phones' colours by the arrow's (Hud.cpp get_phone_colour).
    const Slot slot = arrowColour == 1   ? kPhoneYellowSlot
                      : arrowColour == 2 ? kPhoneRedSlot
                      : arrowColour == 3 ? kPhoneGreenSlot
                                         : kPhoneInfoSlot;
    DrawIcon(v, slot, x, y, Rgba(1, 1, 1, alpha));
}

bool PhoneShown(f32 x, f32 y, bool city)
{
    return !(gScriptManager && gScriptManager->IsOnMission()) && (!city || PortExplored::IsExplored(x, y));
}

bool PhoneAvailable(const Hud_ArrowTargets& t)
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    return !pPlayer || !t.mGangInfo.mGang || t.mGangInfo.mGang->GetRespectForPlayer(pPlayer->get_idx()) >= t.mGangInfo.mMinRespect;
}

u32 TargetColour(f32 alpha)
{
    // Pink, as GTA3's radar shows a job's targets, apart from the phones' red.
    return Rgba(1.0f, 0.35f, 0.8f, alpha);
}

// With pSpots, where a marker would be drawn goes there instead: true.
static bool Spotted(std::vector<Spot>* pSpots, const View& v, f32 x, f32 y)
{
    if (pSpots)
    {
        pSpots->push_back(Spot{x, y, 8.0f * v.mUi});
    }
    return pSpots != NULL;
}

// The HUD's arrows: a job's targets and, off a job, the phones (PhoneShown); city: the MAP's, wherever they are.
static void DrawTargets(const View& v, f32 playerZ, bool city, std::vector<Spot>* pSpots)
{
    for (Hud_Arrow& arrow : gHud_2B00->mArrows.mArray)
    {
        if (arrow.HasNeitherTarget())
        {
            continue;
        }
        const Hud_ArrowTargets& t = arrow.mTargets;
        const ArrowTrace* traces[2] = {&t.mPrimaryTarget, &t.mSecondaryTarget};
        for (const ArrowTrace* pTrace : traces)
        {
            if (pTrace->HasNoTarget())
            {
                continue;
            }
            const f32 wx = ToF(pTrace->mAimX), wy = ToF(pTrace->mAimY), wz = ToF(pTrace->mAimZ);
            f32 x, y, out;
            if (t.mGangInfo.mGang)
            {
                // A phone on the minimap where its arrow shows or within twice the map's size; on the MAP where it is.
                if (!PhoneShown(wx, wy, city) || !ToScreen(v, wx, wy, 3.0f * v.mUi, city ? 1.0f : 2.0f, &x, &y, &out) ||
                    (out > 1.0f && !arrow.IsVisible()))
                {
                    continue;
                }
                if (Spotted(pSpots, v, x, y))
                {
                    continue;
                }
                const bool job = t.mArrowColour >= 1 && t.mArrowColour <= 3;
                const f32 locked = !job || PhoneAvailable(t) ? 1.0f : kLockedAlpha;
                DrawPhone(v, t.mArrowColour, x, y, EdgeAlpha(out) * v.mAlpha * locked);
                continue;
            }
            // A job's target, at the edge when far.
            ToScreen(v, wx, wy, 3.0f * v.mUi, 1e9f, &x, &y, &out);
            if (Spotted(pSpots, v, x, y))
            {
                continue;
            }
            const f32 alpha = EdgeAlpha(out) * v.mAlpha;
            const f32 dz = wz - playerZ;
            if (fabsf(dz) <= kLevelTolerance)
            {
                DrawIcon(v, kGreyBlipSlot, x, y, TargetColour(alpha), kTargetSize);
            }
            else
            {
                const f32 size = 3.5f * v.mUi;
                DrawTriangle(x, y, size * 1.4f, dz > 0, Rgba(0, 0, 0, alpha));
                DrawTriangle(x, y, size, dz > 0, TargetColour(alpha));
            }
        }
    }
}

void DrawMarkers(const View& v, f32 playerZ, bool city, std::vector<Spot>* pSpots)
{
    const f32 inset = city ? 0.0f : 4.0f * v.mUi;
    f32 x, y, out;
    for (const Pin& pin : sPins)
    {
        // As GTA3's radar: a place a little past the minimap's edge already shows there, fading, before it comes into view.
        if (Found(pin) && ToScreen(v, pin.mX, pin.mY, inset, city ? 1.0f : kPinLeadOut, &x, &y, &out) &&
            !Spotted(pSpots, v, x, y))
        {
            DrawIcon(v, pin.mSlot, x, y, Rgba(1, 1, 1, EdgeAlpha(out) * v.mAlpha));
        }
    }
    DrawTargets(v, playerZ, city, pSpots);
    if (sWaypoint && ToScreen(v, sWaypointX, sWaypointY, inset, city ? 1.0f : 1e9f, &x, &y, &out) && !Spotted(pSpots, v, x, y))
    {
        DrawIcon(v, kWaypointSlot, x, y, Rgba(1, 1, 1, v.mAlpha));
    }
}

void DrawPlayer(const View& v, const Sprite* pSprite, f32 x, f32 y)
{
    // A heading of 0 faces south, +y (char.cpp moves by its sine and cosine), the arrow's picture north: half a turn more.
    const f32 angle = pSprite->mRotation.rValue * (2.0f * kPi / 1440.0f) + kPi;
    DrawTurned(kArrowSlot, v.mScale, x, y, TexelSize(v), angle, Rgba(1, 1, 1, v.mAlpha));
}
#endif

namespace
{
bool sHidesArrows;
} // namespace

bool HidesArrows()
{
    return sHidesArrows;
}

namespace
{
f32 sMinimapRect[4];
bool sMinimapDrawn;
} // namespace

bool MinimapRect(f32* pRect)
{
    memcpy(pRect, sMinimapRect, sizeof(sMinimapRect));
    return sMinimapDrawn;
}

void Draw()
{
#if defined(GTA2_PORT_SDL)
    sHidesArrows = false;
    sMinimapDrawn = false;
    // None in a network game: it would show the players the game's arrows hide, and more streets than CAMERA ZOOM.
    if (IsNetworkGame())
    {
        return;
    }
    const Sprite* pSprite = PortSettings::Minimap() && gViewCamera ? ReadySprite() : NULL;
    if (!pSprite)
    {
        return;
    }
    const Skin& skin = kSkins[PortSettings::MinimapSkin()];
    // At the screen's bottom left, kept at its distance from that corner of the safe area. The touch controls' stick has
    // that corner: then under the respect bars (three rows 27 apart from 11, Hud.cpp), smaller if the stick needs it.
    const f32 hud = ToF(gViewCamera->mUiScale);
    f32 ui = hud;
    bool top = false;
#if defined(__ANDROID__)
    if (PortTouch::Shown())
    {
        top = true;
        ui = fminf(ui, (PortTouch::LeftStickTop() - ToF(UI_Y(Fix16(0))) - 92 * hud) / (skin.mH + 2 * kMargin));
    }
#endif
    View v = IconView(ui);
    v.mRound = skin.mRound;
    const f32 frameLeft = ToF(UI_X(Fix16(0))) + kMargin * v.mUi;
    const f32 frameTop = top ? ToF(UI_Y(Fix16(0))) + 92 * hud + kMargin * v.mUi : ToF(UI_Y(Fix16(480))) - (kMargin + skin.mH) * v.mUi;
    sMinimapRect[0] = frameLeft, sMinimapRect[1] = frameTop;
    sMinimapRect[2] = frameLeft + skin.mW * v.mUi, sMinimapRect[3] = frameTop + skin.mH * v.mUi;
    sMinimapDrawn = true;
    v.mHole[0] = frameLeft + skin.mInset * v.mUi;
    v.mHole[1] = frameTop + skin.mInset * v.mUi;
    v.mHole[2] = frameLeft + (skin.mW - skin.mInset) * v.mUi;
    v.mHole[3] = frameTop + (skin.mH - skin.mInset) * v.mUi;
    v.mCentreX = (v.mHole[0] + v.mHole[2]) / 2;
    v.mCentreY = (v.mHole[1] + v.mHole[3]) / 2;
    v.mPlayerX = ToF(pSprite->mXy.x);
    v.mPlayerY = ToF(pSprite->mXy.y);
    v.mPixelsPerBlock = (v.mHole[2] - v.mHole[0]) / BlocksAcross(pSprite);
    // A brief's face (from x 8 of the layout, which is centred) and text reach this corner on narrower screens: faded
    // while one shows there.
    f32 briefLeft;
    {
        PortUiCentred centred;
        briefLeft = ToF(UI_X(Fix16(8)));
    }
    v.mAlpha = !top && gHud_2B00->mBrief.mCurrBriefs && frameLeft + skin.mW * v.mUi > briefLeft ? 0.3f : 1.0f;

    v.mLens = ScreenLens();
    if (!skin.mRound)
    {
        ReadyGlass(skin.mFrame, skin.mInset);
    }
    // The map a little past the hole, under the frame: no gap where the frame's edge falls between pixels.
    v.mBleed = v.mRound ? 0.0f : v.mUi;
    const f32 clip[4] = {v.mHole[0] - v.mBleed, v.mHole[1] - v.mBleed, v.mHole[2] + v.mBleed, v.mHole[3] + v.mBleed};
    port_ClipMinimap(clip);
    DrawScreenMap(v);
    DrawThreats(v);
    DrawMarkers(v, ToF(pSprite->mZpos), false);
    DrawPlayer(v, pSprite, v.mCentreX, v.mCentreY);
    DrawTurfs(v);
    DrawScreenOver(v);
    port_ClipMinimap(NULL);
    const f32 frameX = frameLeft + skin.mW / 2 * v.mUi, frameY = frameTop + skin.mH / 2 * v.mUi;
    if (skin.mGlass != kNumSlots)
    {
        DrawIcon(v, skin.mGlass, frameX, frameY, Rgba(1, 1, 1, v.mAlpha));
    }
    SealFrame(skin.mFrame, skin.mInset);
    DrawIcon(v, skin.mFrame, frameX, frameY, Rgba(1, 1, 1, v.mAlpha));
    DrawLamps(v, skin, frameLeft, frameTop);
    sHidesArrows = PortSettings::MinimapOnly();
#endif
}

Hud_Arrow* WaypointArrow()
{
    static Hud_Arrow sArrow;
    return &sArrow;
}

void Update()
{
#if defined(GTA2_PORT_SDL)
    // The cells round the player that fit in the minimap's view, shown or not, are explored.
    const Sprite* pSprite = gViewCamera && !IsNetworkGame() ? ReadySprite() : NULL;
    if (pSprite)
    {
        PortExplored::Mark(ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), BlocksAcross(pSprite));
    }
    Step();
    StepScreen();
    Hud_Arrow& arrow = *WaypointArrow();
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!sWaypoint || !pPlayer || IsNetworkGame())
    {
        arrow.ClearTargets();
        return;
    }
    if (arrow.HasNeitherTarget())
    {
        arrow.PortStart(-1);
        // The game's job arrow (user sprite 0) in the waypoint's colour (PortArrowDecode).
        arrow.mTargets.mArrowSprtIdx = PortArrowIndex(PortPlayerLook{0, 0, kPortArrowPalette, 0});
    }
    // At the player's height: the waypoint is a place on the map, not a level.
    Fix16 x, y, z;
    pPlayer->get_pos(&x, &y, &z);
    arrow.SetArrowAim(Fix16(sWaypointX), Fix16(sWaypointY), z);
    arrow.Service();
#endif
}

void DrawWaypointArrow()
{
#if defined(GTA2_PORT_SDL)
    if (sWaypoint && !HidesArrows())
    {
        WaypointArrow()->DrawArrow();
    }
#endif
}
} // namespace PortMinimap
