# A minimap for the port

Status: in the game as DISPLAY > MINIMAP in frame J or a round radar (`port/src/minimap*.cpp`), and as the pause
menu's MAP (`port/src/city_map.cpp`): see [In the game](#in-the-game). The rest of this note is the design
study it came from: the frame designs, the map treatments, where every map layer comes from, and how it
would be built.

The goal is a minimap that looks like part of GTA2's own HUD rather than a modern overlay.

## What makes the HUD look the way it does

The HUD sprites (`user` sprites in the level `.sty`) are 3D renders reduced to an 8-bit palette:

- soft gradients and specular highlights, lit from the **top left**;
- about 130 colours per sprite, binary transparency, no hard black outline (edges fade through
  a dark rim, like ambient occlusion);
- short bevels (2 to 5 px) on small objects: a respect meter is 71x16, the pager 56x48;
- a few materials: bronze/khaki rims (`#463624` to `#978f75`), ribbed coloured glass tubes with a
  lit core, dark green-black plastic, a green LCD (`#629128`), coloured rubber caps, small lamps.

## Frame rendering

`tools/mm_lib.py` and `tools/designs.py` draw every frame from code; no game pixel is reused.

| Step | What it does |
|------|--------------|
| Shapes | Signed distance fields in HUD pixels: circle, rounded rect, chamfered rect, polygon |
| Height | Profiles along the distance: half-round bead, bevel, plateau; ribs as a cosine along the path |
| Materials | Albedo, specular strength and exponent, emission (lamps, tube cores) per region |
| Light | Normals from the height gradient, Blinn-Phong, light from the top left, ambient occlusion from the blurred height deficit, a slight key-light falloff |
| Supersample | Everything at 16 samples per HUD pixel, box-downsampled to 1x, 1.5x, 2x |
| Palette | Median cut to 128 colours with k-means refinement (keeps small saturated details), alpha cut at 50% |
| Glass | Separate soft overlay: inner shadow of the bezel and a sheen, drawn over the map |

Each frame ships as `frame` (screen hole transparent), `glass` and `screen_mask`, at 1x and 2x
(`assets/frames/`).

## The eight frames

| | Frame | Size (1x) | Idea | Map | Build |
|-|-------|-----------|------|-----|-------|
| A | Respect ring | 96x101 | A respect meter bent into a ring: bronze lips, ribbed glass tube, bright N cap, three lamps | any | fixed image, map in a disc |
| B | Pager handset | 104x95 | Same plastic and khaki bezel as the pager, orange button, LED | green LCD | 9-slice |
| C | Steel plate | 98x102 | Gunmetal plate, cut corners, screws, N tab, hazard stripe | any | 9-slice |
| D | Compass dial | 104x100 | Polished ring with ticks and NESW, socket holding the zone's gang icon | any | fixed image |
| E | Tube frame | 104x92 | Four straight respect-meter tubes, rubber corner caps | block kind | 9-slice (the tube repeats) |
| F | Police scanner | 104x100 | Navy housing, red and blue light bar, curved CRT | phosphor + sweep | fixed image |
| G | Dashboard gauge | 100x104 | Hood, chrome cone bezel, black dial with ticks, N pointer | night | fixed image, map in a disc |
| H | 90s handheld GPS | 96x110 | Yellow rubber bumper (frontend colours), antenna, keys | grey LCD | 9-slice |

Ranking: **A** (with the E map), **E**, F, B, H, G, D, C.

- A and E are the closest to the respect meters; A is round, so it also suits the rotating camera
  option, E stretches to wide screens.
- F has the most character, and its light bar could flash with the wanted level.
- D's gang socket is worth keeping as an extra on A or E.

## Map treatments

The minimap is legible because of the map, more than the frame. Two sources:

| Source | How | Result |
|--------|-----|--------|
| Lid textures | Top-most lid tile of each column, box-filtered to a few pixels, shaded by height | Faithful, but beige and low contrast at 3 px per block |
| Block kind | Ground type (`slope_type & 3`) and height of the top block: water, road, pavement, field, building | Clear streets and blocks |

