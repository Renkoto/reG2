// BLOOD ON CARS: the original design document's (page 11) "every time a ped is run over, attach a blood particle object
// to the car", never made. Purely visual: no game random numbers, nothing the simulation reads.
#pragma once

#include "Fix16_Point.hpp"

class Car;
class Char;
class Sprite;

namespace PortCarBlood
{
// A car hit a ped (CarPhysics, before Char::HandleCarImpact): pCar the car or trailer that touched it, impact as given to it.
void Hit(Car* pCar, Char* pChar, const Fix16_Point& impact);
// The car's damage repaired (Car::RepairDamage): a respray, a garage or a script.
void Clean(Car* pCar);
// In Sprite::Draw, just after the car's quad (gSpriteVerts).
void Draw(Sprite* pCarSprite);
} // namespace PortCarBlood
