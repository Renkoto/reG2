#include "car_blood.hpp"
#include "Camera.hpp"
#include "Car.hpp"
#include "CarInfoTable.hpp"
#include "ObjectDefinitions.hpp"
#include "Ped.hpp"
#include "TextureCache.hpp"
#include "char.hpp"
#include "debug.hpp"
#include "enums.hpp"
#include "frame_loop.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "net_hooks.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include <math.h>
#include <string.h>

namespace PortCarBlood
{
namespace
{
// A splatter on the edge of the car the ped hit, a few drops thrown in from it: # a drop, the hit edge the top row.
const s32 kShapeW = 7, kShapeH = 7;
const char* const kShapes[] = {".####.."
                               "######."
                               ".####.#"
                               "..##..."
                               "..#..#."
                               "......."
                               "...#...",
                               "..###.."
                               ".#####."
                               "#.###.."
                               "..##..."
                               ".#.#..."
                               "...#..."
                               ".......",
                               ".#####."
                               "######."
                               ".##.##."
                               "..#..#."
                               "....#.."
                               "......."
                               "..#...."};
// The game's reds, dark to light: the blood pool's darkest (ParticleManager::SpawnBlood's last frame, from
// mDef112BaseSpriteIdx) and the blood splat's (code object sprite 4), the same in every style. A drop takes the one of
// the car's paint under it, so that it keeps the pre-rendered car's shading and highlights.
struct Red
{
    s16 mSprite; // < 0: the pool's
    u8 mColour;
};
const Red kReds[] = {{-1, 50}, {4, 44}, {4, 42}, {4, 41}, {4, 37}, {4, 35}};
const s32 kNumReds = sizeof(kReds) / sizeof(kReds[0]);
const s16 kPoolSprite = 191 + 5;
const s32 kBaseRed = 1, kLightStep = 32; // the paint's average shade, and a red lighter or darker every kLightStep
const u32 kAlpha = 0xA0; // drawn as a translucent sprite (Sprite::ComputeDrawFlags): the paint shows through
// A car's drops: a splatter adds those not there yet, or nothing once they would pass kMaxDrops. None ever goes but
// with a repair: hit after hit the car fills up to a few splatters, then stays as it is.
const s32 kMaxDrops = 64;
const s32 kMaxCars = 32; // past them the car hit the longest ago is cleaned
const f64 kSamePed = 1.0; // seconds: the same ped hit again by the same car (or a network client's resimulated tick)
// A hit that leaves blood: hard enough to kill outright (Char::HandleCarImpact), a player from 0.3, any other ped from
// 0.2; a slower one, even one the game kills by, leaves none, nor the ped's pool any track.
const s32 kHard = 0xCCC, kHardOnPlayer = 0x1333;
const s32 kMaxStruck = 16;
const f64 kStruckSeconds = 5.0; // from the hit to the ped's death and pool

struct Struck
{
    u32 mPed;
    f64 mTime;
    bool mHard;
};

struct Splat
{
    u8 mShape;
    u8 mTurn; // quarter turns, then 4 more for mirrored
    u8 mX, mY; // its top left texel on the car's sprite
};

struct Drop
{
    u8 mX, mY; // the car's texel
    u8 mRed; // its kReds
};

struct Bloody
{
    const Car* mpCar;
    s16 mInstanceId;
    s16 mCarSprite; // the car's when hit: a wreck's is another
    u32 mLastPed;
    f64 mLastHit;
    s32 mHits;
    s32 mNumDrops;
    Drop mDrops[kMaxDrops];
};

Bloody sCars[kMaxCars];
Struck sStruck[kMaxStruck];
s32 sNextStruck;

const sprite_index* SpriteIndex(s32 type, s16 idx)
{
    return gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(type, idx));
}

bool Same(const Bloody& b, const Car* pCar)
{
    return b.mpCar == pCar && b.mInstanceId == pCar->mCarSprite->mInstanceId && b.mCarSprite == pCar->mCarSprite->mTypeSpriteIdx;
}

// A drop at (x, y) of a splat as turned (its shape square).
bool Pixel(const Splat& s, s32 x, s32 y)
{
    s32 tx = x, ty = y;
    switch (s.mTurn & 3)
    {
        case 1:
            tx = kShapeW - 1 - y;
            ty = x;
            break;
        case 2:
            tx = kShapeW - 1 - x;
            ty = kShapeH - 1 - y;
            break;
        case 3:
            tx = y;
            ty = kShapeH - 1 - x;
            break;
    }
    if (s.mTurn & 4)
    {
        tx = kShapeW - 1 - tx;
    }
    const char c = kShapes[s.mShape][ty * kShapeW + tx];
    return c == '#';
}

// Every drop on the car's paint, not on the road beside it.
bool Fits(const sprite_index* pCar, const Splat& s)
{
    if (s.mX + kShapeW > pCar->mWidth || s.mY + kShapeH > pCar->mHeight)
    {
        return false;
    }
    for (s32 y = 0; y < kShapeH; y++)
    {
        for (s32 x = 0; x < kShapeW; x++)
        {
            if (Pixel(s, x, y) && !pCar->mpData[(s.mY + y) * 256 + s.mX + x])
            {
                return false;
            }
        }
    }
    return true;
}

// Where the ped was hit, then a texel at a time toward the car's middle, the first place the splat fits.
bool Place(const sprite_index* pCar, s32 hitX, s32 hitY, Splat* pSplat)
{
    const s32 x0 = hitX - kShapeW / 2, y0 = hitY - kShapeH / 2;
    const s32 dx = (pCar->mWidth - kShapeW) / 2 - x0, dy = (pCar->mHeight - kShapeH) / 2 - y0;
    const s32 adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    const s32 steps = adx > ady ? adx : ady;
    for (s32 i = 0; i <= steps; i++)
    {
        const s32 x = steps ? x0 + dx * i / steps : x0;
        const s32 y = steps ? y0 + dy * i / steps : y0;
        if (x < 0 || y < 0)
        {
            continue;
        }
        pSplat->mX = static_cast<u8>(x);
        pSplat->mY = static_cast<u8>(y);
        if (Fits(pCar, *pSplat))
        {
            return true;
        }
    }
    return false;
}

// Tyres through a pool of blood (a dead ped's, ParticleManager::SpawnBlood, as long as the game shows it) leave a short
// red track: the game's own medium red skid (the skid objects of a surface 1 no surface has), laid end to end, its frames
// from the second (a tyre carries little blood) to a few drops as it runs dry.
const s32 kRedSkid = objects::medium_red_skid_121;
const s32 kMaxPools = 32;
const f64 kPoolSeconds = 800 / 30.0; // its particle's 800 ticks
const f32 kTrack = 0.75f; // blocks of track a wheel leaves
const f32 kMark = 0.25f; // the skid's length, 16 texels
const s32 kMaxMarks = 256;
const f64 kMarkSeconds = 20.0, kDrySeconds = 2.0; // a mark stays, then dries a frame every kDrySeconds
const s32 kMaxTyres = 16;
// Rows of the grown pool's sprite red from its texel 0 to 16: a track takes its colours, opaque, as one with it.
const s32 kPoolRows[] = {5, 6, 8, 10};
const s32 kPoolRowsN = sizeof(kPoolRows) / sizeof(kPoolRows[0]);

struct BloodPool
{
    f32 mX, mY;
    f64 mBorn;
};

struct Mark
{
    f32 mX, mY, mZ, mAngle; // its middle, and its length's angle on the ground
    s32 mFrame; // 1 fresh to 3 drops
    f64 mBorn;
};

struct Tyres
{
    const Car* mpCar;
    s16 mInstanceId;
    f32 mX[4], mY[4]; // each wheel at its last mark
    f32 mLeft[4]; // blocks of track it still has
    f32 mWasX[4], mWasY[4]; // each wheel when last drawn
    f64 mSeen;
};

BloodPool sPools[kMaxPools];
s32 sNextPool;
Mark sMarks[kMaxMarks];
s32 sNextMark;
Tyres sTyres[kMaxTyres];

// The car's wheels on the ground, as CarPhysics::UpdateWheelSkidEffects lays its skids: rear left, rear right, front
// right, front left.
void Wheels(const Car* pCar, const Sprite* pSprite, f32* pX, f32* pY)
{
    const CarInfo_2C* pInfo = gCarInfo_808->GetInfoAtIdx(const_cast<Car*>(pCar)->GetCarModelForPhysics());
    const Fix16 hw = pCar->GetCarWidth() * Fix16(7) / Fix16(16);
    const Fix16 rear = pCar->ApplyScale(pInfo->mRearWheelOffset), front = pCar->ApplyScale(pInfo->mFrontWheelOffset);
    const Fix16 xs[4] = {-hw, hw, hw, -hw};
    const Fix16 ys[4] = {rear, rear, front, front};
    for (s32 i = 0; i < 4; i++)
    {
        Fix16_Point p(xs[i], ys[i]);
        p.RotateByAngle(pSprite->mRotation);
        pX[i] = (pSprite->mXy.x + p.x).ToFloat();
        pY[i] = (pSprite->mXy.y + p.y).ToFloat();
    }
}

// A red pixel of the pool as the game shows it at that age (Particle_4C::UpdateStaticAnim_state_39: a frame every 4
// ticks up to the 6th, unturned, centred on it).
bool InPool(const BloodPool& p, f64 age, f32 x, f32 y)
{
    const s32 frame = static_cast<s32>(age * 30.0 / 4.0) < 5 ? static_cast<s32>(age * 30.0 / 4.0) : 5;
    const sprite_index* pIndex =
        SpriteIndex(sprite_types_enum::code_obj2_8, static_cast<s16>(gObjectDefinitions->mDef112BaseSpriteIdx + 191 + frame));
    const s32 tx = static_cast<s32>(floorf((x - p.mX) * 64.0f + pIndex->mWidth / 2.0f));
    const s32 ty = static_cast<s32>(floorf((y - p.mY) * 64.0f + pIndex->mHeight / 2.0f));
    return tx >= 0 && tx < pIndex->mWidth && ty >= 0 && ty < pIndex->mHeight && pIndex->mpData[ty * 256 + tx] != 0;
}

// The car's wheels that rolled over a pool since the last frame start a track, and those with track left lay a mark
// every kMark blocks.
void LayTracks(const Car* pCar, const Sprite* pSprite)
{
    const f64 now = PortFrameLoop::WorldSeconds();
    const f32 cx = pSprite->mXy.x.ToFloat(), cy = pSprite->mXy.y.ToFloat();
    bool nearPool = false;
    for (s32 i = 0; i < kMaxPools && !nearPool; i++)
    {
        nearPool = now - sPools[i].mBorn < kPoolSeconds && fabsf(sPools[i].mX - cx) < 2.0f && fabsf(sPools[i].mY - cy) < 2.0f;
    }
    Tyres* pT = NULL;
    for (s32 i = 0; i < kMaxTyres && !pT; i++)
    {
        if (sTyres[i].mpCar == pCar && sTyres[i].mInstanceId == pSprite->mInstanceId)
        {
            pT = &sTyres[i];
        }
    }
    f32 wx[4], wy[4];
    if (!pT && nearPool)
    {
        // A free one, or one whose tracks are dry
        for (s32 k = 0; k < kMaxTyres && !pT; k++)
        {
            const Tyres& t = sTyres[k];
            if (!t.mpCar || t.mLeft[0] + t.mLeft[1] + t.mLeft[2] + t.mLeft[3] <= 0.0f)
            {
                pT = &sTyres[k];
            }
        }
        if (pT)
        {
            pT->mpCar = pCar;
            pT->mInstanceId = pSprite->mInstanceId;
            pT->mSeen = 0.0;
            for (s32 k = 0; k < 4; k++)
            {
                pT->mLeft[k] = 0.0f;
            }
        }
    }
    if (!pT)
    {
        return;
    }
    Wheels(pCar, pSprite, wx, wy);
    if (now - pT->mSeen > 0.2)
    {
        memcpy(pT->mWasX, wx, sizeof(wx));
        memcpy(pT->mWasY, wy, sizeof(wy));
    }
    pT->mSeen = now;
    for (s32 w = 0; w < 4 && nearPool; w++)
    {
        // Along its way since the last frame, a texel at a time: a fast wheel doesn't jump over a pool.
        const f32 dx = wx[w] - pT->mWasX[w], dy = wy[w] - pT->mWasY[w];
        const s32 steps = fabsf(dx) + fabsf(dy) < 1.0f ? static_cast<s32>((fabsf(dx) + fabsf(dy)) * 64.0f) + 1 : 1;
        bool wet = false;
        for (s32 i = 0; i < kMaxPools && !wet; i++)
        {
            const f64 age = now - sPools[i].mBorn;
            for (s32 k = 1; k <= steps && !wet && age < kPoolSeconds; k++)
            {
                wet = InPool(sPools[i], age, wx[w] - dx * (steps - k) / steps, wy[w] - dy * (steps - k) / steps);
            }
        }
        if (wet)
        {
            if (pT->mLeft[w] <= 0.0f)
            {
                pT->mX[w] = wx[w];
                pT->mY[w] = wy[w];
            }
            pT->mLeft[w] = kTrack;
        }
    }
    for (s32 w = 0; w < 4; w++)
    {
        pT->mWasX[w] = wx[w];
        pT->mWasY[w] = wy[w];
    }
    const f32 z = pSprite->mZpos.ToFloat();
    for (s32 w = 0; w < 4; w++)
    {
        const f32 dx = wx[w] - pT->mX[w], dy = wy[w] - pT->mY[w];
        const f32 len = sqrtf(dx * dx + dy * dy);
        if (pT->mLeft[w] <= 0.0f || len < kMark)
        {
            continue;
        }
        if (len > 1.0f) // a jump (a respawn, a teleport)
        {
            pT->mLeft[w] = 0.0f;
        }
        // Marks end to end along the way, from the last one's end.
        f32 x = pT->mX[w], y = pT->mY[w];
        while (pT->mLeft[w] > 0.0f && (wx[w] - x) * (wx[w] - x) + (wy[w] - y) * (wy[w] - y) >= kMark * kMark)
        {
            Mark& m = sMarks[sNextMark];
            sNextMark = (sNextMark + 1) % kMaxMarks;
            m.mX = x + dx / len * kMark * 0.5f;
            m.mY = y + dy / len * kMark * 0.5f;
            m.mZ = z;
            m.mAngle = atan2f(dy, dx);
            m.mFrame = 1 + static_cast<s32>((kTrack - pT->mLeft[w]) * 3 / kTrack);
            m.mBorn = now;
            pT->mLeft[w] -= kMark;
            x += dx / len * kMark;
            y += dy / len * kMark;
        }
        pT->mX[w] = x;
        pT->mY[w] = y;
    }
}

// The ped's last hits by a car, if any lately.
Struck* FindStruck(const Ped* pPed)
{
    for (s32 i = 0; i < kMaxStruck; i++)
    {
        const f64 age = PortFrameLoop::WorldSeconds() - sStruck[i].mTime;
        if (sStruck[i].mPed == pPed->mId && sStruck[i].mTime > 0.0 && age >= 0.0 && age < kStruckSeconds)
        {
            return &sStruck[i];
        }
    }
    return NULL;
}

u32 Hash(u32 a, u32 b)
{
    u32 h = a * 0x9E3779B1u ^ b * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 13;
    return h;
}
} // namespace

