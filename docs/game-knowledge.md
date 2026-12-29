# Game knowledge: zones, save points, first fight, GOB/LMP formats

Static findings from the retail ELF (`bin/disc/SLUS_205.65`, symbols intact) and the level GOBs in
`bin/disc/BG/DATA`. Tool: `tools/gob_reader.py`. Addresses are EE virtual addresses; `$gp` = 0x4879f0.

## 1. Changing zone directly

The level name the main loop loads is the global `levelName` (0x34b660, 322 bytes, `.data`).

- `newLevel__FPc` (0x17fea0) is the developer warp: `strcpy(levelName, name)`, `levelName[0x50] = -1`,
  `debugClearStartMenu()`, `gamePause` (0x483f14) = 0, `gameControlPaused` (0x483f1c) = 60,
  `particlesPaused` (0x484300) = 0. It has no static callers in retail.
- The debug pause menu (`pauseMenuFrameRun__Fv` 0x17e738, opened by `debugCheckForPauseMenuStart__Fv`
  0x17f800) inlines the same sequence for its `menu_levelwarp` page; the page lists `warpMenu`
  (0x37f320, 16-byte rows, first word = zone name pointer). Zone names there: kelethin, faydark1-3,
  goblin1a_0..6, goblin1_f0..f2, goblin2_0..6, orccave1-3, ruinint1-2, gnomehub, anthill1-2, beachhub,
  islcaves*, ocefloor, bronzeht, frozesea, khathuun_* and more. On a net game it calls
  `hudNetLevelWarp__FPc` instead.
- `doNewWorld__FPc` (0x13a478, the script `newWorld` native) does the same `strcpy` and then picks the
  entry index for `levelName[0x50]` by matching the GOB's entry list (default -1).
- `gameLoop__Fv` (0x2cf048) polls `levelName[0]` every frame (0x2cf310: `lb levelName; beqz` skips to
  the play frame). When it is non-zero it prints `to level %s` (0x47ad60), runs `startNewWorld__Fv`
  (0x2cd1e0) and the new level's `scriptRun`.

