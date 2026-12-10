#include "car_blood.hpp"
#include "Car.hpp"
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
    // Only a hit the ped doesn't get up from, as Char::HandleCarImpact decides it: run over lying on the ground, or
    // hit at a killing speed (a player's car kills from 0.1, others from 0.2, or 0.3 for a player hit).
    Ped* pPed = pChar->mpPed;
    const s32 killing = pCar->mPedType == ped_type::player_2 ? 0x666 : (pPed->mPedType == ped_type::player_2 ? 0x1333 : 0xCCC);
    if (pPed->mInvulnerability > 0 || (pChar->mPedState2 != ped_state_2::lying_on_floor_22 && impact.GetLength_41E260().mValue < killing))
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

void Draw(Sprite* pCarSprite)
{
    Car* pCar = pCarSprite->AsCar();
    if (!PortSettings::CarBlood() || !bDo_blood || !pCar || pCarSprite->mZoom != 0 || !gObjectDefinitions)
    {
        return;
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
