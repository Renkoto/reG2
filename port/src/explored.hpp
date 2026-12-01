// Where the player has been, for the MINIMAP's and the MAP's pins: the city in cells of 4x4 blocks, each marked once it
// has been in the minimap's view (shown or not). A pin shows once its cell is marked. Saved with the game (saves.hpp).
#pragma once

#include "types.hpp"

namespace PortExplored
{
const s32 kCellBlocks = 4;
const s32 kCells = 256 / kCellBlocks;
const u32 kBytes = kCells * kCells / 8; // a bit per cell, row by row

// A level starts: the cells of the save it is loaded from, none without one or from a save written before them.
void Start(const char_type* pSaveName);
// Every cell the square across blocks wide centred on (x, y), in blocks, touches: the minimap's view.
void Mark(f32 x, f32 y, f32 across);
bool IsExplored(f32 x, f32 y);
// kBytes, as saved.
const u8* Bits();
} // namespace PortExplored
