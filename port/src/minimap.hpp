// MINIMAP: a small map of the streets around the player in the HUD's bottom left corner, in a skin of MINIMAP STYLE
// (port/docs/minimap), built from the level's blocks and lid tiles, so any level has one. On it the church, the garages,
// the cranes and the train stations, the gangs' phones while off a job, the job's targets above or below the player, the
// peds and gangs out to get the player and the law, and each gang's icon on the frame toward its information phone; the
// map drawn in the level's colours (on an old monitor in the scanner) or the original (MINIMAP VIEW). The pause menu's MAP (M) shows the whole city.
#pragma once

#include "types.hpp"

class Hud_Arrow;

namespace PortMinimap
{
// A level has loaded: nothing of the last one's stays, its map is built.
void Reset();

// With the HUD, under the briefs and the pause menu.
void Draw();
// The minimap drawn this frame with MINIMAP ONLY: the game's arrows are not.
bool HidesArrows();
// Each logic step after the game's arrows: the places explored, the waypoint reached, the pins, and the arrow by the
// player toward the MAP's waypoint, shown with the game's arrows (MINIMAP ONLY off, or without the minimap).
void Update();
void DrawWaypointArrow();
Hud_Arrow* WaypointArrow();

// The pause menu's MAP: the whole city, opened fitted to the land. Moved while the arrows, WASD, the left stick or the
// d-pad are held or the mouse drags it, zoomed by the wheel and the right stick; ZoomCityMap by steps (in above 0),
// CentreCityMap back on the player; a click (not a drag) sets the waypoint, moves it, or clears it on it.
void OpenCityMap();
void CentreCityMap();
void ZoomCityMap(s32 steps);
// The waypoint at the MAP's middle, moved there, or cleared if it is there; both maps show it until the player reaches it.
void ToggleCityWaypoint();
// By touch: the MAP dragged by dx, dy screen pixels, or zoomed by a factor (in above 1) keeping the place at x, y there.
void PanCityMap(f32 dx, f32 dy);
void PinchCityMap(f32 factor, f32 x, f32 y);
// Where the MAP or the minimap was last drawn (left, top, right, bottom); false if the minimap was not, the last frame.
void CityMapRect(f32* pRect);
bool MinimapRect(f32* pRect);
// The map in that screen rectangle with icons at the HUD scale ui, and the input; then DrawCityMarkers draws the
// districts' names, the pins, phones, targets, waypoint and player over it (in the game's style), and the buttons zoom
// in, zoom out and back to the player (pButtons: their row's left, top, right, bottom, for touch). True when the right
// button asks to go back.
bool DrawCityBase(f32 left, f32 top, f32 right, f32 bottom, f32 ui, const f32* pButtons);
void DrawCityMarkers();
// The MAP's key, what the level has: entry i's name in English (a gang's in the game's language), NULL past the last,
// and its icon centred at (x, y). Built as the MAP opens.
const wchar_t* LegendName(s32 i);
void DrawLegendIcon(s32 i, f32 x, f32 y, f32 ui);
// A black panel beside the map, for the page's texts.
void DrawShade(f32 left, f32 top, f32 right, f32 bottom);
} // namespace PortMinimap