- The new-game path in `runFrontEnd__Fv` (0x1c8338, 0x1c9028, 0x1c9390) copies the constant
  string at 0x46bf40 (`kelethin`) into `levelName`. Patching it to `faydark1` at f100 (run d) did
  NOT change the post-creation zone (f16800 still shows Kelethin), so the character-creation exit
  loads Kelethin by another path (likely the kelsel script's `newWorld`). Use `--warp` instead.

So a warp is three writes: `levelName[0x50] = entry`, `levelName[1..] = rest of name + NUL`, then
`levelName[0] = first char` (the trigger, written last).

Run with `HALOGEN_A12FULL=1` (the display page stays black; view `frame_N_S.ppm`, the scene
buffer) and `HALOGEN_R9A=1` (logs the game's scePrintf, including `to level %s`).

Host flags (src/main_headless_render.cpp), keyed to present-loop frame stamps like `--pad-script`:

- `--warp F:ZONE[:ENTRY]`, e.g. `--warp 16500:faydark1` (ENTRY defaults to -1, the level default).
- `--poke F:ADDR=HEX`, e.g. `--poke 16500:34b6b0=ff` (bytes written in order, address in hex).

Evidence (2026-12-25, build on output/champions-of-norrath-stable, `HALOGEN_A12FULL=1`):

- run b2, the References character-creation pad script up to 10300:CROSS plus `--warp 11000:faydark1`:
  log `levelName f=11001 'faydark1'` then `levelName f=11016 ''`; with `HALOGEN_R9A=1` the game
  itself prints `to level faydark1` (ra=0x2cf364, the gameLoop call site) followed by its
  faydark1 resource list (`level is faydark1_...`, ` faydark1: <hash> -1`). Scene buffer
  f10900 = warrior on the Kelethin boardwalk; f11400 onward = LOADING PLEASE WAIT, i.e. the zone
  load starts right after the warp (the unwarped run only reaches its loading screen around f12450).
- run a2, the same plus `16000:START` and `--warp 16100:faydark1`: f16101 'faydark1', consumed f16320;
  still loading at f17400.
- FAYDARK1.TEX is 110 MB against KELETHIN.TEX at 7 MB, so with the known slow loading stretch
  (round 5 item 11) the faydark1 load takes far longer than Kelethin's ~3000 frames.
  Run e (same as b2, dumps every 1000 frames from f18000): still LOADING PLEASE WAIT at f33000
  (22000 frames after the warp; stopped there). b2's trace shows `megatileGenerate__FP12_worldHeader` (ra
  0x25e810) printing `level is faydark1_...` hundreds of times, i.e. the load is busy building
  megatiles, not hung at a fixed PC. A frame inside faydark1 is not yet seen; the warp is
  verified up to the game starting the faydark1 load. Speeding up the loading stretch (item 11)
  is what stands between this and a playable faydark1.

Recipe (warp straight after character creation, no Kelethin play needed):

```
cd build-render && HALOGEN_A12FULL=1 timeout 2400 ./halogen-render ../bin/disc/SLUS_205.65 \
  --max-calls 100000000 --pad-script "<References pad script up to 10300:CROSS>" \
  --warp 11000:faydark1 --dump-frames /tmp/frames_X --dump-frames-ranges "..." > /tmp/run_X.log 2>&1
```


## 2. Save points and the first fight

Save points are GOB objects of type `Savepoint` (class `Savepoint`, ctor 0x214a48). Walking up and
pressing the action button calls `msg_poke__9Savepointi` (0x21c328): if `MC_Busy()` and
`DLG_CheckMutex()` are both clear it calls `MC_SaveGameBrowser(player)` (0x2506b8) and lights the
save point. `msg_run__9Savepoint` shows the HUD hint via `msgHudSavePoint__FP9Savepoint`.

Kelethin (`KELETHIN.GOB`, objects.ob; world units, z up):

| object | idx | position (x, y, z) | notes |
| --- | --- | --- | --- |
| Player1 (new game start) | 154 | -1352, -2900, 119 | `test=2`; king and guards around it |
| Player1 | 162 | -1298, -1365, 60 | beside the lift guard |
| Player1 | 194 | -1264, -785, 120 | |
| we_guard (lift guard) | 152 | -1233, -1356, 60 | `dialogscript=startDiad58a` |
| PushTrigger (the lift) | 153 | -1265, -1265, 39 | `action=newWorld...`, key script `return2937` |
| we_shopk (shop) | 140 | -1290, -673, 119 | `shop=1` |
| Portal | 164 | -1264, 61, 120 | |
| **Savepoint** | 163 | **-1268, 656, 60** | north of the portal, near TriggerParams 181 |
| Trigger (music) | 300 | -1349, 995, 120 | `t=startMus...` |
| **Savepoint** | 175 | **-1258, 2817, 120** | far north end |
| MSpawn goblins | 67.. | x -500..600, y 1100..1400 and around x -2000 | `type=1,goblinrecruit` etc. |

Everything important sits on the x = -1260 line running north from the start (y -2900) through the
lift (y -1265), the portal (y 61) to the first save point (y 656), about 3550 units north of the
start position and one level down (z 60 vs the boardwalk at z 120).

First fight. The Kelethin script (script.scr, AMX) uses these game-state flags: `ke_talkedToGuard`,
`ke_goblinQuestDone`, `ke_talkedToShopk`, `ke_enteredWeShop`, and has publics `goblinInitScript`,
`goblinDeathScript`, `showGoblinCount`, `maybeShowMeter`, `gobMeter`. MSpawn goblins carry
`initscript=callScric8f8` / `deathscript=callScri3d48` (callScript wrappers, most likely into the
goblin init/death publics that drive the kill counter). The lift PushTrigger's action is a
`newWorld` call; `faydark1` is the only zone string in the script, so it is the lift target
(inferred). The key script `return2937` most likely returns `ke_goblinQuestDone` (inferred, the
AMX bytecode is not disassembled). GTEXT lines say the guard gives the
"Vanquish Goblins" quest. So: talk to the lift guard (sets `ke_talkedToGuard`), kill the MSpawn
goblins (east side, x > -500, y 1100-1400, and the west group near x -2000), then the lift opens to
faydark1. With `--warp 16500:faydark1` the quest can be skipped entirely: faydark1 has 23
`goblinrecruit,goblinsoldier` spawn groups, 21 `goblinrecruit,goblinarcher`, 44 `firebeetle`, and
15 save points (e.g. idx 510 at 5515, -241, -120).

Flags are stored by `scriptSetGameState__FPci` (0x1d3ab0) / read by `scriptGetGameState__FPc`
(0x1d39c0); the table is `gameStateData` (0x7d35e8), not decoded here.

Note: KELETHIN.GOB's level LMP also holds `autosave0.cut`..`autosave9.cut`; with `autoSaveCounter`
(0x484338) this hints at an autosave path, unverified.

## 3. File formats

All little-endian.

GOB (level container, e.g. KELETHIN.GOB): a directory of 40-byte records `{char name[32]; u32
offset; u32 size}` ending at the first empty name; members are LMPs (`kelethin.lmp`, `dome.lmp`,
`env.lmp`, `waterenv.lmp`), offsets from the GOB start, 0x800-aligned.

LMP (lump): `u32 count`, then `count` records `{u32 name_off; u32 data_off; u32 size}`, all offsets
from the LMP start; names are NUL-terminated strings after the table. Several names may share one
blob (the `*_dialog.bin` stubs). GTEXT.LMP holds one member, `gtext.uni` (UTF-16 text). A level LMP
holds `<level>.world` (geometry), `objects.ob`, `script.scr`, `*.cut` (cutscenes), `*_dialog.bin`,
`*.dbin` (NPC dialog).

objects.ob (level object instances): `u32 count; u32 strtab_off;` then `count` variable-length
records: `u32 type_stroff; u16 len (includes this 8-byte header); u16 yaw (65536 = 360 deg);
f32 x, y, z; u32 nprops; u32 prop_stroff[nprops]` (a 0 entry ends the list early). Strings are in
the table at `strtab_off`: the type name (`Savepoint`, `MSpawn`, `NPC`, `PushTrigger`, ...) and
`key=value` properties. Script references look like `startDiad58a`: the first 8 chars of the
script function name plus 4 hex digits.

script.scr: an AMX (Pawn) image; packed strings store 4 chars per cell in big-endian order, so
byte-swap each 32-bit word to read them (`gob_reader.py script`).

Reader:

```
python3 tools/gob_reader.py gob     bin/disc/BG/DATA/KELETHIN.GOB
python3 tools/gob_reader.py lmp     bin/disc/BG/DATA/KELETHIN.GOB
python3 tools/gob_reader.py objects bin/disc/BG/DATA/KELETHIN.GOB --type Savepoint
python3 tools/gob_reader.py script  bin/disc/BG/DATA/KELETHIN.GOB
```

## 4. Moving the player inside a zone

`player` (0x408600) is an array of 4 player records, stride 0x5db0 (the slot-1 name sits at the
record start). Each record holds its `GameObject *` at +0x5570 (0x40db70 for player 1); the
object's position is a Point3 at +0x10 (read the same way by `showCoords__Fv` 0x17fb90 and
`msg_run__9Savepoint`). `--poke` accepts `*PTR+OFF` to write through that pointer, e.g. stand on
Kelethin Savepoint 163:

```
--poke '16300:*40db70+10=00809ec40000244400007042'   (x=-1268.0 y=656.0 z=60.0, f32 LE)
```

`playerStartPos` (0x429410, 4 x Point3) and `playerStartYaw` (0x484f38) hold spawn points.

Evidence (run c2: References Kelethin pad script + `16000:START,16450:SQUARE` and the poke above at
f16300): the log shows `poke f=16300 addr=0x5e9450 n=12` (the pointer resolved to a live object).
This run was still on LOADING at f16250, so the poke landed in the load-to-play handoff;
f16350/f16440 show a tree canopy and empty sky, f16550 walkway supports from below, and f16700
shows the character standing at ground level beside a round stone pedestal under the walkways,
consistent with Savepoint 163 (z=60, below the boardwalk at z=120). Not yet verified: the SQUARE
at f16450 came before the character settled, and no sceMc call followed. Next run: poke at
~f16700 (after the HUD shows), SQUARE ~150 frames later, look for `MC_SaveGameBrowser` / sceMc.


## 5. Every save slot under --load-save (item 37, 2026-12-29)

`tools/all_slots.sh /tmp/lv/all2 120 5` with `bin/disc-layer1` merged (here via
`PS2X_CD_LAYER1`), fast config (HOSTCLOCK=1, ENGINE_DRAW=replace, GS_NORASTER=1, FPLOG=1), 120 s
each, 5 in parallel (busy ms is inflated by the parallel runs). play = `[load-save] play mode`
(frontEndRunning, gameLevelLoading, coreLoadingScreenRunning all clear for 120 vblanks after the
pick). efps and busy are the last 5 s fplog window. s05 has no slot files.

