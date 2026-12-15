# Snowblind Engine Architecture Map

Generated from ELF symbol table analysis of Champions of Norrath (SLUS-20565).

**14,370 functions | 660 classes | ~3.9 MB code**

*Classification: 95.8% placed, 4.2% (604 functions) unplaced, per the 2026-12-14 pass in "Full breakdown" below. The tables above that section come from the older `tools/map_engine.py` pass, which left 40.8% unclassified.*

## Engine Overview

The Snowblind Engine uses a `VI*` prefix convention for all engine classes (likely "Visual Interactive" or the studio's internal name). Game-specific code uses unprefixed classes. The engine is a classic PS2-era architecture: scene graph, sprite hierarchy, zone/world streaming, GS-native rendering pipeline, and a Pawn/AMX scripting VM for gameplay logic.

## Subsystem Map

### Core Engine (by code size)

| Subsystem | Functions | Size (KB) | Key Classes |
|-----------|-----------|-----------|-------------|
| Renderer | 431 | 202.5 | VIRaster (168 methods, 53.7 KB), VIRasterTess, VIPrimBuffer, VIClipStack |
| Scene | 140 | 44.1 | VIScene (140 methods, 44.1 KB), VISceneQuery, VISceneFilter |
| Particles | 194 | 44.2 | VIParticleEmitter, VIParticleSprite, VIParticleSystem, VIParticleDefinitionEx |
| Camera | 77 | 42.7 | Camera (41 methods), VICamera (8), VICameraEffect (11), VIFlyCamera, VIWalkCamera |
| Audio | 146 | 40.1 | VISoundDevice (59 methods), VIWave, VISoundSprite, VIStreamAudioSprite, VIBattleMusic |
| Lighting | 135 | 32.5 | VIPointLight, VIColorBuffer, VIStaticLighting, VITimeOfDay |
| UI | 97 | 28.8 | VIUI (42 methods), VIWnd*, VIWidget, VIGUIObject (47), VIGUIPage, VIGUIDialog |
| AMX Scripting | 142 | 25.2 | amx_Exec, amx_Register, amx_Push, etc. (Pawn VM) |
| Sprites | 76 | 19.1 | VIHSprite (76 methods), VICSprite (51), VISimpleSprite, VISkinSprite, VILODSprite |
| Collision | 42 | 19.0 | VICollide (42 methods), VICollBuffer, VICollRay, VICollSphere |
| DMA/GIF Pipeline | 107 | 18.9 | Low-level PS2 hardware: DMA tags, GIF tags, VIF commands |
| Zone/World | 102 | 34.2 | VIZone (63 methods), VIWorld (39), VIZoneRoom, VIZoneTree, VIWorldTree |
| Asset Loading | 85 | 14.3 | VIObjFile (62 methods), VILoader (23), VIWadFile, VIFlatFile |
| File I/O | 37 | 7.3 | VIFile (37 methods) |
| Math | 413 | 236.8 | VIMatrix44D, VIMatrix44, VIMatrix33, VIQuatD, VIQuat, VIVect3D, VIVect4D |
| Setup/Config | 16 | 6.3 | VISetup (16 methods) |
| Font | 27 | 6.6 | VIRFont (27 methods), VIFont (13) |
| String Utils | 46 | 4.8 | VIString (46 methods), VIStringTable |

### Game-Specific Code

| Subsystem | Functions | Size (KB) | Key Classes |
|-----------|-----------|-----------|-------------|
| Game Entities | 246 | 199.2 | Player (45/66.5KB), Creature (77/42.6KB), item (38/32.5KB), Orc, Goblin, Skeleton, NPC, Mummy, Soul |
| Networking | 889 | 192.0 | RealmService::RealmGatewayAPI (111 methods), VIRealmInterface, VIStation, VIUDPSocket, VITCPSocket2 |
| Physics | 143 | 62.5 | Vehicle (66 methods/30KB), collision/steering functions |
| ESF Parser | 117 | 55.6 | VIESFParse (117 methods) — likely level/asset format parser |
| Spell System | ~85 | ~50.0 | VISpellEventDriver (34/22.4KB), VISpellEffectSystem (24), VISpellEffect, VIBolt, VIBoltHarmonic, VITrailFx |
| Atmosphere | 28 | 21.1 | VIAtmosphere — weather/environmental effects |
| Flora | ~17 | ~7.2 | VIRadialFloraSystem, VIFloraSprite, VIZoneRadialFlora |

### Game-Specific Code (expanded)

| Subsystem | Functions | Size (KB) | Key Classes |
|-----------|-----------|-----------|-------------|
| Game Entities | 543 | 434.4 | Player, Creature, Orc, Goblin, Skeleton, Cyclops, SpiderQueen, VampireLord, Innoruuk |
| Skills | 482 | 53.4 | SkillCriticalHit, SkillFireWeapons, SkillColdArrow, SkillHolyShield, ~60 Skill* classes |
| Game Props | 261 | 76.3 | Container, Chest, DoorSwing, Lever, Teleporter, WeaponRack, Candle, Gold |
| Spells | 159 | 86.8 | SpellCharge, SpellBlessed, SpellHolyShield, SpellAncestralCall |
| Projectiles | 87 | 51.0 | MissileWeapon, HolyBolt, DiseaseBolt, IceBall, LavaBomb, Sparks |

### Engine Template Containers (VI* STL replacement)

| Class | Methods | Size (KB) | Notes |
|-------|---------|-----------|-------|
| VIPool | 145 | 24.0 | Memory pool allocator |
| VIArray | 101 | 8.7 | Dynamic array |
| VIList | 48 | 4.9 | Linked list |
| VIMap | 47 | 14.6 | Associative map |
| VIMultiMap | 37 | 11.6 | Multi-key map |
| VIVector | 25 | 4.2 | Vector container |
| VISet | 11 | 3.6 | Set container |

These are the engine's custom STL replacement — discovered via template mangling support.

### External/Runtime

| Subsystem | Functions | Size (KB) | Notes |
|-----------|-----------|-----------|-------|
| C++ Runtime | 1,091 | 280.3 | Compiler runtime, exception handling |
| Sony SDK | 484 | 96.0 | sce* functions — GS, DMA, pad, network |
| C++ Stdlib | 223 | 15.0 | iostream, string |
| Other | 7,138 | 2,205.4 | Unclassified in this older pass; see "Full breakdown" below (604 left) |

### Full breakdown (2026-12-14, `tools/classify_functions.py`)

```
readelf -sW bin/disc/SLUS_205.65 > /tmp/syms.txt
python3 tools/classify_functions.py --input /tmp/syms.txt --json /tmp/functions.json
```

Method:
- Counts only `FUNC` symbols (14,370) in the two code sections: `.text` (0x100000, 5,390 functions) and `.srs` (0x1000000, 3.5 MB, 8,980 functions). Labels (`$L17`, `.vu.165`) and `gcc2_compiled.` markers are not functions.
- Names first: the `map_engine.py` rules, plus third-party library patterns and `VI` classes found anywhere in a mangled name (templates such as `VIPool<T>`).
- Then link order. GCC 2.9x emits a `gcc2_compiled.` marker at the start of every object file, which gives 748 translation units. An unplaced function takes its unit's majority subsystem (the "By TU" column).
- Last, mangling shape: a demangled class means game code; `__F` means a C++ free function.

Every function in the ELF has a name, so "unplaced" means no rule matched, not "unknown code".

**By tier:**

| Tier | Functions | KB | Port relevance |
|---|---:|---:|---|
| Third-party and runtime | 5,968 | 1,656 | Known code (OpenSSL, BSAFE, libxml2, zlib, newlib, Sony SDK, STL, online stack); never needs reading. The online stack is dead (servers gone) |
| Engine (`VI*` and engine subsystems) | 5,339 | 1,580 | Almost all `VI*` code is in `.srs` (3,146 of 3,172 functions), which never runs in offline play (`docs/render-calls-charcreate.md`). The port boundary is the `.text` draw code instead (`drawAddToList`, `_drawRecord`, `_modelHeader`) |
| Game code (entities, skills, props, spells, projectiles, other game classes) | 2,016 | 895 | Can stay recompiled; read only when changing behaviour |
| C++ free functions (engine or game) | 443 | 130 | Mixed; place case by case |
| Unplaced | 604 | 114 | Mostly C-named crypto, C runtime and kernel helpers (`OP_decode`, `AH_RSAEncryption*`, `_IO_*`, `_SetTLBEntry`) |

**By subsystem:**

| Subsystem | By name | By TU | By shape | Total | % | KB |
|---|---:|---:|---:|---:|---:|---:|
| Engine: other VI* classes | 2605 | 46 | 0 | 2651 | 18.4 | 608.5 |
| Online: DNAS/realm/network | 1352 | 108 | 0 | 1460 | 10.2 | 314.7 |
| Lib: libxml2 | 839 | 47 | 0 | 886 | 6.2 | 436.0 |
| Lib: OpenSSL/crypto | 847 | 0 | 0 | 847 | 5.9 | 163.7 |
| Sony SDK / kernel | 606 | 209 | 0 | 815 | 5.7 | 126.7 |
| Game Entities | 681 | 77 | 0 | 758 | 5.3 | 526.5 |
| Renderer | 368 | 324 | 0 | 692 | 4.8 | 306.5 |
| Other (unplaced) | 604 | 0 | 0 | 604 | 4.2 | 114.0 |
| Lib: newlib libc | 411 | 181 | 0 | 592 | 4.1 | 241.3 |
| Skills | 482 | 41 | 0 | 523 | 3.6 | 75.4 |
| Game/engine: C++ free functions | 0 | 0 | 443 | 443 | 3.1 | 130.2 |
| C++ Stdlib | 400 | 0 | 0 | 400 | 2.8 | 79.3 |
| C++ Runtime | 372 | 0 | 0 | 372 | 2.6 | 99.1 |
| Game Props | 271 | 93 | 0 | 364 | 2.5 | 106.9 |
| Math | 289 | 0 | 0 | 289 | 2.0 | 159.4 |
| Audio | 146 | 97 | 0 | 243 | 1.7 | 74.5 |
| Lib: RSA BSAFE crypto | 220 | 0 | 0 | 220 | 1.5 | 66.4 |
| Networking | 81 | 111 | 0 | 192 | 1.3 | 62.6 |
| Spells | 159 | 1 | 0 | 160 | 1.1 | 86.8 |
| Physics | 144 | 6 | 0 | 150 | 1.0 | 64.0 |
| Particles | 135 | 15 | 0 | 150 | 1.0 | 27.1 |
| AMX Scripting | 144 | 3 | 0 | 147 | 1.0 | 26.1 |
| Scene | 140 | 0 | 0 | 140 | 1.0 | 44.1 |
| DMA/GIF Pipeline | 54 | 77 | 0 | 131 | 0.9 | 33.9 |
| Game: other C++ classes | 0 | 0 | 124 | 124 | 0.9 | 48.9 |
| UI | 100 | 6 | 0 | 106 | 0.7 | 30.2 |
| Lib: MPI bignum | 98 | 0 | 0 | 98 | 0.7 | 26.5 |
| Camera | 74 | 18 | 0 | 92 | 0.6 | 54.4 |
| Projectiles | 87 | 0 | 0 | 87 | 0.6 | 51.0 |
| Lib: zlib | 64 | 22 | 0 | 86 | 0.6 | 39.4 |
| Asset Loading | 84 | 0 | 0 | 84 | 0.6 | 14.2 |
| Sprites | 76 | 0 | 0 | 76 | 0.5 | 19.1 |
| Lighting | 69 | 2 | 0 | 71 | 0.5 | 19.2 |
| Zone | 63 | 0 | 0 | 63 | 0.4 | 18.8 |
| Engine Utilities | 39 | 10 | 0 | 49 | 0.3 | 17.3 |
| Collision | 42 | 0 | 0 | 42 | 0.3 | 19.0 |
| String Utils | 36 | 5 | 0 | 41 | 0.3 | 5.5 |
| World | 39 | 0 | 0 | 39 | 0.3 | 15.4 |
| File I/O | 38 | 0 | 0 | 38 | 0.3 | 9.6 |
| Font | 27 | 0 | 0 | 27 | 0.2 | 6.6 |
| Setup/Config | 16 | 2 | 0 | 18 | 0.1 | 6.4 |

The largest classes in "Engine: other VI* classes" (340 classes): VIPool 145, VIESFParse 117, VIArray 101, VISoundDevice 58, VICSprite 51, VIList 48, VIMap 47, VIGUIObject 47, VIWndGenericRenderer 39, VIUIWindow 38, VIMultiMap 37, VIWalkControl 34, VISpellEventDriver 34, VIRealmInterface 32, VIAtmosphere 31, VIPrimBuffer 30, VIMaterial 30.

Known gaps: some engine classes are bucketed by class rather than subsystem (VISoundDevice is Audio, VIPrimBuffer and VIMaterial are Renderer), and the "Online" and "Networking" rows overlap in meaning. The per-function JSON is the source of truth for any finer split.

## Class Hierarchy

### Sprite Inheritance Tree

The engine uses a deep sprite hierarchy for all renderable objects:

```
VISprite (base, 15 methods)
├── VISimpleSprite (12)
├── VIHSprite (76) — main hierarchical sprite
│   ├── VICSprite (51) — "complex" sprite
│   │   └── VICSpriteCust (8)
│   ├── VINameSprite (14)
│   ├── VIPointSprite (12)
│   ├── VILODSprite (14)
│   ├── VISkinSprite (11)
│   ├── VIFloraSprite (11)
│   ├── VIGroupSprite (14)
│   ├── VISoundSprite (11)
│   ├── VIStreamAudioSprite (12)
│   ├── VIEffectVolumeSprite (11)
│   └── VIParticleSprite (12)
└── VIIconDefinition (6)
```

### Game Entity Hierarchy

```
Base (40 methods, 9.5 KB)
├── Creature (77 methods, 42.6 KB)
│   ├── Player (45 methods, 66.5 KB) ← LARGEST game class
│   ├── NPC (14 methods, 7.0 KB)
│   ├── Orc (22 methods, 16.7 KB)
│   ├── Goblin (18 methods, 14.3 KB)
│   ├── Skeleton (17 methods, 13.3 KB)
│   ├── Mummy (14 methods, 12.4 KB)
│   └── Soul (12 methods, 8.3 KB)
└── item (38 methods, 32.5 KB)
```

### Scene Graph

```
VIScene (140 methods, 44.1 KB) — root scene manager
├── VIWorld (39 methods) — world geometry
│   └── VIWorldTree (4) — spatial partitioning
├── VIZone (63 methods) — streaming zones
│   ├── VIZoneRoom (11)
│   ├── VIZoneTree (4) — zone spatial tree
│   └── VIZoneRadialFlora (3)
├── VISceneFilter (8) — render passes
│   ├── VISceneOutdoorsFilter (2)
│   └── VIRadialFloraFilter (2)
└── VISceneDisplayElem (1) — display list entries
```

## Performance-Critical Functions

The top 10 largest functions reveal where the engine spends most CPU time:

| Function | Size | Address | Analysis |
|----------|------|---------|----------|
| `Player::msg_run` | 27.5 KB | 0x197878 | Main player update loop — handles all player state, input, combat |
| `routePlot` | 19.8 KB | 0x2c0a10 | Pathfinding — A* or similar route planning |
| `megatileGenerate` | 19.7 KB | 0x25e3a8 | World generation — terrain/tile creation |
| `createByName` | 15.6 KB | 0x14c410 | Entity factory — creates game objects by name string |
| `setCamera` | 14.9 KB | 0x1884f0 | Camera setup — complex camera positioning |
| `VIWndGenericRenderer::ActionOccured` | 13.0 KB | 0x10ba0c8 | UI event handler |
| `playerSelectionTask` | 12.2 KB | 0x27a658 | Character selection screen |
| `setupDefaultEquipment` | 11.9 KB | 0x19e780 | Equipment initialization |
| `Innoruuk::msg_run` | 11.7 KB | 0x1f9150 | Boss AI — Innoruuk (EverQuest reference!) |
| `fxRunWeapon` | 10.4 KB | 0x1dc2c0 | Weapon effects execution |

### Known Performance Bottlenecks

Based on PCSX2 reports of 10 FPS in caves/underground:

| Suspect | Reason | Classes/Functions |
|---------|--------|-------------------|
| Particle rendering | Fire/torch effects in caves | VIParticleEmitter, VIParticleSprite, drawDistortionParticles |
| Render-to-texture | PCSX2 hacks confirm RTT issues | VIRaster::BeginScene, textureInsideRT hack |
| Zone streaming | Underground zones = more rooms | VIZone, VIZoneRoom, VISceneOutdoorsFilter |
| Lighting | Indoor = many point lights | VIPointLight, VIStaticLighting, VIColorBuffer |
| Atmosphere | Cave fog/atmosphere effects | VIAtmosphere (28 methods, 21.1 KB) |

## Networking Architecture

Surprisingly large networking subsystem (889 functions, 192 KB):

- **RealmService::RealmGatewayAPI** — 111 methods, SOE (Sony Online Entertainment) realm server protocol
- **VIRealmInterface** — 34 methods, game-side realm client
- **VIStation** — 14 methods, Station.com integration (SOE's platform)
- **VIUDPSocket / VITCPSocket2** — custom socket wrappers
- **RC2 encryption** — `RC2_encrypt` (7.7 KB) + `RC2_decrypt` (7.2 KB) — network security

This confirms Champions of Norrath used SOE's online infrastructure for multiplayer.

## Spell/Effect System

The spell system is data-driven via VISpellEvent:

```
VISpellEventDriver (34 methods, 22.4 KB) — drives spell execution
├── VISpellEffectSystem (24 methods) — manages active effects
├── VISpellEffectDriver (14 methods) — per-effect driver
├── VISpellEffect (5 methods) — effect definition
├── VISpellActiveEvent (2 methods) — active spell instance
└── VISpellEventList (4 methods) — event queue

Visual effects:
├── VIBolt (3 methods, 2.5 KB) — lightning bolt rendering
├── VIBoltHarmonic (4 methods) — harmonic bolt variation
├── VITrailFx (9 methods) — weapon/spell trails
└── VIParticleSystem → particle-based spell effects
```

## Asset Format: ESF

`VIESFParse` is the 3rd largest class (117 methods, 55.6 KB). ESF likely stands for "Engine Scene File" or similar. This is the primary asset/level format with its own parser. Key for Phase 2 asset pipeline reverse engineering.

## Key Observations

1. **VIRaster is the heart** — 168 methods, manages all GS interaction. BeginScene/EndScene, DMA submission, scissoring, double-buffering.

2. **The "Other" bucket** — 5,856 functions (40.8%) remain unclassified. Reduced from 49.6% via template mangling support, expanded entity/VFX/skill/spell classification, infrastructure reclassification (STL, RTTI, compression, multiplayer), and word-boundary keyword matching. Remaining "Other" is mostly free functions, libxml2, and game logic not attached to named classes. Further reduction requires Ghidra analysis.

3. **Sprite hierarchy = entity system** — Everything renderable inherits from VISprite. This is the entity-component pattern of its era.

4. **AMX/Pawn scripting** — 142 functions for the scripting VM. Game logic is data-driven, which is good news for modding/porting.

5. **SOE online integration** — The networking code (889 functions) is disproportionately large for a couch co-op game. This was Sony Online's infrastructure.

6. **XML parsing embedded** — xmlParseTryOrFinish, xmlXPathCompOpEval — full libxml2 linked. Used for config/data files.

7. **EverQuest DNA** — Boss named "Innoruuk" (EQ deity), "Realm" networking, SOE Station integration. The Snowblind Engine was deeply tied to the EverQuest franchise.

## Subsystem Size Distribution

```
Renderer + DMA/GIF + Lighting + Particles:  218.7 KB (17.0%)  ← GRAPHICS
Scene + Zone/World + Camera:                121.0 KB  (9.4%)  ← WORLD
Game Entities + Skills + Spells + Props:    701.9 KB (54.7%)  ← GAMEPLAY
Projectiles:                                 51.0 KB  (4.0%)  ← GAMEPLAY
Networking:                                 193.3 KB (15.1%)  ← NETWORK
Audio:                                       40.1 KB  (3.1%)  ← AUDIO
UI + Font:                                   35.4 KB  (2.8%)  ← UI
AMX Scripting:                               25.6 KB  (2.0%)  ← SCRIPTING
Math + String + I/O + Setup:                184.6 KB (14.4%)  ← FOUNDATION
Engine containers (VIPool/Array/Map/etc):    71.6 KB  (5.6%)  ← ENGINE INFRA
C++/Sony Runtime:                           316.4 KB           ← RUNTIME (not engine)
```

Graphics subsystem (renderer + particles + lighting + DMA) makes up ~23% of engine code — the primary target for native port optimization.

## Slavedriver Engine Heritage

The Snowblind Engine evolved directly from Lobotomy Software's Slavedriver engine (Sega Saturn, 1997). Both created by Ezra Dreisbach. Slavedriver source was open-sourced under GPLv3 in August 2025 at `github.com/Lobotomy-Software/SlaveDriver-Engine`.

Key patterns preserved across the ~4 year evolution:
- **Message-passing entity system**: Slavedriver's `messHandler` function pointer → Snowblind's virtual `msg_run`/`msg_draw` methods
- **Object hierarchy**: `Object` → `SpriteObject` → `MonsterObject` became `Base` → `Creature` → `Player`
- **Sprite-attached dynamic lights**: `addLight(Sprite*, r, g, b)` → `VIPointLight` — explains cave performance issues
- **Water vertex simulation**: `WaveVert` spring-connected mesh → VU1 microcode deformation
- **Sector-based world**: `sSectorType` with walls/floors → `VIZone` streaming architecture
- **Entity factory**: Explicit `construct*()` functions → `createByName` (15.6 KB factory)
- **Pathfinding**: 118-line sector adjacency `ROUTE.C` → 19.8 KB `routePlot` A* pathfinder

See `docs/slavedriver-comparison.md` for detailed subsystem mapping.