Block-kind maps get a dark rim where a building meets a lower block, and a cast shadow toward
the bottom right. Palettes:

| Style | Used by | Colours |
|-------|---------|---------|
| lid colours | A, C, D | Lid tiles, slight contrast boost |
| green LCD | B | Lid luminance in 4 greens (`#243814` to `#7ea83c`), cell grid at 2x |
| block kind | E | Light roads, mid pavement, green fields, slate buildings lighter with height, 18% lid texture |
| phosphor | F | Luminance in green, glow, range rings, sweep with a trail, scanlines |
| night | G | Dark buildings, amber roads |
| grey LCD | H | Block kinds in 4 grey-greens (`#2a3124` to `#b9c3a3`) |

## Map layers and their sources

| Layer | File and record | Icon |
|-------|-----------------|------|
| Ground | `.gmp` DMAP: lids, heights, ground types | |
| Gang territory | `.gmp` ZONE type 14 (`Gang_14`), linked by name to the gang (`yakuzagang`, `krisgang`...) | 30% tint, edge where gangs meet |
| Gang colour | `.scr` SET_GANG_INFO (opcode 223/322) `mArrowId`, then the respect meter pip, user sprite `70 + arrow` | |
| Gang icon | user sprite `63 + arrow` (the respect meter icon) | game sprite |
| Info phone | SET_GANG_INFO position, also an OBJ_DATA of model 163 | code_obj 510 |
| Mission phones | OBJ_DATA (opcodes 15 to 20) models 180 green/easy, 178 yellow/medium, 176 red/hard; THREAD_DECLARE4 (213) ties each to its mission | code_obj 510, code_obj remap 0 / 2 / 1 |
| Church (save) | The THREAD_DECLARE5 (214) area trigger whose thread starts with DO_SAVE_GAME (438) | our pin |
| Garages | OBJ_DATA model 130 (`car_shop_130`), bays grouped; value 250 car gun, 251 oil, 252 mines, 253 plates, 254 car bomb, other values respray | our pin |
| Train stations | ZONE type 6 (platforms) | our pin |
| Kill frenzies | OBJ_DATA model 286 | code_obj 286 |
| Secret tokens | OBJ_DATA model 266 | code_obj 9 |
| Pickups | OBJ_DATA models 200 to 239 | first frame of their code_obj |
| Player start | PLAYER_PED (opcode 5) | our arrow |

Formats, from the decompiled loaders:

- `.scr` (`ScriptManager::Load`): `u16[6000]` base pointers, 64 KB of commands (header
  `s16 this, u16 type, s16 next, s16 ret`), `u16` string table size, then entries
  `s16 id, s16 zone, s16 type, s16 pad, u8 len, name`. Positions are `Fix16` (14 fractional
  bits); a z of 255 means ground level.
- `.gmp` ZONE: `u8 type, x, y, w, h, name length`, then the name.
- Code object sprites: `CreateCodeObjectDefinitions` gives each model in `gCodeObjectTemplates`
  the next `mNumSprites` sprites, so a model's first sprite is the running sum (phone 163: 510,
  token 266: 9, frenzy 286: 286, health 230: 167). The 126 templates add up to the 552 code_obj
  sprites of the style, which confirms it.
- Sprite palettes: sprite `n` uses virtual palette `PALB.tile + n`; code object remaps start at
  `tile + sprite + car_remap + ped_remap` (`gtx_0x106C::GetTruePalette`).

**Reliable from the files:** zones, gang info, phones and their colours, the church, garages,
frenzies, tokens, pickups, player start. Per level: 3 gangs, 3 info phones, 15 mission phones, 1
church, 4 to 6 garages, 15 or 16 frenzies, about 50 tokens. Industrial also has
`islagang`, a gang with arrow 0 and no respect: not a real gang, left untinted.

**Not drawn:** the `Restart_16` zones are where the player reappears after dying or an arrest (the nearest one at least
10 blocks away and out of view, `Player::RespawnPlayer`): hospitals' ambulance bays in Residential and Industrial, but
streets, a park and a plaza in Downtown. The `Arrest_Restart_20` zones (Downtown only) are never read by the game.