| slot | zone | play | efps | busy ms |
| --- | --- | --- | --- | --- |
| s01:0 | beachhub | y | 59.9 | 5.16 |
| s01:1 | gameComplete | refused (gameComplete) | 59.9 | 3.99 |
| s02:0 | cloudt | y | 60.0 | 6.28 |
| s02:2 | beachhub | y | 59.9 | 6.24 |
| s02:3 | gnomehub | y | 60.0 | 4.81 |
| s03:0 | beachhub | y | 60.1 | 4.59 |
| s03:1 | beachhub | y | 60.0 | 4.93 |
| s04:0 | elfhub | y | 60.1 | 5.08 |
| s04:1 | orccave1 | y | 60.1 | 10.74 |
| s06:0 | gameComplete | refused (gameComplete) | 59.9 | 4.32 |
| s06:1 | beachhub | y | 59.9 | 4.55 |
| s06:3 | kelethin | y | 60.1 | 4.95 |
| s07:0 | beachhub | y | 60.1 | 4.64 |
| s07:1 | beachhub | y | 59.9 | 4.82 |
| s08:0 | gameComplete | refused (gameComplete) | 59.9 | 4.14 |
| s08:1 | kelethin | y | 60.0 | 4.95 |
| s09:0 | desert | y | 60.1 | 5.74 |
| s10:0 | kelethin | y | 60.1 | 5.65 |
| s10:1 | kelethin | y | 60.1 | 5.41 |
| s10:2 | kelethin | y | 60.1 | 5.34 |
| s10:3 | faydark1 | y | 59.9 | 6.56 |
| s11:0 | faydark1 | y | 59.8 | 8.31 |
| s11:1 | airhub | y | 60.0 | 11.51 |
| s12:0 | gnomehub | y | 59.9 | 7.76 |
| s12:1 | cloudt | y | 60.0 | 6.34 |
| s12:2 | faydark3 | y | 60.0 | 7.06 |
| s13:0 | cloudt | y | 60.0 | 6.66 |
| s13:2 | beachhub | y | 60.0 | 6.21 |
| s13:3 | gnomehub | y | 59.9 | 4.70 |

26 of 26 loadable slots reach play mode (cloudt, desert, beachhub, elfhub, airhub need layer 1).
s01:1, s06:0 and s08:0 are end-of-game saves (level `gameComplete`): the game's own browser
ignores CROSS on them (runBrowser 0x254668 strcmp against slotInfoHeaders[browserSlot]), so
`--load-save` leaves them unpicked and the title menu keeps running. Before that fix the host
forced the load and the game looked for `gameComplete.gob`. Logs: /tmp/lv/all2/*.log.
Frames (raster on): cloudt s02:0 and desert s09:0 show the HUD and the player in the level.

## Next steps

- Decode `gameStateData` to set `ke_goblinQuestDone` directly if the lift route is needed.

## Debug menu and level list (owner, 2026-12-25)

Checked against SLUS_205.65 symbols (`_gp` = 0x4879f0):
- `MC_Debug` (1 byte) at EE 0x485aac = `-0x1F44($gp)`. `debugCheckForPauseMenuStart__Fv` (0x17f800) loads it at
  0x17fa00 and `beqz` at 0x17fa04 skips the debug path when it is 0. Setting it to 1 (or NOP at 0x17fa04) is the
  reported way to enable the developer pause menu (reportedly L2+R2+Start; not verified here).
- Related globals: `debugPauseMenuOn` 0x4842dc, `cheatOn` 0x483f54, `cheatMode` 0x484540,
  `cheatInvulnerability` 0x4841cc, `warpMenu` 0x37f320 (1024 bytes, pointers to level names).
- `warpMenu` levels (63), Act 1 in order: kelethin, faydark1-3, goblin1a_0/2/4/6, goblin1_f0-f2, goblin2_0-4/6,
  orccave1-3, ruinint1, ruinint2 (reportedly the Act 1 boss; unverified). Later: gnomehub, anthill1-2, lava1-2,
  battle1/3, gothic1-2, nas, beachhub, island2, kerriel, islcaves*, oceanc1-2, ocefloor, des1-2, grass, desert,
  bronzeht, frozesea, cloudt, elfhub, elfhubn, khathuun_*, arena1, garden, airhub, hate1-4.
- `--warp F:ruinint2` should request it the same way as faydark1; the boss may need quest flags set first.
