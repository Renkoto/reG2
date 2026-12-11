// BLOOD EFFECTS: the original design document's "every time a ped is run over, attach a blood particle object to the car"
// (page 11) and "Pedestrians. Leaves bloody skids." (page 23), never made. Purely visual: no game random numbers, nothing
// the simulation reads.
#pragma once

#include "Fix16_Point.hpp"

class Car;
class Char;
class Sprite;

namespace PortBloodEffects
{
// A car hit a ped (CarPhysics, before Char::HandleCarImpact): pCar the car or trailer that touched it, impact as given to it.
void Hit(Car* pCar, Char* pChar, const Fix16_Point& impact);
// The car's damage repaired (Car::RepairDamage): a respray, a garage or a script.
void Clean(Car* pCar);
// In Sprite::Draw, just after the car's quad (gSpriteVerts): its blood, and its tyres through any pool of blood.
void Draw(Sprite* pCarSprite);
// In Sprite::Draw, just after a ped's quad: its feet through any pool of blood.
void Feet(Sprite* pPedSprite);
// A drop of a bullet's blood burst landing (Particle_4C::UpdateSimpleBallisticMotion_state_1): its sprite, particle
// number and slowing down.
void Spatter(const Sprite* pDrop, s32 id, Fix16 slowX, Fix16 slowY);
// A pool of blood under a dead ped (Ped::Kill, with ParticleManager::SpawnBlood).
void Pool(Fix16 x, Fix16 y);
// In the map's draw, for each layer from 1 to 7 (MapRenderer::Draw): the layer whose sprites are drawn next.
void GroundLayer(s32 layer);
// Among them (SpriteTree::Draw), after the ground's: that layer's bloody tyre tracks, once.
void DrawGround();
} // namespace PortBloodEffects
