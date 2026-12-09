// What the minimap and the MAP show, read from the level: the map's picture from its blocks and lid tiles, the pins,
// the gangs' territories and colours, the districts' names, and the waypoint.
#include "minimap.hpp"
#include "minimap_internal.hpp"
#if defined(GTA2_PORT_SDL)
#include "Cranes.hpp"
#include "Game.hpp"
#include "Gang.hpp"
#include "Hud.hpp"
#include "ObjectPool.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "ScriptManager.hpp"
#include "ScriptThread.hpp"
#include "TextTable.hpp"
#include "block_face.hpp"
#include "enums.hpp"
#include "explored.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"
#include "png.hpp"
#include "sprite.hpp"
#include "winmain.hpp"
#include <math.h>
#include <string.h>
#include <algorithm>
#include <array>
#endif

namespace PortMinimap
{
#if defined(GTA2_PORT_SDL)
namespace
{
// The markers, pins and frames: original art from port/docs/minimap/assets (tools/make_all.py, tools/fullmap.py,
// tools/make_frames.py, tools/make_buttons.py), at 1x and 2x.
const unsigned char kScannerFrame1x[] = {
#embed "../resources/minimap/scanner_frame_1x.png"
};
const unsigned char kScannerFrame2x[] = {
#embed "../resources/minimap/scanner_frame_2x.png"
};
const unsigned char kScannerGlass1x[] = {
#embed "../resources/minimap/scanner_glass_1x.png"
};
const unsigned char kScannerGlass2x[] = {
#embed "../resources/minimap/scanner_glass_2x.png"
};
const unsigned char kScannerLampGang1x[] = {
#embed "../resources/minimap/scanner_lamp_gang_1x.png"
};
const unsigned char kScannerLampGang2x[] = {
#embed "../resources/minimap/scanner_lamp_gang_2x.png"
};
const unsigned char kScannerLampHostile1x[] = {
#embed "../resources/minimap/scanner_lamp_hostile_1x.png"
};
const unsigned char kScannerLampHostile2x[] = {
#embed "../resources/minimap/scanner_lamp_hostile_2x.png"
};
const unsigned char kRadarFrame1x[] = {
#embed "../resources/minimap/radar_frame_1x.png"
};
const unsigned char kRadarFrame2x[] = {
#embed "../resources/minimap/radar_frame_2x.png"
};
const unsigned char kArrow1x[] = {
#embed "../resources/minimap/player_arrow_1x.png"
};
const unsigned char kArrow2x[] = {
#embed "../resources/minimap/player_arrow_2x.png"
};
const unsigned char kBlip1x[] = {
#embed "../resources/minimap/blip_1x.png"
};
const unsigned char kBlip2x[] = {
#embed "../resources/minimap/blip_2x.png"
};
const unsigned char kSave1x[] = {
#embed "../resources/minimap/save_1x.png"
};
const unsigned char kSave2x[] = {
#embed "../resources/minimap/save_2x.png"
};
const unsigned char kGarage1x[] = {
#embed "../resources/minimap/garage_1x.png"
};
const unsigned char kGarage2x[] = {
#embed "../resources/minimap/garage_2x.png"
};
const unsigned char kStation1x[] = {
#embed "../resources/minimap/station_1x.png"
};
const unsigned char kStation2x[] = {
#embed "../resources/minimap/station_2x.png"
};
const unsigned char kCrane1x[] = {
#embed "../resources/minimap/crane_1x.png"
};
const unsigned char kCrane2x[] = {
#embed "../resources/minimap/crane_2x.png"
};
const unsigned char kPhoneGreen1x[] = {
#embed "../resources/minimap/phone_green_1x.png"
};
const unsigned char kPhoneGreen2x[] = {
#embed "../resources/minimap/phone_green_2x.png"
};
const unsigned char kPhoneYellow1x[] = {
#embed "../resources/minimap/phone_yellow_1x.png"
};
const unsigned char kPhoneYellow2x[] = {
#embed "../resources/minimap/phone_yellow_2x.png"
};
const unsigned char kPhoneRed1x[] = {
#embed "../resources/minimap/phone_red_1x.png"
};
const unsigned char kPhoneRed2x[] = {
#embed "../resources/minimap/phone_red_2x.png"
};
const unsigned char kPhoneInfo1x[] = {
#embed "../resources/minimap/phone_info_1x.png"
};
const unsigned char kPhoneInfo2x[] = {
#embed "../resources/minimap/phone_info_2x.png"
};
const unsigned char kWaypoint1x[] = {
#embed "../resources/minimap/waypoint_1x.png"
};
const unsigned char kWaypoint2x[] = {
#embed "../resources/minimap/waypoint_2x.png"
};
const unsigned char kZoomIn1x[] = {
#embed "../resources/minimap/button_plus_1x.png"
};
const unsigned char kZoomIn2x[] = {
#embed "../resources/minimap/button_plus_2x.png"
};
const unsigned char kZoomOut1x[] = {
#embed "../resources/minimap/button_minus_1x.png"
};
const unsigned char kZoomOut2x[] = {
#embed "../resources/minimap/button_minus_2x.png"
};
const unsigned char kButton1x[] = {
#embed "../resources/minimap/button_blank_1x.png"
};
const unsigned char kButton2x[] = {
#embed "../resources/minimap/button_blank_2x.png"
};

struct Art
{
    template <size_t N1, size_t N2>
    Art(Slot slot, const unsigned char (&png1x)[N1], const unsigned char (&png2x)[N2]) : mSlot(slot), mPng{png1x, png2x}, mSize{N1, N2}
    {
    }
    Slot mSlot;
    const unsigned char* mPng[2];
    size_t mSize[2];
};
const Art kArt[] = {
    {kScannerFrameSlot, kScannerFrame1x, kScannerFrame2x},
    {kScannerGlassSlot, kScannerGlass1x, kScannerGlass2x},
    {kScannerLampGangSlot, kScannerLampGang1x, kScannerLampGang2x},
    {kScannerLampHostileSlot, kScannerLampHostile1x, kScannerLampHostile2x},
    {kRadarFrameSlot, kRadarFrame1x, kRadarFrame2x},
    {kArrowSlot, kArrow1x, kArrow2x},
    {kGreyBlipSlot, kBlip1x, kBlip2x},
    {kSaveSlot, kSave1x, kSave2x},
    {kGarageSlot, kGarage1x, kGarage2x},
    {kStationSlot, kStation1x, kStation2x},
    {kCraneSlot, kCrane1x, kCrane2x},
    {kPhoneGreenSlot, kPhoneGreen1x, kPhoneGreen2x},
    {kPhoneYellowSlot, kPhoneYellow1x, kPhoneYellow2x},
    {kPhoneRedSlot, kPhoneRed1x, kPhoneRed2x},
    {kPhoneInfoSlot, kPhoneInfo1x, kPhoneInfo2x},
    {kWaypointSlot, kWaypoint1x, kWaypoint2x},
    {kZoomInSlot, kZoomIn1x, kZoomIn2x},
    {kZoomOutSlot, kZoomOut1x, kZoomOut2x},
    {kButtonSlot, kButton1x, kButton2x},
};
bool sLoaded;
bool sLoadedOk;

const s32 kLevels = 8;
// Tiles a style has (gtx_0x106C::InitTileMapping): a lid's tile above them is no picture. 1023 marks a diagonal block's
// three-sided lid (MapRenderer::DrawTriangularDiagonal); read as a tile, it would be past the style's tiles.
const s32 kStyleTiles = 992;

// The level's map, art and districts ready (Reset).
bool sBuilt;

// Logic steps until the pins are looked for again: the cranes and the gangs' respect come with the level's script,
// after the map loads.
s32 sPinCountdown;
const s32 kPinRefreshSteps = 60;

const f32 kWaypointReached = 3.0f;

// Per lid tile, -1 until worked out: the share of its texels that are see-through (colour 0), and its colour in 4x4
// cells (RGB, 0 to 1). Tiles live four to a 256 texel wide row (gtx_0x106C::get_tile), their palette is the tile's
// (palette_types_enum::tiles_1), a physical palette's colours 64 palettes apart (gtx_0x106C::GetPalData), BGRA.
f32 sTileClear[kStyleTiles];
f32 sTileCells[kStyleTiles][kTexelsPerBlock][kTexelsPerBlock][3];

void ReadTile(s32 tile)
{
    if (sTileClear[tile] >= 0.0f)
    {
        return;
    }
    const u8* pTexels = gGtx_0x106C->get_tile(static_cast<u16>(tile));
    const s16 palette = gGtx_0x106C->GetTruePalette(palette_types_enum::tiles_1, static_cast<s16>(tile));
    const u8* pPalette = gGtx_0x106C->GetPalData(gGtx_0x106C->get_phys_pal(palette));
    const s32 cell = 64 / kTexelsPerBlock;
    s32 clear = 0;
    for (s32 cy = 0; cy < kTexelsPerBlock; cy++)
    {
        for (s32 cx = 0; cx < kTexelsPerBlock; cx++)
        {
            f32 sum[3] = {0, 0, 0};
            s32 n = 0;
            for (s32 y = cy * cell; y < (cy + 1) * cell; y++)
            {
                for (s32 x = cx * cell; x < (cx + 1) * cell; x++)
                {
                    const u8 index = pTexels[y * 256 + x];
                    if (!index)
                    {
                        clear++;
                        continue;
                    }
                    const u8* pColour = pPalette + index * 256;
                    sum[0] += pColour[2];
                    sum[1] += pColour[1];
                    sum[2] += pColour[0];
                    n++;
                }
            }
            for (s32 k = 0; k < 3; k++)
            {
                sTileCells[tile][cy][cx][k] = n ? sum[k] / (n * 255.0f) : 0.0f;
            }
        }
    }
    sTileClear[tile] = clear / 4096.0f;
}

// The top lid of a column: its level (1 and 2 the ground, 3 up roofs) and face word. A mostly see-through lid above
// the ground lets the one below show, as for tree tops and wires (render_map.py), and so does a lid without a tile.
bool TopLid(s32 x, s32 y, s32* pHeight, u16* pLid)
{
    for (s32 z = kLevels - 1; z >= 0; z--)
    {
        const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(z));
        const s32 tile = pBlock ? pBlock->mLid & block_face::tile_idx_mask : 0;
        if (!tile || tile >= kStyleTiles)
        {
            continue;
        }
        ReadTile(tile);
        if (z > 0 && sTileClear[tile] > 0.6f)
        {
            continue;
        }
        *pHeight = z;
        *pLid = pBlock->mLid;
        return true;
    }
    return false;
}

// Where the level is played: the bounds of its largest stretch of land, without the bits of land out at sea.
f32 sLand[4];

void FindLand()
{
    static s32 sRegion[kMapBlocks][kMapBlocks]; // 0 water or not yet reached, else the region's number
    memset(sRegion, 0, sizeof(sRegion));
    std::vector<s32> stack;
    s32 regions = 0, best = 0;
    sLand[0] = sLand[1] = 0;
    sLand[2] = sLand[3] = static_cast<f32>(kMapBlocks);
    for (s32 start = 0; start < kMapBlocks * kMapBlocks; start++)
    {
        if (sWater[start / kMapBlocks][start % kMapBlocks] || sRegion[start / kMapBlocks][start % kMapBlocks])
        {
            continue;
        }
        s32 size = 0, l = kMapBlocks, t = kMapBlocks, r = 0, b = 0;
        sRegion[start / kMapBlocks][start % kMapBlocks] = ++regions;
        stack.assign(1, start);
        while (!stack.empty())
        {
            const s32 x = stack.back() % kMapBlocks, y = stack.back() / kMapBlocks;
            stack.pop_back();
            size++;
            l = x < l ? x : l;
            t = y < t ? y : t;
            r = x + 1 > r ? x + 1 : r;
            b = y + 1 > b ? y + 1 : b;
            const s32 next[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
            for (const auto& n : next)
            {
                if (n[0] >= 0 && n[1] >= 0 && n[0] < kMapBlocks && n[1] < kMapBlocks && !sWater[n[1]][n[0]] && !sRegion[n[1]][n[0]])
                {
                    sRegion[n[1]][n[0]] = regions;
                    stack.push_back(n[1] * kMapBlocks + n[0]);
                }
            }
        }
        if (size > best)
        {
            best = size;
            sLand[0] = static_cast<f32>(l);
            sLand[1] = static_cast<f32>(t);
            sLand[2] = static_cast<f32>(r);
            sLand[3] = static_cast<f32>(b);
        }
    }
}

// The map from the lids as seen from above (turned and flipped as the face word says), roofs lighter as they rise and
// a shadow to the bottom right of what stands higher (render_map.py's shading).
void BuildMap()
{
    s8 (&sHeight)[kMapBlocks][kMapBlocks] = sHeights;
    static u16 sLid[kMapBlocks][kMapBlocks];
    for (f32& clear : sTileClear)
    {
        clear = -1.0f; // the level's style may differ from the last one's
    }
    for (s32 y = 0; y < kMapBlocks; y++)
    {
        for (s32 x = 0; x < kMapBlocks; x++)
        {
            s32 height = 0;
            u16 lid = 0;
            sHeight[y][x] = TopLid(x, y, &height, &lid) ? static_cast<s8>(height) : -1;
            sLid[y][x] = lid;
            sWater[y][x] = sHeight[y][x] < 0 || gGtx_0x106C->IsWaterTile(lid & block_face::tile_idx_mask);
        }
    }
    // Blocks with no lid at all (a bonus level's unused part of the grid) show as the level's most common water lid.
    std::vector<s32> waterLids(kStyleTiles, 0);
    u16 sea = 0;
    for (s32 y = 0; y < kMapBlocks; y++)
    {
        for (s32 x = 0; x < kMapBlocks; x++)
        {
            const s32 tile = sLid[y][x] & block_face::tile_idx_mask;
            if (sHeight[y][x] >= 0 && sWater[y][x] && ++waterLids[tile] > waterLids[sea & block_face::tile_idx_mask])
            {
                sea = sLid[y][x];
            }
        }
    }
    for (s32 y = 0; y < kMapBlocks && sea; y++)
    {
        for (s32 x = 0; x < kMapBlocks; x++)
        {
            if (sHeight[y][x] < 0)
            {
                sHeight[y][x] = 0;
                sLid[y][x] = sea;
            }
        }
    }
    FindLand();
    const auto heightAt = [](s32 x, s32 y) {
        x = x < 0 ? 0 : (x >= kMapBlocks ? kMapBlocks - 1 : x);
        y = y < 0 ? 0 : (y >= kMapBlocks ? kMapBlocks - 1 : y);
        return static_cast<f32>(sHeight[y][x] < 0 ? 0 : sHeight[y][x]);
    };
    Picture& map = sPictures[kMapSlot][0];
    map.mWidth = map.mHeight = kMapTexels;
    map.mPixels.assign(static_cast<size_t>(kMapTexels) * kMapTexels, Rgba(0.04f, 0.06f, 0.08f, 1.0f));
    for (s32 y = 0; y < kMapBlocks; y++)
    {
        for (s32 x = 0; x < kMapBlocks; x++)
        {
            if (sHeight[y][x] < 0)
            {
                continue;
            }
            const f32 h = heightAt(x, y);
            f32 cast = 0.0f;
            for (s32 k = 1; k <= 2; k++)
            {
                cast = fmaxf(cast, fminf(fmaxf(heightAt(x - k, y - k) - h, 0.0f), 3.0f) / (3.0f * k));
            }
            // Brighter than the lids' own colours, which are dark at this size.
            const f32 shade = 1.25f * (0.85f + 0.045f * fminf(fmaxf(h - 2.0f, 0.0f), 6.0f)) * (1.0f - 0.35f * fminf(cast, 1.0f));
            const u16 lid = sLid[y][x];
            const s32 tile = lid & block_face::tile_idx_mask;
            const bool flip = (lid & block_face::flip) != 0;
            const s32 turns = (lid >> 14) & 3; // quarter turns clockwise
            for (s32 ty = 0; ty < kTexelsPerBlock; ty++)
            {
                for (s32 tx = 0; tx < kTexelsPerBlock; tx++)
                {
                    // The tile's cell shown here: undo the turns, then the flip.
                    s32 cx = tx, cy = ty;
                    for (s32 t = 0; t < turns; t++)
                    {
                        const s32 ox = cx;
                        cx = cy;
                        cy = kTexelsPerBlock - 1 - ox;
                    }
                    if (flip)
                    {
                        cx = kTexelsPerBlock - 1 - cx;
                    }
                    const f32* c = sTileCells[tile][cy][cx];
                    map.mPixels[static_cast<size_t>(y * kTexelsPerBlock + ty) * kMapTexels + x * kTexelsPerBlock + tx] =
                        Rgba(c[0] * shade, c[1] * shade, c[2] * shade, 1.0f);
                }
            }
        }
    }
    map.mVersion++;
}

// The gangs' territories, from the map's gang zones.
void FindTurfs()
{
    sTurfs.clear();
    sGangs.clear();
    if (!gGangPool_CA8 || !gMap_0x370->mpZones)
    {
        return;
    }
    for (u16 i = 0; i < gMap_0x370->mpZones->mNumZones; i++)
    {
        const gmp_map_zone* pZone = gMap_0x370->GetZone(i);
        Gang* pGang = pZone && pZone->mZoneType == Gang_14 ? gGangPool_CA8->FindGangByName(pZone->mName) : NULL;
        // As the respect meters (GangPool::FirstGang): the zones of the police and others are no gang of the player's.
        if (pGang && pGang->mUsed && pGang->HasKillRespectChange() && pGang->mArrowColour)
        {
            sTurfs.push_back(Turf{pGang, {static_cast<f32>(pZone->mX), static_cast<f32>(pZone->mY), static_cast<f32>(pZone->mX + pZone->mW),
                                          static_cast<f32>(pZone->mY + pZone->mH)}});
            if (std::find(sGangs.begin(), sGangs.end(), pGang) == sGangs.end())
            {
                sGangs.push_back(pGang);
            }
        }
    }
}

// The districts: the navigation zones by name, each name once at the area-weighted middle of its zones.
void FindDistricts()
{
    sDistricts.clear();
    if (!gMap_0x370->mpZones || !gText_0x14)
    {
        return;
    }
    for (u16 i = 0; i < gMap_0x370->mpZones->mNumZones; i++)
    {
        gmp_map_zone* pZone = gMap_0x370->GetZone(i);
        wchar_t* pName = pZone && pZone->mZoneType == Navigation_1 && pZone->mW && pZone->mH ? pZone->get_zone_str() : NULL;
        if (!pName)
        {
            continue;
        }
        wchar_t name[48];
        wcsncpy(name, gText_0x14->StrToUpper(pName), 47);
        name[47] = 0;
        const f32 area = static_cast<f32>(pZone->mW) * pZone->mH;
        const f32 x = pZone->mX + pZone->mW / 2.0f, y = pZone->mY + pZone->mH / 2.0f;
        size_t d = 0;
        while (d < sDistricts.size() && wcscmp(sDistricts[d].mName, name))
        {
            d++;
        }
        if (d == sDistricts.size())
        {
            District district = {};
            wcscpy(district.mName, name);
            sDistricts.push_back(district);
        }
        District& district = sDistricts[d];
        // A running weighted mean: the middle so far, moved toward this zone by its share of the area.
        district.mArea += area;
        district.mX += (x - district.mX) * area / district.mArea;
        district.mY += (y - district.mY) * area / district.mArea;
    }
    // The largest first: they keep their labels where names crowd.
    std::sort(sDistricts.begin(), sDistricts.end(), [](const District& a, const District& b) { return a.mArea > b.mArea; });
}

// A pin, unless one of its kind is already within this many blocks: one for a garage's bays, a station's platforms.
void AddPin(f32 x, f32 y, Slot slot, f32 apart)
{
    for (const Pin& pin : sPins)
    {
        if (pin.mSlot == slot && fabsf(pin.mX - x) < apart && fabsf(pin.mY - y) < apart)
        {
            return;
        }
    }
    sPins.push_back(Pin{x, y, slot});
}

// The church: an area where the player on foot starts a thread whose first commands save the game (THREAD_DECLARE5,
// then DO_SAVE_GAME, as tools/fullmap.py reads the .scr). The trigger's position is the area's centre (its touch point).
void FindChurches()
{
    if (!gScriptManager)
    {
        return;
    }
    const u16 kNumBasePointers = GTA2_COUNTOF(gScriptManager->mBasePointers);
    for (u16 i = 0; i < kNumBasePointers; i++)
    {
        const SCR_CMD_HEADER* pCmd = gScriptManager->GetBasePointer(i);
        if (!pCmd || pCmd->mType != SCRCMD_THREAD_DECLARE5)
        {
            continue;
        }
        const SCR_CHAR_AREA_ANY* pArea = reinterpret_cast<const SCR_CHAR_AREA_ANY*>(pCmd);
        s32 next = pArea->mThreadStartCmd;
        bool saves = false;
        for (s32 k = 0; k < 4 && next > 0 && next < kNumBasePointers && !saves; k++)
        {
            const SCR_CMD_HEADER* pThreadCmd = gScriptManager->GetBasePointer(static_cast<u16>(next));
            if (!pThreadCmd)
            {
                break;
            }
            saves = pThreadCmd->mType == SCRCMD_DO_SAVE_GAME;
            next = pThreadCmd->mCmdNext;
        }
        if (saves)
        {
            sPins.push_back(Pin{ToF(pArea->mX), ToF(pArea->mY), kSaveSlot});
        }
    }
}

// The garages: car shop bays (car_shop_130 objects), each respraying or selling a car weapon (Car::HandleShops), in a
// row two blocks apart: one pin for the row. Those the level's script declares (OBJ_DATA, opcodes 15 to 20, as
// tools/fullmap.py reads them), wherever the player is, and those in the object pool, which a job's script may add.
void FindGarages()
{
    const f32 kRow = 12.0f;
    if (gScriptManager)
    {
        const u16 kNumBasePointers = GTA2_COUNTOF(gScriptManager->mBasePointers);
        for (u16 i = 0; i < kNumBasePointers; i++)
        {
            const SCR_CMD_HEADER* pCmd = gScriptManager->GetBasePointer(i);
            if (!pCmd || pCmd->mType < SCRCMD_OBJ_DECSET_2D || pCmd->mType > SCRCMD_OBJ_DECSET_3D_STR)
            {
                continue;
            }
            const SCR_OBJ_DATA* pObj = reinterpret_cast<const SCR_OBJ_DATA*>(pCmd);
            if (pObj->mObjId == objects::car_shop_130)
            {
                AddPin(ToF(pObj->mPos.x), ToF(pObj->mPos.y), kGarageSlot, kRow);
            }
        }
    }
    for (Object* pObj = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : NULL; pObj; pObj = pObj->mpNext)
    {
        if (pObj->mModel == objects::car_shop_130 && pObj->mSprite)
        {
            AddPin(ToF(pObj->mSprite->mXy.x), ToF(pObj->mSprite->mXy.y), kGarageSlot, kRow);
        }
    }
}

// The cranes the level's script set up (CranePool), at their rotors.
void FindCranes()
{
    if (!gCranePool_D9C)
    {
        return;
    }
    for (s32 i = 0; i < gCranePool_D9C->mCount && i < GTA2_COUNTOF_S(gCranePool_D9C->mCranes); i++)
    {
        const Crane& crane = gCranePool_D9C->mCranes[i];
        if (crane.mRotorObj && crane.mRotorObj->mSprite)
        {
            AddPin(ToF(crane.mRotorObj->mSprite->mXy.x), ToF(crane.mRotorObj->mSprite->mXy.y), kCraneSlot, 4.0f);
        }
    }
}

// The train stations: their platforms' zones.
void FindStations()
{
    if (!gMap_0x370->mpZones)
    {
        return;
    }
    for (u16 i = 0; i < gMap_0x370->mpZones->mNumZones; i++)
    {
        const gmp_map_zone* pZone = gMap_0x370->GetZone(i);
        if (pZone && pZone->mZoneType == gmp_zone_type_enum::railway_station_platform)
        {
            AddPin(pZone->mX + pZone->mW / 2.0f, pZone->mY + pZone->mH / 2.0f, kStationSlot, 8.0f);
        }
    }
}

// Each gang's colour, the brighter half of its respect meter pip's texels (user sprite 70 plus its arrow colour, as
// tools/fullmap.py takes it): its bar's colour beside its icon on the HUD, read from the player's style once per level.
const s32 kMaxArrowColours = 16;
const f32 kMinValue = 0.85f;
f32 sGangColours[kMaxArrowColours][3];
bool sGangColourRead[kMaxArrowColours];

void ReadGangColour(s32 arrowColour)
{
    sGangColours[arrowColour][0] = -1;
    if (70 + arrowColour >= gGtx_0x106C->GetSpriteBaseOfType(sprite_types_enum::user_6))
    {
        return;
    }
    const u16 index = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, static_cast<s16>(70 + arrowColour));
    const sprite_index* pSprite = gGtx_0x106C->get_sprite_index(index);
    if (!pSprite || !pSprite->mpData)
    {
        return;
    }
    const s16 palette = gGtx_0x106C->GetTruePalette(palette_types_enum::sprites_2, static_cast<s16>(index));
    const u8* pPalette = gGtx_0x106C->GetPalData(gGtx_0x106C->get_phys_pal(palette));
    struct Texel
    {
        f32 mBrightness;
        f32 mRgb[3];
    };
    std::vector<Texel> texels;
    for (s32 y = 0; y < pSprite->mHeight; y++)
    {
        for (s32 x = 0; x < pSprite->mWidth; x++)
        {
            const u8 c = pSprite->mpData[y * 256 + x];
            if (c)
            {
                const u8* pColour = pPalette + c * 256;
                texels.push_back(Texel{static_cast<f32>(pColour[0] + pColour[1] + pColour[2]),
                                       {pColour[2] / 255.0f, pColour[1] / 255.0f, pColour[0] / 255.0f}});
            }
        }
    }
    if (texels.empty())
    {
        return;
    }
    std::vector<f32> sorted;
    for (const Texel& t : texels)
    {
        sorted.push_back(t.mBrightness);
    }
    std::sort(sorted.begin(), sorted.end());
    const f32 median = sorted[sorted.size() / 2];
    f32 sum[3] = {0, 0, 0};
    s32 count = 0;
    for (const Texel& t : texels)
    {
        if (t.mBrightness >= median)
        {
            for (s32 k = 0; k < 3; k++)
            {
                sum[k] += t.mRgb[k];
            }
            count++;
        }
    }
    // Its hue and saturation at a value of at least kMinValue.
    f32* rgb = sGangColours[arrowColour];
    for (s32 k = 0; k < 3; k++)
    {
        rgb[k] = sum[k] / count;
    }
    const f32 high = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2]));
    if (high > 0.0f)
    {
        const f32 value = fmaxf(high, kMinValue);
        for (s32 k = 0; k < 3; k++)
        {
            rgb[k] *= value / high;
        }
    }
}
} // namespace

