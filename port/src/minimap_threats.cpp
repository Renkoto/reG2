// On the minimap: the peds attacking the player and the members of gangs that hate them in red, the law's vehicles
// with their lights flashing red and blue while the player is wanted, and the law on foot then.
#include "minimap_internal.hpp"
#if defined(GTA2_PORT_SDL)
#include "Car.hpp"
#include "Game.hpp"
#include "Gang.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "Char_Pool.hpp"
#include "char.hpp"
#include "enums.hpp"
#include "sprite.hpp"
#include <SDL3/SDL.h>
#include <math.h>

namespace PortMinimap
{
namespace
{
// The law's vehicles (BonusTracker's fed cars), by kind.
enum Law
{
    kNotLaw,
    kPolice,
    kSwat,
    kFbi,
    kArmy,
};

Law LawOfCar(s32 model)
{
    switch (model)
    {
        case car_model_enum::COPCAR:
            return kPolice;
        case car_model_enum::SWATVAN:
            return kSwat;
        case car_model_enum::EDSELFBI:
            return kFbi;
        case car_model_enum::apc:
        case car_model_enum::GUNJEEP:
        case car_model_enum::JEEP:
        case car_model_enum::TANK:
            return kArmy;
        default:
            return kNotLaw;
    }
}

bool LawOnFoot(s32 occupation)
{
    switch (occupation)
    {
        case ped_ocupation_enum::police:
        case ped_ocupation_enum::swat:
        case ped_ocupation_enum::fbi:
        case ped_ocupation_enum::army_army:
        case ped_ocupation_enum::walking_guard_29:
        case ped_ocupation_enum::walking_swat_guard_30:
        case ped_ocupation_enum::walking_army_guard_31:
        case ped_ocupation_enum::roadblock_cop_37:
        case ped_ocupation_enum::road_block_tank_man:
            return true;
        default:
            return false;
    }
}

bool Attacking(const Ped* pPed, const Ped* pTarget)
{
    const auto attack = [](s32 objective) {
        return objective == objectives_enum::kill_char_any_means_19 || objective == objectives_enum::kill_char_on_foot_20 ||
               objective == objectives_enum::punch_char_23;
    };
    return (pPed->mObjectiveTargetPed == pTarget && attack(pPed->mObjective)) ||
           (pPed->mInternalTargetPed == pTarget && attack(pPed->mInternalObjective));
}

// A law lamp's colour by its kind.
void LawColour(Law law, f32* pRgb)
{
    static const f32 kColours[][3] = {{0, 0, 0}, {0.35f, 0.5f, 0.9f}, {0.4f, 0.42f, 0.75f}, {0.42f, 0.42f, 0.45f}, {0.55f, 0.6f, 0.32f}};
    for (s32 k = 0; k < 3; k++)
    {
        pRgb[k] = kColours[law][k];
    }
}
} // namespace

void DrawThreats(const View& v)
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    const Ped* pMe = pPlayer ? pPlayer->mPlayerPed : NULL;
    if (!pMe)
    {
        return;
    }
    const bool wanted = pMe->get_wanted_star_count() > 0;
    const f32 t = SDL_GetTicks() / 1000.0f;
    const bool flash = fmodf(t * 3.0f, 1.0f) < 0.5f; // the sirens' half beats, red then blue
    const f32 pulse = 0.5f + 0.5f * sinf(t * 2 * 3.14159265f * 2.0f);
    f32 x, y, out;

    // The law's vehicles with someone at the wheel, held at the edge a little past it while wanted.
    for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : NULL; pCar; pCar = pCar->mpNext)
    {
        const Law law = LawOfCar(pCar->mCarInfoIdx);
        const Sprite* pSprite = pCar->mCarSprite;
        if (law == kNotLaw || !pSprite || !pCar->mDriver || pCar->mDriver == pMe || pCar == pMe->mCar)
        {
            continue;
        }
        if (!ToScreen(v, ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), 4.0f * v.mUi, wanted ? 2.0f : 1.0f, &x, &y, &out))
        {
            continue;
        }
        const f32 alpha = EdgeAlpha(out) * v.mAlpha * SweepLight(v, x, y);
        if (wanted)
        {
            DrawGlow(v, x, y, 12.0f, flash ? 0.65f * alpha : 0.0f, 0.04f * alpha, flash ? 0.0f : 0.75f * alpha);
        }
        f32 rgb[3];
        LawColour(law, rgb);
        DrawBead(v, x, y, law == kArmy ? 10.0f : 9.0f, rgb, alpha);
    }

    // Peds: the law on foot while wanted, the attackers and the hostile gangs' members.
    for (Ped* pPed = gPedPool ? gPedPool->mPool.GetFirstUsed() : NULL; pPed; pPed = pPed->mpNext)
    {
        if (pPed == pMe || pPed->isDead() || pPed->mCar || !pPed->mGameObject || !pPed->mGameObject->mSpritePtr)
        {
            continue;
        }
        const Sprite* pSprite = pPed->mGameObject->mSpritePtr;
        const bool law = LawOnFoot(pPed->mOccupation);
        const bool attacking = Attacking(pPed, pMe);
        const bool hostile = pPed->mpGang && pPed->mpGang->IsRespectNegativeForPlayer(pPlayer->get_idx());
        if (law ? !wanted : !(attacking || hostile))
        {
            continue;
        }
        if (!ToScreen(v, ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), 3.0f * v.mUi, attacking ? 1.5f : 1.0f, &x, &y, &out))
        {
            continue;
        }
        const f32 alpha = EdgeAlpha(out) * v.mAlpha * SweepLight(v, x, y);
        if (law)
        {
            const f32 blue[3] = {0.4f, 0.55f, 0.9f};
            DrawBead(v, x, y, 7.0f, blue, alpha);
            continue;
        }
        const f32 red[3] = {0.95f, 0.2f, 0.12f};
        if (attacking)
        {
            DrawGlow(v, x, y, 10.0f + 3.0f * pulse, 0.6f * alpha * pulse, 0.05f * alpha * pulse, 0.0f);
            DrawBead(v, x, y, 8.0f, red, alpha);
        }
        else
        {
            const f32 dull[3] = {0.8f, 0.22f, 0.15f};
            DrawBead(v, x, y, 7.0f, dull, alpha);
        }
    }
}
} // namespace PortMinimap
#endif
