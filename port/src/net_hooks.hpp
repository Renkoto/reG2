// The network game's hooks (port/docs/netcode.md, "The game's code"): what the game's code (Source/, under GTA2_PORT),
// compat/ and port/src/ call or read for it, in one place; port/net/ sets them. Each is NULL, or the original's value,
// until a network game starts.
#pragma once
#include "types.hpp"

class Car;
class Char;
class Explosion;
class Object;
class Ped;
class Player;
class gmp_map_zone;
class Sprite;
struct Frontend;

// The crash report (compat/src/main.cpp): installed for network games only, as it isn't signal-safe; the hook is called
// last, the network game's view of the game
void port_InstallCrashReport();
extern void (*gPortCrashHook)();
// After a sprite moved (Sprite::InvalidateZColAndBBoxes, every setter of its place calls it); NULL but for a check
// (GTA2_NET_CHECKGRID: one moved off the map)
extern void (*gPortSpriteMovedHook)(Sprite*);
// Before a sprite goes back to its pool (Sprite::PoolDeallocate); NULL but for a check (GTA2_NET_CHECKSTALE)
extern void (*gPortSpriteFreedHook)(Sprite*);
// While the game waits for its next step: the netcode's polling, so a ping is answered at once and neither a step nor
// a frame wait adds to the round trip
extern void (*gPortIdleHook)();
// A network client's: reG2's frame loop runs its game (winmain.cpp), frames drawn between the steps; a server and a
// replay run the original's, a step then a frame
extern bool gPortNetFrameLoop;
// A network client's, live or replayed: its step is the netcode's frame hook, the tick, then this, before any draw.
// NULL (a server): the tick, then the hook
extern void (*gPortNetAfterTickHook)();
// A network game's time between two steps in microseconds, apart from the step's game length (GetFrameDurationMs): a
// client's pacing, 0 for a replay (no waiting); negative: the step's length
extern s32 gPortNetPaceUs;
// A headless dedicated server's: the original's frame path (winmain.cpp) runs no Game::Draw after a step, as nobody
// sees it and the steps don't depend on it (port/docs/netcode.md, "The game loop")
extern bool gPortNoDraw;