void Hit(Car* pCar, Char* pChar, const Fix16_Point& impact)
{
    if (gPortNoDraw || !pCar || !pChar || !pChar->mpPed || !pChar->mSpritePtr || !pCar->mCarSprite || !gGtx_0x106C)
    {
        return;
    }
    Ped* pPed = pChar->mpPed;
    const bool hard = pPed->mInvulnerability <= 0 &&
        impact.GetLength_41E260().mValue >= (pPed->mPedType == ped_type::player_2 && pCar->mPedType != ped_type::player_2 ? kHardOnPlayer : kHard);
    Struck* pS = FindStruck(pPed);
    if (!pS)
    {
        pS = &sStruck[sNextStruck];
        sNextStruck = (sNextStruck + 1) % kMaxStruck;
        pS->mPed = pPed->mId;
        pS->mHard = false;
    }
    pS->mTime = PortFrameLoop::WorldSeconds();
    pS->mHard |= hard;
    if (!hard)
    {
        return;
    }

    const f64 now = PortFrameLoop::WorldSeconds();
    Bloody* pB = NULL;
    Bloody* pOldest = &sCars[0];
    for (s32 i = 0; i < kMaxCars; i++)
    {
        if (Same(sCars[i], pCar))
        {
            pB = &sCars[i];
            break;
        }
        if (!sCars[i].mpCar || (pOldest->mpCar && sCars[i].mLastHit < pOldest->mLastHit))
        {
            pOldest = &sCars[i];
        }
    }
    if (pB && pB->mLastPed == pPed->mId && now - pB->mLastHit < kSamePed)
    {
        return;
    }
    if (!pB)
    {
        pB = pOldest;
        pB->mpCar = pCar;
        pB->mInstanceId = pCar->mCarSprite->mInstanceId;
        pB->mCarSprite = pCar->mCarSprite->mTypeSpriteIdx;
        pB->mHits = 0;
        pB->mNumDrops = 0;
    }
    pB->mLastPed = pPed->mId;
    pB->mLastHit = now;

    // The ped in the car's sprite, in texels: its offset turned back by the car's angle (SpriteShape's corners).
    const Sprite* pSprite = pCar->mCarSprite;
    const sprite_index* pCarIndex = SpriteIndex(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx);
    const Fix16 dx = pChar->mSpritePtr->mXy.x - pSprite->mXy.x;
    const Fix16 dy = pChar->mSpritePtr->mXy.y - pSprite->mXy.y;
    const Fix16 sin = Ang16::sine(pSprite->mRotation);
    const Fix16 cos = Ang16::cosine(pSprite->mRotation);
    const s32 hitX = (dx * cos - dy * sin).mValue / 256 + pCarIndex->mWidth / 2; // 64 texels a block
    const s32 hitY = (dx * sin + dy * cos).mValue / 256 + pCarIndex->mHeight / 2;

    // The hit edge on top: the nearest of the four, the drops thrown in from it.
    const s32 ex = hitX - pCarIndex->mWidth / 2, ey = hitY - pCarIndex->mHeight / 2;
    const bool side = (ex < 0 ? -ex : ex) * pCarIndex->mHeight > (ey < 0 ? -ey : ey) * pCarIndex->mWidth;
    const u32 h = Hash(static_cast<u16>(pSprite->mInstanceId), pPed->mId + pB->mHits++);
    Splat splat;
    splat.mShape = static_cast<u8>(h % (sizeof(kShapes) / sizeof(kShapes[0])));
    splat.mTurn = static_cast<u8>((side ? (ex < 0 ? 1 : 3) : (ey < 0 ? 0 : 2)) | (h & 4));
    if (!Place(pCarIndex, hitX, hitY, &splat))
    {
        return;
    }
    // The paint's light under each drop, then the reds around kBaseRed by how much lighter or darker than its average.
    const u8* pPal = gGtx_0x106C->GetPalData(gGtx_0x106C->get_phys_pal(pSprite->GetTruePalette()));
    s32 light[kShapeH][kShapeW];
    s32 sum = 0, n = 0;
    for (s32 y = 0; y < kShapeH; y++)
    {
        for (s32 x = 0; x < kShapeW; x++)
        {
            // BGRA, a page's 64 palettes side by side
            const u8* bgra = pPal + 256 * pCarIndex->mpData[(splat.mY + y) * 256 + splat.mX + x];
            light[y][x] = (bgra[2] * 3 + bgra[1] * 6 + bgra[0]) / 10;
            if (Pixel(splat, x, y))
            {
                sum += light[y][x];
                n++;
            }
        }
    }
    // Its drops not on the car yet, all of them or none: a splatter is never cut short.
    Drop added[kShapeW * kShapeH];
    s32 numAdded = 0;
    for (s32 y = 0; y < kShapeH; y++)
    {
        for (s32 x = 0; x < kShapeW; x++)
        {
            const u8 cx = static_cast<u8>(splat.mX + x), cy = static_cast<u8>(splat.mY + y);
            s32 i = 0;
            while (i < pB->mNumDrops && (pB->mDrops[i].mX != cx || pB->mDrops[i].mY != cy))
            {
                i++;
            }
            if (Pixel(splat, x, y) && i == pB->mNumDrops)
            {
                const s32 d = light[y][x] - sum / n;
                const s32 red = kBaseRed + (d < 0 ? -((-d + kLightStep / 2) / kLightStep) : (d + kLightStep / 2) / kLightStep);
                const Drop drop = {cx, cy, static_cast<u8>(red < 0 ? 0 : (red >= kNumReds ? kNumReds - 1 : red))};
                added[numAdded++] = drop;
            }
        }
    }
    if (pB->mNumDrops + numAdded <= kMaxDrops)
    {
        for (s32 i = 0; i < numAdded; i++)
        {
            pB->mDrops[pB->mNumDrops++] = added[i];
        }
    }
}

