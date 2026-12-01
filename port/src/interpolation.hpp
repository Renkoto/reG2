// Drawing between two logic steps: every live sprite (cars, peds, objects, particles), the view camera, the HUD's
// arrows and the places they point to, and the players' places their names are drawn at are drawn at
// prev + (cur - prev) * alpha, objects on a car or a ped where it is drawn, then all put back exactly, so the logic only
// ever sees whole steps.
#pragma once

#include "types.hpp"

class Sprite;

namespace PortInterp
{
// Before a logic step: the positions it starts from.
void Snapshot();
// A network client's rollback, before the resimulation's last tick: the positions the step starts from in the
// corrected game
void SnapshotResim();
// GTA2_LOOP_TRACE: the last draw's objects drawn off their way between the step before and the step (after a rollback,
// in the corrected game), and the worst of them (blocks)
void ObjectCounts(u32* pOff, f32* pWorst);
// Nothing to interpolate from (load, new game).
void Clear();
// A sprite laid this step by something that moved (dx, dy) in it, a skid mark under its wheel: drawn moving
// with it, so it ends where that is drawn.
void LaidMoving(Sprite* pSprite, s32 dx, s32 dy);
// Around a draw; alpha in [0, 1] is the fraction of the next step already elapsed.
void Apply(f32 alpha);
// In its place at the original's 30 fps, nothing drawn in between: the shots sliding from a gun alone
void ApplySlidesOnly(f32 alpha);
void Restore();
// Whether a sprite turned no further this step than a car steers (its attached objects are then drawn on it)
bool Steered(const Sprite* pSprite);
// A network client's shot first shown late, mid-flight: drawn from pFrom's gun (muzzle blocks ahead of it) on its first
// frame and slid to its own place over the next few (slide false: only measured)
void SlideFrom(Sprite* pSprite, const Sprite* pFrom, f32 muzzle, bool slide);
// A network client's correction moved this sprite by (-dx, -dy) blocks: drawn from where it was, gliding to its place
// over the next steps; the game keeps the corrected place
void GlideFrom(Sprite* pSprite, f32 dx, f32 dy, f64 steps);
// What is left of a sprite's glide at the last step (blocks); false: none
bool GlideOffset(const Sprite* pSprite, f32* pDx, f32* pDy);
// A network client's correction, smoothed in the drawing only: drawn (dx, dy) blocks and rot (Ang16) off the game's
// place after this step, lerped from the offset before it, then eased out to none with a time constant of <ease> steps
// (0: held until set again); the game keeps the corrected place
void SetOffset(Sprite* pSprite, f32 dx, f32 dy, s32 rot, f32 ease);
// A sprite's offset after the last step (blocks, Ang16); false: none
bool OffsetOf(const Sprite* pSprite, f32* pDx, f32* pDy, s32* pRot);
// A slid shot's first frame: its distance from the gun as the step left it drawn and as drawn (blocks); false: none left
bool TakeSlideMeasure(f32* pWouldBe, f32* pDrawn);
// The time of the frame being drawn, in steps
f64 DrawTime();
// Sprites drawn in between, drawn where they are after a jump, drawn unturned after a snap round; then zeroed.
void TakeCounts(u32* pMoved, u32* pJumped, u32* pSnapped);
} // namespace PortInterp
