// What the minimap (minimap.cpp), the pause menu's MAP (city_map.cpp) and the data both show (minimap_data.cpp) share:
// the level's map picture and pins, the art, and the drawing helpers.
#pragma once

#if defined(GTA2_PORT_SDL)
#include "types.hpp"
#include "fix16.hpp"
#include <vector>

class Gang;
class Sprite;
class Hud_ArrowTargets;

void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours, s32 count);
void port_ClipMinimap(const f32* pRect);
void port_AddMinimap(bool add);

namespace PortMinimap
{
// Pictures, each with a texture of its own per scale in port_DrawMinimap (DrawPicture).
enum Slot
{
    kMapSlot,    // the map, built for each level
    kStyledSlot, // the MAP's picture: the map, gang territories tinted
    // The minimap's skins (minimap.cpp kSkins): frames round the map, their glass over it, the scanner's lit lamps.
    kScannerFrameSlot,
    kScannerGlassSlot,
    kScannerLampGangSlot,
    kScannerLampHostileSlot,
    kRadarFrameSlot,
    kArrowSlot,
    kGreyBlipSlot, // the job target's blip without its red, tinted
    kSaveSlot,
    kGarageSlot,
    kStationSlot,
    kCraneSlot,
    kPhoneGreenSlot, // the job phones by their colour, and the gangs' information phones
    kPhoneYellowSlot,
    kPhoneRedSlot,
    kPhoneInfoSlot,
    kWaypointSlot,      // the waypoint's badge on both maps
    kZoomInSlot,        // the MAP's buttons
    kZoomOutSlot,
    kButtonSlot, // blank, the player's arrow drawn on it
    // The minimap's drawn map, the scanner's old monitor glass and the icons' lamps (minimap_look.cpp), drawn in code.
    kScreenSlot, // the drawn map
    kGlassSlot,
    kHaloSlot,      // a soft round glow, white, to tint
    kBeadSlot,      // a lamp's cap, grey to tint
    kBeadShineSlot, // its highlight
    kBeadRimSlot,   // its bronze ring, as the respect meters' rims
    kNumSlots,
};

struct Picture
{
    std::vector<u32> mPixels; // bytes r, g, b, a
    s32 mWidth;
    s32 mHeight;
    u32 mVersion; // raised when the pixels change, for the texture to follow
};
// By slot and scale: 0 for the 1x pictures, 1 for 2x; the map and its styled copy at 0 only.
extern Picture sPictures[kNumSlots][2];
// The pictures from their PNGs (once): false if one does not decode.
bool Load();

// The map: 256x256 blocks at 4 texels each, a texel the average colour of 16x16 texels of the block's lid.
const s32 kMapBlocks = 256;
const s32 kTexelsPerBlock = 4;
const s32 kMapTexels = kMapBlocks * kTexelsPerBlock;
// Water, or no lid at all (the sea round the city), per block.
extern bool sWater[kMapBlocks][kMapBlocks];
// The level of each column's top lid as the map shows it (1 and 2 the ground, 3 up roofs).
extern s8 sHeights[kMapBlocks][kMapBlocks];

struct Pin
{
    f32 mX, mY;
    Slot mSlot;
};
extern std::vector<Pin> sPins;
// Shown once the player has explored its place (PortExplored), on both maps; the church always.
bool Found(const Pin& pin);

// A gang's territory: a gang zone (Gang_14) of its name.
struct Turf
{
    Gang* mGang;
    f32 mRect[4]; // left, top, right, bottom in blocks
};
extern std::vector<Turf> sTurfs;
// The gangs of sTurfs, each once, in their order there.
extern std::vector<Gang*> sGangs;

// A district: the navigation zones (Navigation_1) of one name, its label at their area-weighted middle.
struct District
{
    wchar_t mName[48];
    f32 mX, mY;
    f32 mArea; // blocks
};
extern std::vector<District> sDistricts;

// The waypoint set on the MAP, cleared as the player reaches it and with the level.
extern bool sWaypoint;
extern f32 sWaypointX, sWaypointY;
// A waypoint at (x, y), or none if one was within radius blocks of it.
void ToggleWaypoint(f32 x, f32 y, f32 radius);

// The local player's sprite (its car's in one), NULL without one.
const Sprite* PlayerSprite();
// The player's sprite once the level's map is built (Reset); NULL before, or without a player.
const Sprite* ReadySprite();
// Each logic step: clears the waypoint the player has reached, and looks for the pins again now and then.
void Step();
// The MAP's picture, from the map and the territories.
void BuildStyled();
// A gang's colour from the player's style (its respect meter's pip); false if it has none.
bool GangColour(s32 arrowColour, f32* pRgb);
// Where the level is played, in blocks (left, top, right, bottom): its largest stretch of land. The MAP opens on it
// and keeps its middle there.
void LandBounds(f32* pRect);

u32 Rgba(f32 r, f32 g, f32 b, f32 a);
inline f32 ToF(Fix16 v)
{
    return v.ToFloat();
}

// Where a map is on screen and what it shows.
struct View
{
    f32 mUi;                // the HUD's scale
    s32 mScale;             // 0 for the 1x pictures, 1 for 2x
    f32 mHole[4];           // the map: left, top, right, bottom
    f32 mCentreX, mCentreY; // its middle on screen
    f32 mPlayerX, mPlayerY; // there in the world (blocks)
    f32 mPixelsPerBlock;
    f32 mAlpha;
    bool mRound = false; // the map a disc in mHole, its edge round
    f32 mLens = 0.0f;    // how much the middle is magnified, as under a glass dome (0 flat)
    f32 mBleed = 0.0f;   // how far past the hole the map is drawn, under the frame (screen pixels)
};
// For icons alone (the MAP's key and buttons): at the HUD scale ui, opaque.
View IconView(f32 ui);

void DrawRect(f32 left, f32 top, f32 right, f32 bottom, u32 rgba);
// Triangles of a picture at a scale: x, y, u, v and a colour per vertex.
void DrawPicture(Slot slot, s32 scale, const f32* pXyuv, const u32* pColours, s32 count);
// A picture centred at (x, y), at its size on the HUD times size.
void DrawIcon(const View& v, Slot slot, f32 x, f32 y, u32 rgba, f32 size = 1.0f);
// A picture turned by angle (radians, as Fix16_Point::RotateByAngle turns), centred at (x, y), k screen pixels a texel.
void DrawTurned(Slot slot, s32 scale, f32 x, f32 y, f32 k, f32 angle, u32 rgba);
void DrawTriangle(f32 x, f32 y, f32 size, bool up, u32 rgba);
// A world position on screen, held inside the map less inset: false when it is further than maxOut times the map's
// half size. pOut: how many half sizes away it is (1 at the edge).
bool ToScreen(const View& v, f32 wx, f32 wy, f32 inset, f32 maxOut, f32* pX, f32* pY, f32* pOut);
// Full inside the map, fading to half from 1 to 5 times its size.
f32 EdgeAlpha(f32 out);
void DrawMap(const View& v, bool styled);
// A point dx, dy from the map's middle (screen pixels, flat) where the view's lens shows it.
void Lens(const View& v, f32* pDx, f32* pDy);

// The minimap's map (minimap_look.cpp): drawn from the map (with the level), the lens (0 flat), the map drawn,
// with the scanner skin the pulse and rolling band now and then, then over the icons its scanlines, flicker and glass.
void ReadyScreen();
// The old monitor's glass shaped by that frame's opening (its hole inset HUD pixels in), built once for it.
void ReadyGlass(Slot frame, f32 inset);
f32 ScreenLens();
void DrawScreenMap(const View& v);
void DrawScreenOver(const View& v);
// Each step: the pulse, the band and the flicker go on.
void StepScreen();
// A lamp of that colour (r, g, b), size HUD pixels across, as the HUD's lamps; a glow added round a point, premultiplied.
void DrawBead(const View& v, f32 x, f32 y, f32 size, const f32* pRgb, f32 alpha);
void DrawGlow(const View& v, f32 x, f32 y, f32 size, f32 r, f32 g, f32 b);

// The peds attacking the player, the gangs that hate them, and the law (minimap_threats.cpp).
void DrawThreats(const View& v);
// A gang's icon from the respect meters, size HUD pixels wide.
void DrawGangIcon(const View& v, s32 arrowColour, f32 x, f32 y, f32 size);
// A phone's badge: the arrow's colour 1 yellow, 2 red, 3 green, else a gang's information phone.
void DrawPhone(const View& v, s32 arrowColour, f32 x, f32 y, f32 alpha);
// A marker's place on screen: its middle and about its half size.
struct Spot
{
    f32 mX, mY, mRadius;
};
// The pins, the HUD arrows' targets and the waypoint. The minimap (city false) holds them at its edge, pins from a
// little past it; the MAP (city true) shows those on it, with its own pins. With pSpots, where they go, undrawn.
void DrawMarkers(const View& v, f32 playerZ, bool city, std::vector<Spot>* pSpots = NULL);
// A phone's badge shows off a job, and on the MAP (city) once its place is explored, as the pins.
bool PhoneShown(f32 x, f32 y, bool city);
// A job phone the player has too little respect with its gang for yet (Hud_Arrow::CheckVisibility).
bool PhoneAvailable(const Hud_ArrowTargets& t);
const f32 kLockedAlpha = 0.4f;
u32 TargetColour(f32 alpha);
const f32 kTargetSize = 1.3f;
void DrawPlayer(const View& v, const Sprite* pSprite, f32 x, f32 y);
// The MAP's view and key, with the level (Reset).
void ResetCityMap();
} // namespace PortMinimap
#endif