void Clean(Car* pCar)
{
    for (s32 i = 0; i < kMaxCars; i++)
    {
        if (sCars[i].mpCar == pCar)
        {
            sCars[i].mpCar = NULL;
        }
    }
}

void Pool(const Ped* pPed, Fix16 x, Fix16 y)
{
    if (gPortNoDraw)
    {
        return;
    }
    const Struck* pS = pPed ? FindStruck(pPed) : NULL;
    if (pS && !pS->mHard)
    {
        return;
    }
    // A network client's resimulated tick brings it again.
    for (s32 i = 0; i < kMaxPools; i++)
    {
        if (fabsf(sPools[i].mX - x.ToFloat()) < 0.05f && fabsf(sPools[i].mY - y.ToFloat()) < 0.05f &&
            PortFrameLoop::WorldSeconds() - sPools[i].mBorn < kPoolSeconds)
        {
            return;
        }
    }
    BloodPool& p = sPools[sNextPool];
    sNextPool = (sNextPool + 1) % kMaxPools;
    p.mX = x.ToFloat();
    p.mY = y.ToFloat();
    p.mBorn = PortFrameLoop::WorldSeconds();
}

void DrawGround(s32 layer)
{
    if (!PortSettings::CarBlood() || !bDo_blood || !gObjectDefinitions || !gViewCamera)
    {
        return;
    }
    const f64 now = PortFrameLoop::WorldSeconds();
    const Camera* pCam = gViewCamera;
    const s16 pool = static_cast<s16>(gObjectDefinitions->mDef112BaseSpriteIdx + kPoolSprite);
    STexture* pPool = gTextureCache_15D8->GetSpriteTexture(sprite_types_enum::code_obj2_8, pool, palette_types_enum::sprites_2, 0);
    for (s32 n = 0; n < kMaxMarks; n++)
    {
        const Mark& m = sMarks[n];
        const f64 age = now - m.mBorn;
        const s32 dry = age < kMarkSeconds ? 0 : static_cast<s32>((age - kMarkSeconds) / kDrySeconds) + 1;
        const s32 frame = m.mFrame + dry;
        // Drawn with the sprites of its height (a sprite at z is in the pass of z's whole part).
        if (m.mBorn <= 0.0 || frame > 3 || age < 0.0 || (static_cast<s32>(m.mZ) < 7 ? static_cast<s32>(m.mZ) : 7) != layer)
        {
            continue;
        }
        const ObjectDefinition* pDef = gObjectDefinitions->GetObjectDefinition(kRedSkid);
        const sprite_index* pIndex = SpriteIndex(pDef->mSpriteType, static_cast<s16>(pDef->mBaseSpriteIdx + frame));
        const f32 ax = cosf(m.mAngle), ay = sinf(m.mAngle);
        const f32 z = (static_cast<s32>(m.mZ * 64.0f + 0.5f)) / 64.0f;
        const f32 rhw = 1.0f / (pCam->mCurPos.mZ.ToFloat() + (8.0f - z));
        // The skid's shape, as the game lays it: its length (sprite y) along the track, centred on the mark, 64 texels a
        // block; each column's runs of texels in a row of the pool's own, a texel for a texel.
        for (s32 x = 0; x < pIndex->mWidth && x < kPoolRowsN; x++)
        {
            for (s32 y0 = 0; y0 < pIndex->mHeight;)
            {
                s32 y1 = y0;
                while (y1 < pIndex->mHeight && pIndex->mpData[y1 * 256 + x])
                {
                    y1++;
                }
                if (y1 == y0)
                {
                    y0++;
                    continue;
                }
                const f32 kx[4] = {x / 64.0f, (x + 1) / 64.0f, (x + 1) / 64.0f, x / 64.0f};
                const f32 ky[4] = {y0 / 64.0f, y0 / 64.0f, y1 / 64.0f, y1 / 64.0f};
                const f32 u[4] = {y0 + 0.02f, y0 + 0.02f, y1 - 0.02f, y1 - 0.02f};
                Vert verts[8];
                for (s32 i = 0; i < 4; i++)
                {
                    const f32 lx = kx[i] - pIndex->mWidth / 128.0f, ly = ky[i] - pIndex->mHeight / 128.0f;
                    const f32 wx = m.mX + ly * ax - lx * ay, wy = m.mY + ly * ay + lx * ax;
                    Vert& out = verts[i];
                    out.x = pCam->mScreenScale.x.ToFloat() * (wx - pCam->mCurPos.mX.ToFloat()) * rhw + pCam->mScreenPxCenterX;
                    out.y = pCam->mScreenScale.x.ToFloat() * (wy - pCam->mCurPos.mY.ToFloat()) * rhw + pCam->mScreenPxCenterY;
                    out.z = rhw;
                    out.w = rhw;
                    out.diff = 0xFFFFFFFFu;
                    out.spec = 0;
                    out.u = u[i];
                    out.v = kPoolRows[x] + 0.5f;
                    verts[i + 4] = out;
                    verts[i + 4].x = wx;
                    verts[i + 4].y = wy;
                    verts[i + 4].z = z;
                }
                pgbh_DrawQuad(gLightingDrawFlag | 0x80u, pPool, verts, 255);
                y0 = y1;
            }
        }
    }
}

