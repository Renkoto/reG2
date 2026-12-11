// GUN EFFECTS: smoke from a gun after a long burst and spent casings, planned in the original design document's
// particle engine but never made. Purely visual: no game random numbers, nothing the simulation reads.
#pragma once

#include "types.hpp"

class Sprite;

namespace PortGunFx
{
// A gun fired, from ParticleManager::GunMuzzelFlash (a ped's sprite, or a car's for its machine guns).
void Shot(const Sprite* pShooter);
// In the map's draw, for each layer from 1 to 7 (MapRenderer::Draw): the casings on the ground before its sprites, so
// that they lie under them, and the smoke and the casings in the air after them (PortFireSmoke::DrawLayer).
void DrawGround(s32 layer);
void DrawLayer(s32 layer);
} // namespace PortGunFx