// No audio device for the game: sound_obj then doesn't run at all. A network server's: nobody hears it, and its
// listener follows slot 0's camera, whose ped (once that player left) can be any ped's, in any car
extern bool gPortNoAudio;
// Called in sound_obj::ServiceSoundEffects before (false) and after (true) the audio entities ask for their samples;
// NULL but on a network client, whose sound log notes them and adds what its resimulated ticks owe
extern void (*gPortSoundRequestsHook)(bool requested);
// After the mixer starts a sample (compat/src/miles.cpp, miles3d.cpp: its handle); NULL but for a log (GTA2_NET_SFXLOG)
extern void (*gPortSampleStartHook)(const void* handle);
// The sound's counters for a network client's log (port/net/engine/sound_diag.cpp), each an increment where sound_obj
// decides: what was asked for, by kind, and why it went unheard. Index 0 for a live frame, 1 for a resimulated tick
struct PortSoundStats
{
    enum
    {
        kSprite,
        kWeapon,
        kCollision,
        kOther,
        kReleasing, // AddReleasingSounds: a sound fading out, asked for again
        kKinds
    };
    u32 requests[2][kKinds]; // AddSampleToRequestedQueue
    u32 queueFull[2]; // quieter than the queue's quietest, the queue full
    u32 outOfRange[2]; // beyond its range (CalculateDistance)
    u32 silent[2]; // at volume 0 (VolCalc)
    u32 frames, pausedFrames, noListenerFrames; // ServiceSoundEffects: paused (or the results), no camera entity
    u32 resimTicks, resimPaused, resimOff; // a client's resimulated ticks: with the restored sound paused, or off (no pass)
    u32 started, refused, badSample, noRate; // ProcessActiveQueues' new samples: started, InitSampleForType said no...
    u32 busyMax; // channels playing at a frame's end, the most
    u32 entityAdds, entityFrees, addFails, cameraRefused; // AddSoundObject, FreeSoundEntry: a full table, a second camera
    u32 cryAsked, cryFar, crySilent, cryFull, cryStarted, cryCut; // a player's death cry: asked for, unheard, started, stopped early
};
extern PortSoundStats gPortSoundStats;
// A player's death cry (sound_obj::PortPlayerDeathCry): asked for, unheard, started, ended; NULL but for a log (GTA2_NET_SFXLOG)
struct sound_0x68;
extern void (*gPortDeathCryHook)(const char* what, s32 a, s32 b, const sound_0x68& sample);
extern int gPortSoundSide; // 1 while a network client's resimulated tick asks for its sounds
// The mixer's (compat/src/miles.cpp) since the last call, then reset
struct PortMixerStats
{
    u32 starts, emptyStarts; // AIL_start_sample, of them with no data
    u32 callbacks, frames; // the audio device's callbacks and the frames they asked for
    u32 voicesMax; // samples playing in a callback, the most
    u32 streams; // streams playing now
    float peak; // the loudest output sample, before the clamp
    bool open, paused; // the device
    const char* driver;
};
void port_MixerStats(PortMixerStats* pOut);
// A dedicated server (--server), known before anything runs (compat/src/main.cpp): no message box, no setup, and none of
// the files only a player uses (the keyboard layout, the attract mode replays)
extern bool gPortServer;
// No pad vibration from the game's events (rumble.cpp): a network server's, whose local player is slot 0's remote one,
// and a client's resimulation, whose hits and crashes were felt when those ticks were predicted
extern bool gPortNoRumble;
extern s32 gPortTrafficCap; // the ambient traffic cars per player: 16, or a network server's --traffic
// The players the ambient traffic and peds are for (Car.cpp, Char_Pool.cpp: the game's limits are for the whole game, and
// the first players' cameras took them all); 1 but on a network server
extern s32 gPortSpawnPlayers;
// The ambient traffic cars for the whole game (Car.cpp, in place of the original's 16)
inline s32 PortTrafficLimit()
{
    return gPortTrafficCap * gPortSpawnPlayers;
}
// Called in Game::UpdateGame after the players' tick (their cameras moved), before anything spawns; NULL but in a network
// game, whose ends give every player's cameras the same bounds: the network view, out to where its client already shows
// them (its lag ahead). What the game counts as on screen is then the same on both ends
extern void (*gPortAfterPlayersHook)();
// Called in Game::BootGame after the map script's level start, before the players are set up: NULL but in a network
// game, whose players past the script's PLAYER_PEDs get a ped there
extern void (*gPortExtraPlayerPeds)();
// Asked as a ped (re)starts at a restart zone (Ped::SpawnCharInZone): true, and it starts on the block *x, *y at the
// level *z instead of the zone's first block with ground. NULL but in a network game: a block nobody stands on
extern bool (*gPortSpawnBlock)(Ped* pPed, gmp_map_zone* pZone, s32* x, s32* y, s32* z);
// Called in CarManager::CarsService instead of the car pool's update: NULL but in a network game, whose cars move a
// car ahead of one following it first (port/net/engine/car_turns.cpp)
extern void (*gPortUpdateCars)();
// Asked in Game::UpdateGame after the players' tick: true, and nothing else runs this tick but the HUD (a network
// game's results: the world stands still, the chat goes on)
extern bool (*gPortWorldStill)();
// Asked as a car would blow up (Car::HandleCarExplosion): false, and it doesn't. NULL but on a network client, whose cars
// the server sends blow up when the server's do (a prediction can't be taken back)
extern bool (*gPortCarMayExplode)(Car* pCar);
// Car::TryHonkHorn's id, whose low bits pick the cars that honk and shout: NULL but on a network client, whose cars the
// server sends go by the server's id
extern s32 (*gPortCarHornId)(const Car* pCar);
// Called as Object_5C::CreateObject makes an object, its model set: a network game keys the ones it predicts
// (port/net/engine/shots.cpp). NULL but in a network game
extern void (*gPortObjectMade)(Object* pObject);
// Asked as a blast hurts what is near it (Explosion::ApplyBlastDamage): false, and it doesn't. NULL but on a network
// client, whose blasts made from a snapshot already hurt on the server
extern bool (*gPortBlastHurts)(Explosion* pExplosion);
// Asked as a large blast would throw its burning debris (Explosion::UpdateExplosion_18_19_20_32_33): whether it does, seen
// or not. NULL but in a network game, whose ends see through different cameras
extern bool (*gPortBlastDebris)(Explosion* pExplosion);
// Asked as a ped would die (Ped::Kill): false, and it doesn't. NULL but on a network client, whose peds on foot die by
// the server's death only
extern bool (*gPortPedMayDie)(Ped* pPed);
// Asked as a char would collide with a sprite (Char::ShouldCollideWithSprite): false, and it doesn't. NULL but on a network
// client, whose players held from a death of its own are as the dead to cars, peds and shots
extern bool (*gPortCharSolid)(const Char* pChar);
// Asked as a sprite's impact on another is queued for its sound (CollisionSoundQueue::AddCollision): false, and it isn't.
// NULL but on a network client, which hears a predicted run-over of another player once the server has it
extern bool (*gPortImpactHeard)(Sprite* pSprite, Sprite* pHit);
// Asked as a ped would use its weapon (Ped::ManageWeapon): false, and it does not. NULL but on a network client
extern bool (*gPortPedMayFire)(Ped* pPed);
// Asked as a jacker's char pulls a driver out (Char::UpdateCharB4): false, and the jacker waits at the door. NULL but in
// a network test that holds the server's pull
extern bool (*gPortMayPullOut)(Ped* pVictim);
// Asked as a ped would be deallocated (Ped::Deallocate): false, and it stays. NULL but on a network client, whose peds of
// the server go when the snapshots no longer carry them
extern bool (*gPortPedMayGo)(Ped* pPed);
// Asked for each command a script thread runs (ScriptThread::PreExecOpCode): false, and it is stepped over. NULL but on a
// network client, which runs its map script's level start for what only shows or sounds here (the server runs the rest)
extern bool (*gPortScriptCommandRuns)(u16 type);
// The frontend's network page (port/net/menu.cpp): set up after the game's own (SetupMenuStringsOptionsElements),
// and its input taken first (UpdatePageFromUserInput: true, the game's handling is skipped), then drawn over after the game
// drew it (its pictures)
extern void (*gPortFrontendSetup)(Frontend* pFrontend);
extern bool (*gPortFrontendInput)(Frontend* pFrontend);
extern void (*gPortFrontendDraw)(Frontend* pFrontend);
extern void (*gPortFrontendScreen)(Frontend* pFrontend); // the picture beside its pages (Frontend::UpdateMenuScreen)
// winmain.cpp, a network game over: the frontend page to go back to (a client that left), or -1 (the game's own)
extern int (*gPortLeaveNetworkGame)();
extern void (*gPortDrawOverlay)(); // drawn last in Game::Draw; NULL unless the netcode draws over the frame
// Called in Hud_PlayerStats::DrawPlayerStats in a network game, before the local player's frags or tag time: true, it
// drew the player's standing instead of them and of the list of the others. NULL but on a network client
extern bool (*gPortDrawNetStandings)();
// Asked when a network game has ended (winmain.cpp): true to start the next one at once, without the frontend (a
// dedicated server's map change)
extern bool (*gPortNextNetworkGame)();
// A network client's: its police are off (bSkip_police) but the server's wanted points stand, so Ped's tick neither
// zeroes them nor registers a criminal: zeroed each tick, the HUD would show no cop heads and the cops chasing a player
// would give up between snapshots
extern bool gPortKeepWantedPoints;
// A network client's: no bus of its own (PublicTransport::BusesService); its peds still go for the bus stops as the
// server's do (Ped::EnterPublicTransport, whose draw bSkip_buses would skip)
extern bool gPortNoOwnBus;
// A network client's: its cars count the ticks unseen as the server's do (Car::ManageDespawning), whose despawning
// it gets by the snapshots
extern bool gPortServerDespawns;
// A network client's: the HUD's kill notices (Hud_MpMessage::AnnounceKill) are the server's deaths only, not the ones
// its prediction starts and a restore undoes
extern bool gPortServerKillNotices;
// A network client's: a kill's points and bonuses (PlayerScoreTracker::AwardPedKilledScore, with the multi-kill messages
// and voices) are the server's, whose scores come with its snapshots, not its prediction's
extern bool gPortServerKillAwards;
// A network game's: the tag game counts the fugitive's seconds (TagGame::ExecuteGamemodeTick) though the game has no
// time limit (the netcode ends the rounds), whose flag the original counts by
extern bool gPortTagTimeCounts;
// A network game's: a new object (Object_3C::PoolAllocate) isn't airborne by its pool slot's previous one, which the
// server and a client don't share
extern bool gPortGroundedObjects;
// A network game's: a player cries out at its death (Ped::Kill's voice event 4) as the other peds do, which the original
// keeps for peds that aren't players (sound_obj::HandlePedVoiceEvent)
extern bool gPortPlayersDeathCry;
// A network game's: a sample asked for when the mixer's request queue is full is ranked among all the others
// (sound_obj::AddDetailsToRequestedOrderList); the original's search stops at the slot it takes, and the sample at that
// place in the order is lost
extern bool gPortFullQueueRanked;
// A network server's: the character a player's client typed with the key <dik> this tick, in its keyboard's layout
// (0: none), for its chat line (Hud_ChatInput::HandleChatInputKey); the server's own table is a US keyboard's
extern u16 (*gPortChatChar)(Player* pPlayer, s32 dik);
// A network client's: its players take no damage (Ped::TakeDamage), their health is the server's
extern bool gPortProtectsPlayers;
// A scoring bonus (PlayerScoreTracker: a kill streak, a stunt...) with its voice line (voice_line.hpp): true, and this
// machine shows its message and plays the voice. NULL: the user's player's, as the original; in a network game the
// server sends each player its own and a client shows only those
extern bool (*gPortScoreBonusHook)(Player* pPlayer, s32 voice);
// Asked as a player is wasted (Player::Wasted), with the player who killed it (NULL: none): the ticks its death's
// countdown runs longer. NULL but in a network game, whose kill cam then shows the killer
extern s32 (*gPortKillCamTicks)(Player* pPlayer, Player* pKiller);
// Called as a player starts (Player::InitPlayerPed) and respawns: a network game's weapons and armour for it. NULL: none
extern void (*gPortSpawnKit)(Player* pPlayer);
// The ped a wasted or busted player's view follows (Player::Service, camera mode 2) in place of its corpse or arrested
// self, pAuxPed. NULL but in a network game: the killer's during the kill cam
extern Ped* (*gPortDeathViewPed)(Player* pPlayer, Ped* pAuxPed);
// Called as a wasted player's corpse stays at its respawn as a dead pedestrian (Player::Wasted). NULL: it goes, as in
// the original; set in a network game
extern void (*gPortCorpseKept)(Ped* pCorpse);
// A network client's round keys on the gamepad (port_NetRoundPad, compat/src/pad.cpp): 0 none (no network game), 1
// Back shows the scoreboard, 2 the round's results: also the d-pad and A as the arrows and Enter (a map)
extern int gPortNetRoundPad;