**From runtime state in the port, not the files:**

| What | Where |
|------|-------|
| Gang colour, info phone | `gGangPool` (`mArrowColour`, `mInfoPhoneX/Y/Z`) |
| Phones still active, dead after a mission | `gScriptManager->mPhoneIds` and the object pool (`dead_phone_174`) |
| Objects spawned by mission scripts (`.mis`) | object pool |
| Zones, ground, heights | `gMap_0x370` |
| Mission targets | `Hud_Arrow` targets |
| Tokens taken, frenzies done, pickups respawned | game state |

## Placement

- Everything else sits at the top (respect meters, pagers, wanted heads, zone and car names,
  lives, score, hearts, weapon) or bottom left (brief portrait). The free corner is the **bottom
  right**, 6 HUD px from the edges, scaled like the hearts by HUD SCALE and SAFE AREA.
- At 16:9 the corner is always free: briefs stay 4:3 wide and left anchored.
- At 4:3 the last brief lines run under it: fade the minimap out while a brief shows, or narrow
  the brief wrap width.

## Building it in the port

- **Map texture**, built once per level load from `gMap_0x370` and the tile data already in
  memory: one colour per block (block kind, or the lid tile's average colour), 1 texel per block
  (256x256) with nearest sampling, or 4 per block (1024x1024) with the rims and shadows. Territory
  tint baked in, since zones do not move.
- **Draw order:** map (a triangle fan for round screens, a scissored quad otherwise, UVs centred
  on the player, rotated with the camera if it rotates), then pins and icons, the player arrow
  (rotated to the ped heading), the glass overlay, the frame, and the extras (A's N cap orbiting
  when the camera turns, D's gang icon from the `.sty`).
- **Sizes:** frames about 100x100 at 1x; the map at 2 to 3 px per block (22 to 33 blocks
  across); icons about 8 to 13 px at 1x.
- **Assets:** the PNGs in `assets/` and `port/resources/minimap` are original art, so they can ship;
  pick 1x or 2x by HUD scale and filter in between. Game icons (phones, gang icons, frenzies,
  tokens) are read from the user's `.sty` at run time and never stored.
- **Cost:** a fixed-image frame plus the map texture is a day or two; the animated F sweep and a
  rotating map add a little.

## Prior art

Existing radar mods for the original game, all from the same base: GTA3's radar code backported
through re3, drawing prebuilt radar tile images per district.

| Project | Notes |
|---|---|
| [gennariarmando/gta2-radar](https://github.com/gennariarmando/gta2-radar) | The original mod by _AG: rectangular radar, gang, church and garage blips, objectives with height markers, tiles addable for custom levels |
| [r3538987/gta2-radar-11.44](https://github.com/r3538987/gta2-radar-11.44) | Built for v11.44, adds pickup blips (after Sektor's gta2-radar), a larger radar on the pause stats screen, edge clamping (`EnableRadarEdgeClamp`) |
| [Traeskie/gta2-radar](https://github.com/Traeskie/gta2-radar) | A fork of _AG's mod |

Differences with this study: the map here is built from the level's `.gmp` and `.sty` at load
time instead of prebuilt tiles, so custom levels work without extra files, and the frame follows
GTA2's HUD rather than GTA3's. Their code derives from re3, so it is a reference for features
and blip rules, not code to copy.

## In the game

DISPLAY > MINIMAP, off by default and in both styles: it adds what the original never showed, so players turn it on.

- **Place and look:** in the bottom left corner, 6 from the safe area's edges, scaled by HUD SCALE, in one of
  two skins (MINIMAP STYLE, greyed with MINIMAP off; `kSkins` in `minimap.cpp`, a frame, its glass, the map's
  inset, round or not, the gang icons' rail and the lamps):
  - **SCANNER** (default): frame J, the police scanner of the 3DS port (`assets/frames/J_police_scanner`, its
    110x110 9-slice), drawn at 100x100 HUD pixels at 1x (`tools/make_frames.py <dir> J 100x100`), the map in
    its 74x74 hole. While the player is in a gang's territory the light bar's lens is lit in the gang's colour
    and the small lamp top right red when the gang hates the player (respect -20 or less), else green.
  - **RADAR**: a plain round radar after GTA3's, a flat black ring with a black N badge, 88x88 (`radar_ring`,
    `tools/make_frames.py <dir> K 88x88`, `assets/frames/K_radar_ring`), the map a disc of 82, no glass.

  Where a brief's face reaches it (4:3), it fades while the brief shows.
- **Map:** built while each level loads (`PortMinimap::Reset` after `Game::BootGame`) from `gMap_0x370` and the
  style's tiles, 4 texels per block: each texel the average colour of 16x16 texels of the top lid, turned and
  flipped as its face word says. A lid more than 60% see-through above the ground is skipped (tree tops, wires),
  and so is a lid tile past the style's 992 (1023 marks a diagonal block's three-sided lid). Roofs lighten as they
  rise, with a cast shadow to the bottom right (`render_map.py`'s shading). Custom levels work as they are.
- **MINIMAP VIEW** (DISPLAY, with MINIMAP): DRAWN by default, or ORIGINAL for the map from the roofs' textures above.
  The drawn map (`minimap_look.cpp`, built with the map, about 0.1 s on a PC) shows each block flat in the level's own
  colours: the ground by kind (road, pavement, field, water: the level's average lid colour for it, livelier) and each
  building (roof blocks joined at one level) in its roof's average, then lights it as a model: roof edges bevelled and lit from the top
  left with an outline on their higher side, shadows cast to the bottom right, darker where walls meet the ground. In the
  SCANNER skin it is on an old monitor (the RADAR shows it plain): the screen is slightly curved (the icons placed through the same lens), with fine scanlines, a faint flicker and dark
  corners under the glass; every 10 s a pale pulse grows from the player to the edge, as a motion tracker's, and every
  14 s a band rolls down with the picture shifted, as an old monitor losing its sync. Moving lamps leave a short streak in their colour, at most three lamps long.
- **View:** north up, the player's arrow (or the car's) facing as it does (a heading of 0 faces south). 24 blocks
  across on foot, more in the same ratio as the game's view widens when its camera rises with speed (the camera's
  height above the player plus 8, as `Camera::IsSpriteInView`; 7 at rest), up to 48.
- **Threats** (`minimap_threats.cpp`), as small lamps in the respect meters' bronze: in red the peds attacking the
  player (killing or punching them, with a pulsing glow) and the members of the gangs that hate them (respect below
  -19, `Gang::IsRespectNegativeForPlayer`, as the game's own rule for opening fire); the law's vehicles with someone at
  the wheel (BonusTracker's fed cars: police blue, SWAT navy, FBI grey, the army's olive), their lights flashing red
  and blue while the player is wanted, then held at the edge up to twice the map's size away; the law on foot (police,
  SWAT, FBI, army, guards, roadblocks) in blue only while the player is wanted.
- **Pins:** the design study's badges (`port/resources/minimap`, from `tools/fullmap.py`'s `badge`): the church
  (the `THREAD_DECLARE5` trigger whose thread starts with `DO_SAVE_GAME`), the garages (`car_shop_130` objects
  the level's script declares or the object pool holds; a garage's row of bays, one pin), the train stations
  (platform zones within 8 blocks grouped) and the cranes (`gCranePool_D9C`, at their rotors). As on GTA3's
  radar, a pin up to twice the map's size away already shows on its edge, fading.
- **Found as you play** (`explored.cpp`): the city in cells of 4x4 blocks, each marked once it has been in the
  minimap's view (shown or not). A pin, and on the MAP a phone, shows once its cell is marked (the church always); the MAP darkens
  the cells never marked. The cells are saved at the end of the `.svg`, after the game's own parts (a `reG2`
  tag, a version and a size), which the original's loader never reads.
- **Phones and targets** (`Hud_Arrow` targets): off a job, the phones as badges in the pins' style (a receiver
  on the game's phone colours: the job phones' green, yellow and red, the gangs' blue information phones;
  `tools/fullmap.py` `badge`), where the game shows their arrow or within twice the map's size, see-through while
  the gang's respect is too low for the job (`Hud_Arrow::CheckVisibility`'s rule). A job's targets as a pink
  blip, apart from the red phones as on GTA3's radar, or a triangle when more than half a block above or
  below, held at the edge and fading beyond it.