Picture sPictures[kNumSlots][2];
bool sWater[kMapBlocks][kMapBlocks];
s8 sHeights[kMapBlocks][kMapBlocks];
std::vector<Pin> sPins;
std::vector<Turf> sTurfs;
std::vector<Gang*> sGangs;
std::vector<District> sDistricts;
bool sWaypoint;
f32 sWaypointX, sWaypointY;

u32 Rgba(f32 r, f32 g, f32 b, f32 a)
{
    const auto byte = [](f32 v) { return static_cast<u32>(fminf(fmaxf(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
    return byte(r) | (byte(g) << 8) | (byte(b) << 16) | (byte(a) << 24);
}

bool Load()
{
    if (sLoaded)
    {
        return sLoadedOk;
    }
    sLoaded = true;
    sLoadedOk = true;
    for (const Art& art : kArt)
    {
        for (s32 s = 0; s < 2; s++)
        {
            Picture& p = sPictures[art.mSlot][s];
            sLoadedOk &= PortPng::Decode(art.mPng[s], art.mSize[s], &p.mPixels, &p.mWidth, &p.mHeight);
        }
    }
    // The blip grey: the red dome's shading, its brightest texel white, to take the targets' colour.
    for (s32 s = 0; s < 2 && sLoadedOk; s++)
    {
        Picture& grey = sPictures[kGreyBlipSlot][s];
        u32 brightest = 1;
        for (u32 c : grey.mPixels)
        {
            brightest = (c & 0xFF) > brightest ? (c & 0xFF) : brightest;
        }
        for (u32& c : grey.mPixels)
        {
            const u32 v = (c & 0xFF) * 255 / brightest;
            c = (c & 0xFF000000u) | v | (v << 8) | (v << 16);
        }
    }
    return sLoadedOk;
}

bool GangColour(s32 arrowColour, f32* pRgb)
{
    if (arrowColour <= 0 || arrowColour >= kMaxArrowColours)
    {
        return false;
    }
    if (!sGangColourRead[arrowColour])
    {
        sGangColourRead[arrowColour] = true;
        ReadGangColour(arrowColour);
    }
    if (sGangColours[arrowColour][0] < 0)
    {
        return false;
    }
    memcpy(pRgb, sGangColours[arrowColour], sizeof(sGangColours[arrowColour]));
    return true;
}

void ToggleWaypoint(f32 x, f32 y, f32 radius)
{
    if (sWaypoint && fabsf(sWaypointX - x) < radius && fabsf(sWaypointY - y) < radius)
    {
        sWaypoint = false;
        return;
    }
    sWaypoint = true;
    sWaypointX = fminf(fmaxf(x, 0.0f), static_cast<f32>(kMapBlocks));
    sWaypointY = fminf(fmaxf(y, 0.0f), static_cast<f32>(kMapBlocks));
}

// The map's own colours, each gang's territory tinted with the gang's colour and edged with it, as San Andreas shows
// the territories of its gang wars.
void BuildStyled()
{
    static s8 sTurf[kMapBlocks][kMapBlocks]; // index in sGangs and colours, -1 none
    std::vector<std::array<f32, 4>> colours; // r, g, b and how pale, by sGangs
    for (const Gang* pGang : sGangs)
    {
        std::array<f32, 4> rgb = {-1, -1, -1, 0};
        if (GangColour(pGang->mArrowColour, rgb.data()))
        {
            // How pale it is, from 0 for a strong colour to 1 for grey: a pale one lightens its territory.
            const f32 high = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])), low = fminf(rgb[0], fminf(rgb[1], rgb[2]));
            rgb[3] = fminf(fmaxf((0.6f - (high - low) / high) / 0.3f, 0.0f), 1.0f);
        }
        colours.push_back(rgb);
    }
    memset(sTurf, -1, sizeof(sTurf));
    for (const Turf& turf : sTurfs)
    {
        const size_t g = std::find(sGangs.begin(), sGangs.end(), turf.mGang) - sGangs.begin();
        for (s32 y = static_cast<s32>(turf.mRect[1]); y < static_cast<s32>(turf.mRect[3]) && y < kMapBlocks; y++)
        {
            for (s32 x = static_cast<s32>(turf.mRect[0]); x < static_cast<s32>(turf.mRect[2]) && x < kMapBlocks; x++)
            {
                sTurf[y][x] = static_cast<s8>(g);
            }
        }
    }
    const auto turfAt = [](s32 x, s32 y) { return x < 0 || y < 0 || x >= kMapBlocks || y >= kMapBlocks ? -1 : sTurf[y][x]; };
    Picture& styled = sPictures[kStyledSlot][0];
    styled.mPixels = sPictures[kMapSlot][0].mPixels;
    styled.mWidth = styled.mHeight = kMapTexels;
    styled.mVersion++;
    for (s32 ty = 0; ty < kMapTexels; ty++)
    {
        for (s32 tx = 0; tx < kMapTexels; tx++)
        {
            const s32 bx = tx / kTexelsPerBlock, by = ty / kTexelsPerBlock;
            const s32 g = sTurf[by][bx];
            if (g < 0 || sWater[by][bx] || colours[static_cast<size_t>(g)][0] < 0)
            {
                continue;
            }
            const f32* tint = colours[static_cast<size_t>(g)].data();
            // The territory's edge: the outer texel of a block next to another territory or none.
            const s32 sx = tx % kTexelsPerBlock, sy = ty % kTexelsPerBlock;
            const bool edge = (sx == 0 && turfAt(bx - 1, by) != g) || (sx == kTexelsPerBlock - 1 && turfAt(bx + 1, by) != g) ||
                (sy == 0 && turfAt(bx, by - 1) != g) || (sy == kTexelsPerBlock - 1 && turfAt(bx, by + 1) != g);
            u32& c = styled.mPixels[static_cast<size_t>(ty) * kMapTexels + tx];
            const f32 rgb[3] = {(c & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, ((c >> 16) & 0xFF) / 255.0f};
            const f32 lum = 0.30f * rgb[0] + 0.59f * rgb[1] + 0.11f * rgb[2];
            const f32 k = edge ? 0.85f : 0.4f;
            f32 out[3];
            for (s32 i = 0; i < 3; i++)
            {
                // The tint keeps the map's light and shade: the gang's colour at the texel's brightness, lighter if pale.
                const f32 tinted = tint[i] * (0.3f + 1.1f * lum + (0.5f - 0.6f * lum) * tint[3]);
                out[i] = rgb[i] + (tinted - rgb[i]) * k;
            }
            c = Rgba(out[0], out[1], out[2], 1.0f);
        }
    }
}

void LandBounds(f32* pRect)
{
    memcpy(pRect, sLand, sizeof(sLand));
}

bool Found(const Pin& pin)
{
    // The church is where the player saves, so it is always shown.
    return pin.mSlot == kSaveSlot || PortExplored::IsExplored(pin.mX, pin.mY);
}

const Sprite* PlayerSprite()
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    Ped* pPed = pPlayer ? pPlayer->mPlayerPed : NULL;
    return pPed ? pPed->GetSprite() : NULL;
}

const Sprite* ReadySprite()
{
    return sBuilt ? PlayerSprite() : NULL;
}

void Step()
{
    const Sprite* pSprite = ReadySprite();
    if (!pSprite)
    {
        return;
    }
    const f32 toWaypointX = ToF(pSprite->mXy.x) - sWaypointX, toWaypointY = ToF(pSprite->mXy.y) - sWaypointY;
    if (sWaypoint && fabsf(toWaypointX) < kWaypointReached && fabsf(toWaypointY) < kWaypointReached)
    {
        sWaypoint = false;
    }
    if (--sPinCountdown <= 0)
    {
        sPinCountdown = kPinRefreshSteps;
        sPins.clear();
        FindTurfs();
        FindStations();
        FindGarages();
        FindCranes();
        FindChurches(); // last, drawn over the others
    }
}
#endif

void Reset()
{
#if defined(GTA2_PORT_SDL)
    // A new level: nothing of the last one's is kept, its gangs' pointers least of all.
    sBuilt = false;
    sPinCountdown = 0;
    sPins.clear();
    sTurfs.clear();
    sGangs.clear();
    sDistricts.clear();
    sWaypoint = false;
    memset(sGangColourRead, 0, sizeof(sGangColourRead));
    ResetCityMap();
    // Built while the level loads, not on the first frame that shows it; the MAP and the minimap are off in a network game.
    if (!IsNetworkGame() && gGtx_0x106C && gMap_0x370 && gMap_0x370->mpDmap && gMap_0x370->mpDmap->mBlock && Load())
    {
        BuildMap();
        ReadyScreen();
        FindDistricts();
        sBuilt = true;
    }
#endif
}
} // namespace PortMinimap