void Draw(Sprite* pCarSprite)
{
    Car* pCar = pCarSprite->AsCar();
    if (!PortSettings::CarBlood() || !bDo_blood || !pCar || pCarSprite->mZoom != 0 || !gObjectDefinitions)
    {
        return;
    }
    if (gCarInfo_808 && !pCar->IsTrainModel())
    {
        LayTracks(pCar, pCarSprite);
    }
    const Bloody* pB = NULL;
    for (s32 i = 0; i < kMaxCars && !pB; i++)
    {
        if (Same(sCars[i], pCar))
        {
            pB = &sCars[i];
        }
    }
    if (!pB)
    {
        return;
    }

    // Each red's texel in its sprite: a quad's UVs all on one texel's centre take its colour alone.
    STexture* pTextures[kNumReds];
    f32 cu[kNumReds], cv[kNumReds];
    for (s32 k = 0; k < kNumReds; k++)
    {
        const s16 sprite =
            kReds[k].mSprite < 0 ? static_cast<s16>(gObjectDefinitions->mDef112BaseSpriteIdx + kPoolSprite) : kReds[k].mSprite;
        const sprite_index* pIndex = SpriteIndex(sprite_types_enum::code_obj2_8, sprite);
        pTextures[k] = gTextureCache_15D8->GetSpriteTexture(sprite_types_enum::code_obj2_8, sprite, palette_types_enum::sprites_2, 0);
        cu[k] = -1.0f;
        for (s32 i = 0; i < pIndex->mWidth * pIndex->mHeight && cu[k] < 0.0f; i++)
        {
            if (pIndex->mpData[(i / pIndex->mWidth) * 256 + i % pIndex->mWidth] == kReds[k].mColour)
            {
                cu[k] = i % pIndex->mWidth + 0.5f;
                cv[k] = i / pIndex->mWidth + 0.5f;
            }
        }
    }
    const u32 flags = (pCarSprite->ComputeDrawFlags() & ~0x2380u) | 0x2180u; // blend mode 1, translucent

    // The car's quad is flat: a texel of its sprite is at the same place on the screen and in the world, linear in
    // (u, v) from its corners (SetTileVertUVs). Each drop covers one of the car's texels.
    const Vert* pV = gSpriteVerts;
    const f32 du = 1.0f / (pV[1].u - pV[0].u);
    const f32 dv = 1.0f / (pV[3].v - pV[0].v);
    for (s32 n = 0; n < pB->mNumDrops; n++)
    {
        const Drop& d = pB->mDrops[n];
        const s32 k = d.mRed;
        if (cu[k] < 0.0f)
        {
            continue;
        }
        Vert verts[8];
        for (s32 i = 0; i < 4; i++)
        {
            const f32 tu = (d.mX + (i == 1 || i == 2) - pV[0].u) * du;
            const f32 tv = (d.mY + (i >= 2) - pV[0].v) * dv;
            for (s32 j = 0; j < 8; j += 4)
            {
                Vert& out = verts[j + i];
                out = pV[j + i];
                out.x = pV[j].x + tu * (pV[j + 1].x - pV[j].x) + tv * (pV[j + 3].x - pV[j].x);
                out.y = pV[j].y + tu * (pV[j + 1].y - pV[j].y) + tv * (pV[j + 3].y - pV[j].y);
                out.z = pV[j].z + tu * (pV[j + 1].z - pV[j].z) + tv * (pV[j + 3].z - pV[j].z);
            }
            verts[i].u = cu[k];
            verts[i].v = cv[k];
            verts[i].diff = kAlpha << 24 | 0xFFFFFFu;
        }
        pgbh_DrawQuad(flags, pTextures[k], verts, 255);
    }
}
} // namespace PortCarBlood