- **Gangs:** each gang of the respect meters as its icon on the frame's rim toward its information phone
  (`Gang::mInfoPhoneX/Y`), as the game's gang arrows lead there, off the corners and the N, and above
  the phone once it is on the map; a gang without one toward the nearest part of its territory (`Gang_14`
  zones), in the top left corner while the player is in it.
- **MINIMAP ONLY** (DISPLAY, with MINIMAP, off by default): the game's arrows round the player hidden while the
  minimap shows, phones and targets on the minimap alone. Neither in a network game.
- **MAP (M)** in the pause menu, or at once with M (unless a control uses it; M or Esc then resumes the game); SDL
  builds only. M, Q and E work by position, as the game's keys, and their labels show what the keyboard's layout
  prints there (`,`, A and E on AZERTY); in pad mode the title has no key. The whole city on the left of a column
  with the key, the buttons and the controls, opened fitted to where the level is played (its largest stretch of
  land: a bonus level's island). The map's own colours, each gang's territory tinted and edged with the gang's
  colour (its respect meter's pip, user sprite 70 plus its arrow colour); the districts' names once each (the
  navigation zones of a name, at their area-weighted middle) on black, under the pins, phones, targets and player.
  The key lists what the level has. Arrows, WASD, the left stick or the d-pad move it while held, or the mouse
  drags it; the wheel, Q and E, - and +, the right stick or the + and − buttons zoom (20 blocks across to the
  whole city); Space, C, the pad's X or the arrow button go back to the player. Enter or a click sets the
  waypoint, elsewhere moves it, on it clears it; both maps show it (a badge in the pins' style, a flag on a
  diamond in the arrow's blue, `tools/fullmap.py` `badge`) until the player reaches it, and while the game's
  arrows show, the game's job arrow, recoloured in the waypoint's blue from the player's style, points to it from
  beside the player. It works with MINIMAP off. On the web a tap is a click, so the buttons zoom.

Behaviour (which blips, phones only off a job, the fade past the edge, the height markers) follows the
radar mods below; none of their code or tiles is used.

## Tools

`tools/` holds the generators and readers. They run with `python3 -I`, need Pillow and numpy,
and read the game data without writing to it.

```sh
tools/capture_all.sh <copy of the game dir>                # headless captures (gamescope, Linux port)
tools/run_all.sh <game data dir> <game dir copy> <out dir>  # the study's sheets, about 30 s
```

| Script | Role |
|--------|------|
| `sty.py`, `scr.py`, `gmpzones.py` | Readers for `.sty` sprites and palettes, `.scr` commands and strings, `.gmp` zones |
| `render_map.py` | Top-down render from lid tiles, plus height and ground type grids |
| `mm_lib.py`, `designs.py` | Frame renderer, the eight frames, and the minimap's skins J and K |
| `make_frames.py` | Frames J and K with their glass, mask and lamps: J at 110x110 for a 9-slice, or both at a size |
| `make_buttons.py` | The MAP's zoom and back-to-player buttons, keys in frame J's metal |
| `make_all.py` | Frames, glass, masks, markers, composites, overviews |
| `variants.py`, `placement.py` | Map treatment variants, HUD zone diagram |
| `fullmap.py`, `minimap_pois.py` | Full maps with territories and points of interest, minimap with them |
| `extract_hud.py`, `zoomref.py` | HUD sprite contact sheet and zooms, for study |
| `mmrun.sh`, `capture_all.sh` | Headless captures |

The sheets `run_all.sh` writes contain game graphics (captures and sprites from the user's data), so they
are not in the repository.
