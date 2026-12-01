#include "explored.hpp"
#include "saves.hpp"
#include <math.h>
#include <string.h>

namespace PortExplored
{
namespace
{
u8 sBits[kBytes];

s32 Cell(f32 blocks)
{
    const s32 cell = static_cast<s32>(floorf(blocks / kCellBlocks));
    return cell < 0 ? 0 : cell >= kCells ? kCells - 1 : cell;
}
} // namespace

void Start(const char_type* pSaveName)
{
    memset(sBits, 0, sizeof(sBits));
    if (pSaveName && *pSaveName && PortSaves::IsValid(pSaveName))
    {
        PortSaves::ReadExtra(pSaveName, sBits, sizeof(sBits));
    }
}

void Mark(f32 x, f32 y, f32 across)
{
    const f32 half = across / 2;
    for (s32 cy = Cell(y - half); cy <= Cell(y + half); cy++)
    {
        for (s32 cx = Cell(x - half); cx <= Cell(x + half); cx++)
        {
            sBits[(cy * kCells + cx) / 8] |= static_cast<u8>(1 << (cx % 8));
        }
    }
}

bool IsExplored(f32 x, f32 y)
{
    const s32 cx = Cell(x), cy = Cell(y);
    return (sBits[(cy * kCells + cx) / 8] >> (cx % 8)) & 1;
}

const u8* Bits()
{
    return sBits;
}
} // namespace PortExplored
